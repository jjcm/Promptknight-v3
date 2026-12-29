"""Exercise the recovery audit without storing a player's skin or identifiers."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory
from unittest import TestCase, main
import zlib

from skin import Skin, survey


def number(value):
    return pack("<i", value)


def text(value):
    data = value.encode()
    return number(len(data)) + data


def sample(x=0., rotation=(0, 0, 0, 32767), tool=0., scale=1., bones=2):
    return (pack("<3f", x, 0, 0) + pack("<4h", *rotation) * bones +
            pack("<3f4hf", tool, 0, 0, 0, 0, 0, 32767, scale))


def fixture(samples, label="down", loop=False, layout=None):
    # Only the fields used by the motion audit are meaningful. These fake
    # vertices are never passed to the renderer.
    kind, names = layout or ("biped", [("pelvis", -1), ("head", 0)])
    raw = (text("example") + text("Example") + text(kind) + text("fixture") +
           pack("<3fi", 85, 90, 175, len(names)))
    for name, parent in names:
        raw += text(name) + pack("<i3f", parent, 0, 0, 0)
    raw += number(3) * 2 + bytes(3 * 56 + 3 * 4) + number(0) * 2
    raw += number(1) + text(label) + pack("<iffii", len(samples), 1.35, 0., -1, int(loop))
    raw += b"".join(samples)
    return b"PNS4" + number(len(raw)) + zlib.compress(raw)


class Audit(TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.file = Path(tmp.name) / "example.pns"

    def read(self, *samples, **options):
        self.file.write_bytes(fixture(samples, **options))
        return Skin(self.file)

    def test_body_or_root_motion(self):
        self.assertFalse(self.read(sample(), sample(-15)).missing())
        self.assertFalse(self.read(sample(), sample(rotation=(0, 32767, 0, 0)), sample()).missing())

    def test_missing_or_placeholder(self):
        self.assertTrue(self.read(sample(), sample(-15), label="idle").missing())
        self.assertTrue(self.read(sample(), sample(-15), loop=True).missing())
        self.assertTrue(self.read(sample()).missing())
        self.assertTrue(self.read(sample(), sample(tool=60.)).missing())
        self.assertTrue(self.read(sample(), sample(rotation=(0, 0, 0, -32767))).missing())
        self.assertTrue(self.read(sample(), sample(.01, rotation=(0, 1, 0, 32767))).missing())

    def test_invalid_after_real_motion(self):
        for bad in (sample(float("nan")), sample(tool=551), sample(scale=0),
                    sample(rotation=(0, 0, 0, 0)), sample(rotation=(0, 0, 32767, 32767))):
            self.assertTrue(self.read(sample(), sample(-20.), bad).missing())

    def test_expression_joints_must_be_suffixes_on_head(self):
        base = [("pelvis", -1), ("neck", 0), ("head", 1)]
        base += [(name, 0) for name in ("finL2", "finR2", "keel")]
        base += [("extra" + str(i), 0) for i in range(8)]
        poses = sample(bones=15), sample(-8, bones=15)
        good = self.read(*poses, layout=("hover", base + [("mandible", 2)]))
        self.assertFalse(good.missing())
        for bad in (("mandible", 1), ("badjoint", 2), ("extra0", 2)):
            with self.assertRaises(ValueError):
                self.read(*poses, layout=("hover", base + [bad]))

    def test_truncated_or_trailing_data(self):
        data = fixture([sample(), sample(-10)])
        for bad in (data[:-1], data + b"extra", data[:4] + number(100) + data[8:]):
            self.file.write_bytes(bad)
            with self.assertRaises(ValueError):
                Skin(self.file)

    def test_expressions_alone_are_not_a_fall(self):
        layout = ("biped", [("pelvis", -1), ("head", 0), ("mandible", 1)])
        still = sample(bones=3)
        jaw = still[:28] + pack("<4h", 32767, 0, 0, 0) + still[36:]
        self.assertTrue(self.read(still, jaw, layout=layout).missing())
        self.assertFalse(self.read(still, jaw, sample(-1, bones=3), layout=layout).missing())

    def test_incomplete_or_stale_inventory(self):
        skin = self.read(sample(), sample(-1))
        digest = skin.digest
        with self.assertRaises(ValueError):
            survey([])
        for bad in [[], {}, "wrong", [None], [digest, digest], ["0"*64], [digest, "1"*64]]:
            with self.assertRaises(ValueError):
                survey([self.file], bad)
        summary, counts = survey([self.file, self.file], [digest])
        self.assertEqual(sum(summary.values()), 1)
        self.assertEqual(counts["down"], 1)

    def test_same_export_counted_once(self):
        self.read(sample(), sample(-1))
        other = self.file.with_name("same.pns")
        other.write_bytes(self.file.read_bytes())
        report, counts = survey([self.file, other])
        self.assertEqual(report, {("biped", 1, False): 1})
        self.assertEqual(counts["down"], 1)


if __name__ == "__main__":
    main()
