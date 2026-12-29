import io
import unittest

from layout_parity import HEADER, KINDS, read, compare, geometry


def report(n=64, first="0", bad=False):
    text = io.StringIO()
    print(*HEADER, sep=",", file=text)
    for kind in KINDS:
        for i in range(n if kind == "tile" else 1):
            print(kind, i, 1 if bad and kind == "block" else 0, first, *([0] * 9), sep=",", file=text)
    text.seek(0)
    return text


class Layout(unittest.TestCase):
    def test_indices(self):
        original = read(report())
        model = read(report(first="-0.000"))
        self.assertEqual(compare(original, model), {})
        model["panel"].insert(0, (2,) + model["panel"][0][1:])
        self.assertEqual(compare(original, model), {"panel": {"changed": 1, "unmatched": 1, "first": 0}})

    def test_rotation_sign(self):
        q = (.5, -.5, .5, .5)
        a = {"block": [(5, 7., 10., 4., 2., 3., 5., *q)]}
        b = {"block": [(5, 7.001, 10., 4., 2., 3., 5., *[-v for v in q])]}
        self.assertTrue(compare(a, b))
        checked = geometry(a, b)
        self.assertFalse(checked["gameplay_differences"])
        self.assertEqual(checked["opposite_quaternion_sign"], [["block", 0]])
        self.assertEqual(checked["rounded_centers"], {"block": [0]})

    def test_precision_does_not_hide_errors(self):
        row = [2, -139540.138, 3., 4., 10., 11., 12., .5, -.5, .5, .5]
        for kind, index, delta in [("block", 1, .002), ("block", 4, .001), ("block", 7, -1),
                                   ("panel", 0, 1), ("panel", 4, 1), ("panel", 7, 1),
                                   ("tile", 3, .001), ("room", 2, .001)]:
            with self.subTest(kind=kind, index=index):
                b = row.copy()
                b[index] += delta
                check = geometry({kind: [tuple(row)]}, {kind: [tuple(b)]})
                self.assertEqual(check["gameplay_differences"][kind]["changed"], 1)

    def test_malformed(self):
        for data in (report(63), report(first="nan"), report(bad=True)):
            with self.assertRaises(ValueError):
                read(data)


if __name__ == "__main__":
    unittest.main()
