"""Publish the offline, frame-addressable Unreal motion review from the master."""

from pathlib import Path
import json
from measure import ROOT, ART, REPORTS, PROOF, digest, read
from premiere import VIDEO, chapters
from direction import plan

HERE = Path(__file__).parent


def cast_members(sheet):
    briefs = {v["id"]: v for v in read(ART / "Briefs/cast.json")}
    guests = [
        line.split("\t")
        for line in (ROOT / "Content/Wardrobe/Samples.pnt").read_text().splitlines()
    ]
    characters = chapters(sheet)
    for ch in characters:
        key = ch["key"]
        ledger = read(REPORTS / "Performances" / key / "edition.json")
        assert ledger["skin"] == key and ch["bundle"] == ledger["installed"]
        if key in briefs:
            prompt = briefs[key]["prompt"]
            root = "Rigs"
            assert (ART / "Concepts" / (key + ".png")).is_file()
        else:
            prompt = next(row[3] for row in guests if row[0] == key)
            root = "Live"
        raw = read(PROOF / "Captures" / key / "index.json")
        assert raw["bundle"] == ledger["bundle"]
        suffix = "_Pair.json" if key in briefs else "_Solo.json"
        stage = read(PROOF / "Studio" / (key + suffix))
        assert stage["inputs"][key] == ledger["installed"]
        for shot in ch["shots"]:
            take = next(c for c in sheet if c["frame"] == shot["frame"])
            cut = next(s for s in stage["shots"] if s["clip"] == shot["clip"])
            shot.update(
                offset=take["at"],
                period=cut["seconds"],
                loops=cut["loops"],
                span=cut["frames"],
            )
            assert raw["cuts"][shot["clip"]]["source"] == shot["source"]
            assert raw["takes"][shot["source"]]["video"] == shot["sha256"]
        model = ART / root / (ledger["source"] + ".glb")
        assert digest(model) == ledger["glb"]
        assert (ROOT / "Content/Ink" / (key + ".png")).is_file()
        ch.update(
            glb="../" + model.relative_to(ROOT).as_posix(),
            prompt=prompt.strip(),
            body=ledger["body"],
            face=ledger["face"],
            paired=key in briefs,
            size=round(model.stat().st_size / 1e6, 1),
        )
    return characters


def build():
    film = read(REPORTS / "Debut.json")
    sheet = plan()
    assert sheet == film["cuts"] and chapters(sheet) == film["cast"]
    assert film["hz"] == 60 and film["frames"] == sum(c["count"] for c in sheet)
    assert digest(VIDEO) == film["sha256"]
    data = dict(
        cast=cast_members(sheet),
        n=film["frames"],
        size=round(VIDEO.stat().st_size / 1e6, 1),
    )
    page = (HERE / "performance.html").read_text()
    page = (page.replace("%%CAST%%", str(len(data["cast"])))
                .replace("%%CUTS%%", str(len(sheet)))
                .replace("%%END%%", str(data["n"] - 1))
                .replace("%%SPAN%%", f"{data['n']//3600}:{data['n']%3600/60:05.2f}"))
    page = page.replace(
        "%%DATA%%",
        json.dumps(data, separators=(",", ":"), ensure_ascii=False).replace(
            "</", "<\\/"
        ),
    )
    (PROOF / "Performance.html").write_text(page)
    print(len(data["cast"]), "performances", len(sheet), "shots", data["n"], "frames")


if __name__ == "__main__":
    build()
