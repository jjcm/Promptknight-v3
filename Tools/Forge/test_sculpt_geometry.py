import unittest
import numpy as np
import sculpt_geometry as geometry


class DenseSource(unittest.TestCase):
    def test_high_density_has_a_separate_memory_reserve(self):
        self.assertGreater(geometry.budget(9_939_746, 20_584_372), 30_000)
        self.assertEqual(geometry.budget(5_000_000, 11_000_000), 0)
        for shape in [(3, 0), (0, 3), (geometry.MAX_VERTICES+1, 1), (3, geometry.MAX_FACES+1)]:
            with self.assertRaises(ValueError):
                geometry.budget(*shape)

    def test_reject_before_narrowing_to_gpu_index_type(self):
        v = np.eye(3, dtype='f')
        f = np.array([[0, 1, 2]], dtype='i4')
        self.assertEqual(geometry.validate(v, f), 0)
        for broken in (np.array([[0, 1, 1 << 32]]), -f, f+1, f[:0], f.ravel(), f.astype('f')):
            with self.assertRaises(ValueError):
                geometry.validate(v, broken)
        for broken in (v.ravel(), v[:0], v.astype('i'), v+np.nan, v+np.inf):
            with self.assertRaises(ValueError):
                geometry.validate(broken, f)


if __name__ == '__main__':
    unittest.main()
