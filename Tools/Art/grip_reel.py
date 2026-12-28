"""Matched glove closeups from the fixed stage and the on-island course.

Each studio take comes from -NightShot=drive -NightShelf and runs at the
specified source rate. The last pair is -NightTrialRun with real collision.
"""

import csv
import json
import re
from argparse import ArgumentParser
from dataclasses import dataclass

import ledge_reel as film
from PIL import Image


@dataclass(frozen=True)
class Angle(film.Shot):
    hz: int = 60
    cue: str = "Catch"
    earlier: str = "old"
    current: str = "fit"
    bookmark: str = "first"

    def source(self, version):
        return self.take + (self.earlier if version == "old" else self.current)

    def rate(self):
        return self.hz

    def file(self, version, frame):
        if self.take == "post":
            return film.SAVE / "Shots" / self.source(version) / f"f{frame:06d}.png"
        return super().file(version, frame)

    def verify(self):
        if self.take != "post":
            return super().verify()
        data, track = [], []
        for version in ("old", "new"):
            tag = self.source(version)
            log = (film.SAVE / (tag + ".log")).read_text(errors="replace")
            cmd = next(line for line in log.splitlines() if "commandline=" in line)
            assert "Outing complete" in log
            assert all(
                option in cmd
                for option in ("-NightTrialRun", "-NightSide", "-NightClose")
            )
            options = dict(re.findall(r' -(Res[XY]|Night\w+)=([^\s"]+)', cmd))
            assert options.pop("NightOut") == options.pop("NightCache") == tag
            assert (
                options["NightSkin"] == self.skin and int(options["NightHz"]) == self.hz
            )
            with (film.SAVE / "Shots" / tag / "travel.csv").open() as table:
                # Stop before the pose measurements, which should change.
                track.append([line[:12] for line in csv.reader(table)][1:])
            data.append(options)
        assert data[0] == data[1] and track[0] == track[1]
        assert self.end < len(track[0]) and 0 < float(track[0][self.mark][8]) < 1
        return {**data[0], "NightScenario": "24", "matchedFrames": len(track[0])}

    def index(self, camera, start, roster):
        part = super().index(camera, start, roster)
        where = {23: "1.62 m", 24: "2.30 m"}[part["task"]]
        if self.take == "post":
            where = "Island"
            part["matchedFrames"] = camera["matchedFrames"]
        part.update(
            id=self.bookmark,
            caption=f"{where} · {self.hz} fps",
            badge=self.cue,
            event=self.cue,
            source_fps=self.rate(),
            repeat=self.copies(),
        )
        return part


CUTS = [
    Angle(
        "rail",
        "guest_bolt",
        12,
        20,
        30,
        "Follow the near glove as the chest moves over the ledge.",
        hz=24,
        cue="Catch",
        bookmark="bolt",
    ),
    Angle(
        "brooch",
        "guest_atlas",
        32,
        46,
        64,
        "Watch the hand clear the blue shirt and turn palm down.",
        hz=60,
        cue="Turn",
        bookmark="atlas",
    ),
    Angle(
        "rail",
        "guest_iris",
        11,
        18,
        30,
        "Follow both white gloves as they come up past the edge.",
        hz=24,
        cue="Reach",
        bookmark="iris",
    ),
    Angle(
        "skiff",
        "guest_bolt",
        72,
        103,
        126,
        "Look at the space between the padded wrist and the chest.",
        hz=120,
        cue="Pull",
        bookmark="high",
    ),
    Angle(
        "post",
        "guest_bolt",
        200,
        229,
        253,
        "Follow the near hand from the running jump to the top board.",
        hz=60,
        cue="Island",
        bookmark="island",
        earlier="old3",
        current="get4",
    ),
]
EDITIONS = ("0.3.10", "0.3.11")
TITLE = "Glove study"


def viewer(destination, images):
    root = destination / "Frames"
    root.mkdir(exist_ok=True, parents=True)
    report = json.loads((destination / "Grip.json").read_text())
    assert len(CUTS) == len(report["shots"])
    for item, clip in zip(report["shots"], CUTS, strict=True):
        camera = clip.verify()
        assert item["id"] == clip.bookmark
        for frame in range(clip.start, clip.end + 1):
            path = root / f"{clip.bookmark}-{frame}.webp"
            if images:
                pair = Image.new("RGB", (1824, 513))
                for index, version in enumerate(("old", "new")):
                    pair.paste(clip.image(version, frame, camera), (912 * index, 0))
                pair.save(path, quality=92, method=4)
            assert path.exists()
    numbers = """<p>Shots 1–4 use a fixed ledge. Shot 5 follows the same run through the island. Position, speed, stamina and the timing of each action match for all 565 frames.</p>
<p>In the <a href="Validation/Reach.json">surface check</a>, each hand counts once per frame. We flag it if the curves where its triangles cross the torso add up to more than 1 cm. This test can miss contact at seams or a hand fully enclosed by the body. Use the two views together.</p>
<p>Check the <a href="Validation/Sleeves.json">sleeves and wrists</a>, <a href="Validation/Footing.json">first steps on the deck</a> or <a href="Climb.html">earlier landing study</a>.</p>"""
    page = film.page(
        report["shots"],
        title=TITLE,
        editions=EDITIONS,
        folder=destination.name,
        number="five",
        footnote="Both views show the same frame. The yellow mark picks out the hand position.",
        numbers=numbers,
    )
    (destination.parent / "Grip.html").write_text(page)


if __name__ == "__main__":
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("--page", action="store_true")
    cli.add_argument("--stills", nargs="+", type=int)
    args = cli.parse_args()
    output = film.PROOF / "Grip"
    if not args.page:
        film.render(output, args.stills, shots=CUTS, heading=TITLE, editions=EDITIONS)
    if not args.stills:
        viewer(output, not args.page)
