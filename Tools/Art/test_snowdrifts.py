"""Geometry regression tests for the snow depth bake."""
import unittest

import numpy as np

from biome_paint import blur, smooth
from snowdrifts import (CELL, EASE, N, PINHOLE, PITCH, X0, Y0, check_surface, infill, pack, pillow,
                        pinholes, sculpt, settle, shore_lift, signed_distance)


class SnowContact(unittest.TestCase):
    def setUp(self):
        self.cell = np.zeros(1, dtype=CELL)
        self.cell["key"][0] = X0 + 1024 * Y0
        self.samples = self.cell["sample"][0]
        self.keep = np.zeros((N + 1, N + 1), bool)
        self.terrain = np.zeros((Y0 + 2, X0 + 2), dtype="<i2")
        self.corners = self.terrain[-2:, -2:]

    def test_both_sides_of_diagonal(self):
        mid = N // 2
        self.keep[mid, mid] = True
        self.samples[mid, mid] = (105, 128)
        self.assertEqual(check_surface(self.cell, self.keep, self.terrain), 4)

    def test_steep_snow_lip_on_both_halves(self):
        mid = N // 2
        self.keep[mid, mid] = True
        # The midpoint is 187.5 cm from each edge. A 25 cm lift gives a
        # grade of 388/375, just under tan(46°). One more stored unit
        # (0.25 cm) takes the steepest child to 388.5/375, over the limit.
        for corners in ([[0, 338], [0, 338]], [[338, 0], [338, 0]],
                        [[0, 0], [338, 338]], [[338, 338], [0, 0]]):
            with self.subTest(corners=corners):
                self.corners[:] = corners
                self.samples[mid, mid] = (100, 128)
                self.assertEqual(check_surface(self.cell, self.keep, self.terrain), 4)
                self.samples[mid, mid] = (101, 128)
                with self.assertRaisesRegex(ValueError, "blocks a walkable face"):
                    check_surface(self.cell, self.keep, self.terrain)

    def test_existing_cliff_and_unreachable_sample(self):
        self.corners[0, 1] = 500
        self.samples[1, 1, 0] = 255
        self.assertEqual(check_surface(self.cell, self.keep, self.terrain), 2)

    def test_last_split_at_shared_boundary(self):
        # This child slopes along both axes. Its gradient goes from
        # (36, 386)/375 to (38, 388)/375. Only the combined slope
        # of the second case crosses the threshold.
        height = np.zeros((2 * N + 1, 2 * N + 1), dtype="u1")
        shade = np.zeros_like(height)
        ground = np.zeros((Y0 + 3, X0 + 3), dtype="<i2")
        ground[Y0:, :] = np.array([0, 350, 700])[:, None]
        height[N - 1, N] = 18
        self.assertTrue(pack(height, shade, 0, ground).startswith(b"PND1"))
        height[N - 1, N] = 19
        with self.assertRaisesRegex(ValueError, "blocks a walkable face"):
            pack(height, shade, 0, ground)

    def test_unmatched_edge(self):
        self.keep[1, 1] = True
        with self.assertRaisesRegex(ValueError, "unmatched terrain splits"):
            check_surface(self.cell, self.keep, self.terrain)


def blob(shape, cx, cy, rx, ry=None):
    """Soft-edged elliptical deposit; radii in fine samples."""
    ry = rx if ry is None else ry
    y, x = np.mgrid[0:shape[0], 0:shape[1]].astype(np.float32)
    q = np.hypot((x - cx) / rx, (y - cy) / ry)
    return np.clip(.5 + (1 - q) * min(rx, ry), 0, 1).astype(np.float32)


def mainland(shape, width):
    snow = np.zeros(shape, np.float32)
    snow[:, :width] = 1
    return snow, snow > .43


def grade(lift):
    return float(np.hypot(*np.gradient(lift / PITCH)).max())


def legacy(snow, crests=0.):
    _, distance = signed_distance(snow)
    return (shore_lift(distance) + crests * smooth(.2, .91, snow)) * smooth(.014, .71, snow)


class SnowShape(unittest.TestCase):
    def setUp(self):
        self.broad = blob((81, 81), 40, 40, 24)
        self.ice, self.reach = signed_distance(self.broad)

    def test_signed_distance_and_shore(self):
        self.assertEqual(self.ice[40, 40], 1)
        self.assertEqual(self.ice[0, 0], 0)
        self.assertAlmostEqual(float(self.reach[40, 40]), 24 * PITCH, delta=2 * PITCH)
        self.assertLess(self.reach[40, 70], 0)
        rim = shore_lift(np.array([-60., 100., 230., 460., 700.], np.float32))
        self.assertEqual(rim[0], 0)
        self.assertGreater(rim[2], 35)
        self.assertTrue(0 < rim[3] < rim[2])
        self.assertEqual(rim[4], 0)

    def test_pillow_keeps_the_lip_and_never_dips(self):
        d = np.linspace(-100, 5000, 2000).astype(np.float32)
        full = pillow(d)
        self.assertEqual(full[0], 0)
        self.assertTrue(np.all(np.diff(full) >= -1e-4))
        self.assertLessEqual(full.max(), 47.)
        self.assertGreater(full[-1], 46.)
        edge = d < 150
        np.testing.assert_allclose(full[edge], shore_lift(d[edge]), atol=1.)

    def test_settle_stays_under_ceiling(self):
        out = settle(np.array([0., 30., 52., 55., 70., 200.], np.float32))
        np.testing.assert_allclose(out[:3], [0., 30., 52.])
        self.assertTrue(np.all(np.diff(out) > 0))
        self.assertLessEqual(out.max(), 60.)

    def test_pinholes(self):
        ice = np.ones((60, 60), np.uint8)
        ice[10:14, 10:14] = 0
        ice[30:50, 30:50] = 0
        ice[0:3, 40:43] = 0
        self.assertGreater(400, PINHOLE)
        gaps = pinholes(ice)
        self.assertTrue(gaps[10:14, 10:14].all())
        self.assertEqual(gaps.sum(), 16)

    def test_infill_weights(self):
        snow, winter = mainland((120, 200), 80)
        snow = np.maximum(snow, blob(snow.shape, 95, 60, 22))
        snow = np.maximum(snow, blob(snow.shape, 170, 60, 12))
        weight = infill(*signed_distance(snow), winter)
        self.assertEqual(weight[60, 170], 1)
        self.assertEqual(weight[60, 100], 1)
        # The taper must start at the neck, even on the first winter cells.
        self.assertTrue(.95 < weight[60, 75] < 1)
        self.assertTrue(0 < weight[60, 80 - 27] < weight[60, 75])
        self.assertEqual(weight[60, 80 - int(EASE / PITCH) - 3], 0)
        self.assertEqual(infill(self.ice, self.reach)[40, 40], 1)

    def test_broad_patch_is_full(self):
        lift = sculpt(self.broad)
        heart = float(lift[40, 40])
        self.assertEqual(legacy(self.broad)[40, 40], 0)
        self.assertGreater(heart, 42.)
        self.assertAlmostEqual(heart, float(lift.max()), delta=.01)
        # Walk inward from the rim: depth never falls back.
        self.assertTrue(np.all(np.diff(lift[40, 10:41]) >= -1e-3))
        rim = (self.reach > 60) & (self.reach < 160)
        self.assertGreater(lift[rim].mean(), .95 * legacy(self.broad)[rim].mean())
        self.assertGreater(heart, lift[rim].mean() + 8)
        self.assertLess(grade(lift), .46)
        self.assertFalse(lift[self.reach < -100].any())

    def test_medium_long_and_small_deposits(self):
        for rx, ry, least in ((10, 10, 40.), (30, 9, 40.), (3, 3, 25.)):
            with self.subTest(rx=rx, ry=ry):
                snow = blob((81, 81), 40, 40, rx, ry)
                lift = sculpt(snow)
                self.assertGreater(lift[40, 40], least)
                self.assertAlmostEqual(float(lift[40, 40]), float(lift.max()), delta=.5)
                self.assertGreater(lift[40, 40], lift[40 + ry, 40])
                self.assertLess(grade(lift), .46)
        speck = np.zeros((9, 9), np.float32)
        speck[4, 4] = 1
        tiny = sculpt(speck)
        self.assertTrue(np.isfinite(tiny).all())
        self.assertTrue(0 <= tiny.min() and tiny.max() < 15.)

    def test_no_pit_over_a_pinhole(self):
        snow = self.broad * (1 - blob(self.broad.shape, 40, 40, 3))
        np.testing.assert_allclose(sculpt(snow), sculpt(self.broad), atol=.01)

    def test_continuous_winter_keeps_its_transition(self):
        snow, winter = mainland((40, 80), 60)
        crests = 12 * blob(snow.shape, 30, 20, 6)
        lift = sculpt(snow, crests, winter)
        np.testing.assert_allclose(lift, legacy(snow, crests), atol=1e-4)
        self.assertGreater(lift[5, 50:60].max(), 30.)
        self.assertEqual(lift[5, 20], 0)
        self.assertGreater(lift[20, 30], 5.)

    def test_vast_body_without_mask_stays_open(self):
        snow, _ = mainland((12, 130), 120)
        lift = sculpt(snow)
        self.assertGreater(lift[:, 110:120].max(), 30.)
        self.assertFalse(lift[:, :90].any())

    def test_connected_lobe_is_filled(self):
        snow, winter = mainland((120, 140), 80)
        snow = np.maximum(snow, blob(snow.shape, 95, 60, 22))
        self.assertEqual(legacy(snow)[60, 95], 0)
        lift = sculpt(snow, None, winter)
        self.assertGreater(lift[60, 95], 42.)
        # From the tip of the lobe inward the pillow only rises, then eases
        # down once into open winter without a second ridge.
        walk = lift[60, :125][::-1]
        top = int(np.argmax(walk))
        self.assertTrue(np.all(np.diff(walk[:top + 1]) >= -1e-3))
        self.assertTrue(np.all(np.diff(walk[top:]) <= 1e-3))
        self.assertEqual(lift[60, 10], 0)
        self.assertLess(grade(lift), .46)

    def test_severed_scrap_of_winter_is_filled(self):
        snow, winter = mainland((81, 161), 60)
        scrap = blob(snow.shape, 110, 40, 24)
        snow = np.maximum(snow, scrap)
        winter[:, 100:110] |= scrap[:, 100:110] > .43
        lift = sculpt(snow, None, winter)
        self.assertGreater(lift[40, 110], 42.)
        np.testing.assert_allclose(lift[:, :70], legacy(snow)[:, :70], atol=1e-4)

    def test_crest_on_deposit_respects_limits(self):
        plain = sculpt(self.broad)
        lift = sculpt(self.broad, np.full(self.broad.shape, 24., np.float32))
        self.assertGreater(lift[40, 40], plain[40, 40])
        self.assertLessEqual(lift.max(), 60.)
        self.assertLess(grade(blur(lift, .62)), .46)
        np.testing.assert_array_equal(plain, sculpt(self.broad))

    def test_empty_and_packed(self):
        self.assertFalse(sculpt(np.zeros((17, 17), np.float32)).any())
        self.assertFalse(sculpt(np.zeros((17, 17), np.float32), None, np.zeros((17, 17), bool)).any())
        side = 8 * N + 1
        lift = sculpt(blob((side, side), 32, 32, 18))
        height = np.rint(lift * 4).astype("u1")
        ground = np.zeros((Y0 + 9, X0 + 9), dtype="<i2")
        self.assertTrue(pack(height, np.zeros_like(height), 0, ground).startswith(b"PND1"))


if __name__ == "__main__":
    unittest.main()
