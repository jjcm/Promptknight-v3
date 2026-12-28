"""Verify metered camera receipts and restore the dual-view tracker canvas."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import base64,hashlib,json,os,subprocess,time
import footage,filmwire,produce
from courier import save as write
from filmwire import require
MODEL = "minimax/h3-max-turbo/image-to-video"
CLOCK = time.monotonic

def import_one(cue, source, simulate_480p=False):
    root = cue.parent.parent
    name = cue.stem
    dest = root/"films"
    dest.mkdir(exist_ok=True)
    image = root/"ref"/footage.take_name(cue)["ref"]
    data = footage.take_name(cue)
    # A previously selected take may retain its historical camera label.
    # It belongs in the archived cue hash, never in the renderer payload.
    filmwire.check({k:v for k,v in data.items() if k != "capture_label"}, image.read_bytes())
    plate = "data:image/png;base64,"+base64.b64encode(image.read_bytes()).decode()
    submission = produce.read(source/"submission.json")
    resolution = submission["resolution"]
    require(resolution in {"768P", "480P"} and submission["seconds"] == 5.17, "Unexpected camera")
    require(not simulate_480p or resolution == "768P", "Only replay 768p source through the 480p filter")
    spec = dict(image_url=plate, prompt=data["prompt"], seed=data["seed"], duration=5.17,
                prompt_expansion_mode="disabled", resolution=resolution, generate_audio=False)
    if data["loop_pose"]:
        spec["end_image_url"] = plate
    packet = json.dumps(spec, sort_keys=True, separators=(",", ":")).encode()
    row = produce.read(source/"queue"/(name+".json"))
    raw = source/"raw"/(name+".mp4")
    require(produce.read(source/"submission.json")["model"] == MODEL
            and row["http"] in (200, 201, 202) and row["result"] == 200
            and row["input"] == hashlib.sha256(packet).hexdigest()
            and row["digest"] == footage.digest(raw), "Changed fal job "+name)
    probe = json.loads(subprocess.check_output(
        ["ffprobe", "-v", "error", "-protocol_whitelist", "file", "-f", "mov", "-show_entries",
         "stream=width,height,r_frame_rate,codec_name,nb_frames", "-of", "json", raw]))
    v, = probe["streams"]
    sizes = {"768P": {(1344,768)}, "480P": {(832,480), (848,480), (854,480), (864,480)}}
    require(v["codec_name"]=="h264" and v["r_frame_rate"]=="24/1"
            and (v["width"], v["height"]) in sizes[resolution] and int(v["nb_frames"])==124,
            "Unexpected film "+name)
    # A paired sensitivity test. This removes spatial detail only. It cannot
    # predict the model's motion choices when asked to generate at 480p.
    resize = "scale=1024:576:flags=lanczos,setsar=1"
    if simulate_480p:
        resize = "scale=832:480:flags=area," + resize
    movie = dest/(name+".mp4")
    # Restore the reference canvas before dual-view tracking. Keep each panel
    # centered at .25 and .75 and preserve every frame, including contact.
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-threads", "2",
        "-protocol_whitelist", "file", "-f", "mov", "-i", raw, "-filter_threads", "1",
        "-vf", resize, "-an", "-c:v", "libx264",
        "-threads", "3", "-crf", "12", "-preset", "veryfast", "-pix_fmt", "yuv420p",
        "-movflags", "+faststart", "-n", movie], check=True)
    filmwire.verify(movie, data)
    record = dict(provider=MODEL, cue=footage.digest(cue), reference=footage.digest(image),
                  raw=row["digest"], movie=footage.digest(movie), resolution=resolution,
                  simulated480=simulate_480p, size=[v["width"], v["height"]])
    write(movie.with_suffix(".json"), {**data, "imported":record})
    return str(cue),record


def receive(cues, source, simulate_480p=False):
    t = CLOCK()
    with ThreadPoolExecutor(max_workers=5) as pool:
        rows = dict(pool.map(lambda c: import_one(c, source, simulate_480p), cues))
    manifest = Path(os.environ["NIGHT_IMPORTED_PLATES"])
    known = produce.read(manifest) if manifest.exists() else {}
    require(not (set(known)&set(rows)), "Duplicate import")
    write(manifest, {**known, **rows})
    require(all(footage.delivered(cue) for cue in cues), "Import failed")
    print("Imported", len(cues), "in", round(CLOCK()-t,3), flush=True)
    return rows


