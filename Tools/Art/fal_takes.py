"""Launch one private, budgeted fal H3 trial. No submissions without --submit.

Use with a *fresh* camera plan. Persist each queue acknowledgement immediately.
Restart without --submit to collect accepted jobs. Ambiguous network failures
during submission are deliberately never retried automatically.
"""
import argparse
import base64
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import re
import threading
import time
import urllib.parse

import requests

MODEL = "minimax/h3-max-turbo/image-to-video"
QUEUE = "https://queue.fal.run/"
RESOLUTION = "768P"
DURATION = 5.17
RATES = {"768P": .04, "480P": .025}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def put(path, obj):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(obj, indent=2, allow_nan=False) + "\n")
    tmp.replace(path)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def prepare(root, resolution=RESOLUTION):
    require(resolution in RATES, "Unsupported resolution")
    plan = json.loads((root/"plan.json").read_bytes())
    actor = plan["actor"]
    require(re.fullmatch("p[a-f0-9]{32}", actor), "Invalid actor")
    paths = {}
    require(set(plan["body"]+plan["portraits"]) == set(plan["planned"]), "Partial plan")
    for name, expected in plan["planned"].items():
        require(re.fullmatch("[a-z0-9_]+", name), "Invalid take")
        role = ("eyes_" if name in plan["portraits"] else "") + actor
        folder = root/"runs"/role
        cue = (folder/"cues"/(name+".json")).read_bytes()
        spec = json.loads(cue)
        require(spec["name"] == name and spec["role"] == role and spec["frames"] == 124
                and re.fullmatch(r"[a-z0-9_]+\.png", spec["ref"]), "Bad cue")
        ref = (folder/"ref"/spec["ref"]).read_bytes()
        require(sha(cue) == expected["cue"] and sha(ref) == expected["reference"], "Changed input")
        image = "data:image/png;base64," + base64.b64encode(ref).decode("ascii")
        payload = dict(prompt=spec["prompt"], image_url=image, duration=DURATION, seed=spec["seed"],
                       prompt_expansion_mode="disabled", generate_audio=False, resolution=resolution)
        if spec["loop_pose"]:
            payload["end_image_url"] = image
        paths[name] = json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()
    return paths


def checked_url(url, queue=True):
    parts = urllib.parse.urlparse(url)
    require(parts.scheme == "https" and (parts.netloc == "queue.fal.run" if queue else
            parts.hostname and (parts.hostname.endswith((".fal.media",".fal.ai",".fal.run"))
                                or parts.hostname == "fal.media")), "Unexpected service host")
    return url


def retrieve(session, url, auth, seconds=60):
    for attempt in range(6):
        try:
            r = session.get(checked_url(url, bool(auth)), headers=auth, timeout=(12, seconds),
                            allow_redirects=False)
            if r.status_code not in (429, 502, 503, 504):
                return r
        except requests.RequestException:
            pass
        time.sleep(2**attempt)
    raise RuntimeError("Read retry limit")


def main(args, *, provider_key=None):
    os.umask(0o077)
    root = args.root
    receipt = root/"submission.json"
    previous = json.loads(receipt.read_bytes()) if receipt.exists() else {}
    resolution = args.resolution or previous.get("resolution", RESOLUTION)
    require(args.estimate or not previous or (previous["resolution"] == resolution and previous["seconds"] == DURATION),
            "Cannot change settings on a submitted batch")
    shots = prepare(root, resolution)
    budget = len(shots)*DURATION*RATES[resolution]
    print(MODEL, resolution, len(shots), "takes. Estimated $%.2f" % budget, flush=True)
    book = root/"queue"
    if args.estimate or (not args.submit and not book.exists()):
        return
    require(0 < len(shots) <= 48 and budget <= min(args.max_usd, 9.99), "Trial budget exceeded")
    auth = {"Authorization": "Key "+(provider_key or os.environ["FAL_KEY"])}
    if args.submit:
        book.mkdir()
        (root/"raw").mkdir()
        put(root/"submission.json", dict(start=time.time(), model=MODEL, seconds=DURATION,
            resolution=resolution, nominalUsd=budget, count=len(shots)))
    start = json.loads((root/"submission.json").read_bytes())
    require(start["model"] == MODEL and start["count"] == len(shots), "Mismatched submission")
    barrier = threading.Barrier(len(shots), timeout=15)

    def stamp():
        return round(time.time()-start["start"], 4)

    def run(name):
        path = book/(name+".json")
        movie = root/"raw"/(name+".mp4")
        with requests.Session() as client:
            barrier.wait()
            if args.submit:
                row = dict(name=name, submit=stamp(), input=sha(shots[name]))
                put(path, row)
                r = client.post(QUEUE+MODEL, headers={**auth, "Content-Type":"application/json"},
                                data=shots[name], timeout=(15, 90), allow_redirects=False)
                row.update(ack=stamp(), http=r.status_code)
                if r.status_code in (200, 201, 202):
                    q = r.json()
                    row.update(job=q["request_id"], status_url=checked_url(q["status_url"]),
                               response_url=checked_url(q["response_url"]), changes=[])
                else:
                    row["rejected"] = True
                put(path, row)
            else:
                row = json.loads(path.read_bytes())
            require("job" in row and row["input"] == sha(shots[name]), "No matching receipt")
            if movie.is_file() and "digest" in row:
                require(sha(movie.read_bytes()) == row["digest"], "Corrupted movie")
                return
            deadline = time.monotonic()+2400
            while time.monotonic() < deadline:
                r = retrieve(client, row["status_url"], auth)
                require(r.status_code in (200, 202), "Queue status "+str(r.status_code))
                info = r.json()
                status = info["status"]
                if not row["changes"] or row["changes"][-1]["state"] != status:
                    row["changes"].append(dict(at=stamp(), state=status,
                                               rank=info.get("queue_position")))
                    put(path, row)
                if status == "COMPLETED":
                    row.update(done=row["changes"][-1]["at"], metrics=info.get("metrics", {}))
                    break
                require(status in ("IN_QUEUE","IN_PROGRESS"), "Unexpected state")
                time.sleep(1.9)
            require("done" in row, "Still queued")
            r = retrieve(client, row["response_url"], auth)
            row["result"] = r.status_code
            put(path, row)
            require(r.status_code == 200, "Result "+str(r.status_code))
            data = r.json()
            video = retrieve(client, data["video"]["url"], {}, 150)
            require(video.status_code == 200 and b"ftyp" in video.content[:32], "Invalid video")
            movie.write_bytes(video.content)
            row.update(downloaded=stamp(), size=len(video.content), digest=sha(video.content),
                       returnedSeed=data.get("seed"))
            put(path, row)
            print(name, row["done"], row["downloaded"], row["metrics"], flush=True)

    failures = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(shots)) as workers:
        todo = {workers.submit(run, name):name for name in shots}
        for future in concurrent.futures.as_completed(todo):
            e = future.exception()
            if e:
                msg = str(e)[:90] if type(e) is RuntimeError else type(e).__name__
                print("Check", todo[future], msg, flush=True)
                failures.append(todo[future])
    require(not failures, "Review "+", ".join(failures))
    rows = [json.loads((book/(x+".json")).read_bytes()) for x in shots]
    require(len({r["job"] for r in rows}) == len(rows), "Repeated id")
    print("Submitted within", max(r["submit"] for r in rows), "completed by",
          max(r["done"] for r in rows), "retrieved by", max(r["downloaded"] for r in rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--resolution", type=str.upper, choices=sorted(RATES),
                        help="Resume at the original resolution. New batches default to 768P.")
    parser.add_argument("--max-usd", type=float, default=9.99, help="Upper limit for the quoted batch")
    actions = parser.add_mutually_exclusive_group()
    actions.add_argument("--submit", action="store_true")
    actions.add_argument("--estimate", action="store_true", help="No network access, including receipt polling")
    main(parser.parse_args())
