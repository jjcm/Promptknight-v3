"""Exercise the all-edge probe independent of any private plates."""
from pathlib import Path
import sys
import unittest

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import edge_peaks


class EdgePeaks(unittest.TestCase):

    def test_quantitative_matches_including_duplicate_points(self):
        rng=np.random.default_rng(634)
        points=rng.normal(size=(47,165,3)).astype('f4')
        points[32:]=points[17:32]
        pair=rng.integers(165,size=(1093,2),dtype='u4')
        peaks=np.zeros(len(pair),'f4')
        when=np.zeros(len(pair),'u4')
        with edge_peaks.kernel() as update:
            for start in (0,19,38):update(points[start:start+19],pair,peaks,when,start)
            delta=points[:,pair[:,0]]-points[:,pair[:,1]]
            distance=(delta*delta).sum(2)
            np.testing.assert_array_equal(distance.max(0),peaks)
            np.testing.assert_array_equal(distance.argmax(0),when)
            for arg in (points[:,:,::-1],points.astype('f8'),points[:,:,:2]):
                with self.assertRaises(ValueError):update(arg,pair,peaks,when,0)
            with self.assertRaises(ValueError):update(points,pair+100,peaks,when,0)
            points[5,:,:]=np.nan
            with self.assertRaises(ValueError):update(points,pair,peaks,when,0)

    def test_numbers_drop_local_indices_and_keep_earlier_runs_separate(self):
        latest={'fridge':'fridgechecked'}
        raw=dict(frames=3,edges=2,welded_splits=1,lip_splits=0,tracks=1,over_5pct=2,over_10pct=1,
                 vertex_indices=[456,956],note='operator')
        rows={('fridge','fridgechecked'):raw,('fridge','fridgeframe'):raw}
        result=edge_peaks.numbers(rows,latest)
        self.assertEqual(result['totals']['edge_frames'],6)
        self.assertEqual(set(result['earlier']),{'fridgeframe'})
        self.assertNotIn('note',str(result))
        self.assertNotIn('vertex_indices',str(result))
        with self.assertRaises(ValueError):
            edge_peaks.numbers({('fridge','unapproved'):raw},latest)
        with self.assertRaises(ValueError):
            edge_peaks.numbers({('fridge','fridgechecked'):dict(raw,edges='x')},latest)

    def test_closed_lips_keep_their_independent_motion(self):
        bones=[('head',-1,[1.,0.,1.]),('upperLip',0,[1.,0.,.04]),('mandible',0,[1.,0.,-.07])]
        m=dict(v=np.array([[0,0,0],[1,0,0],[2,2,0],[1,0,0],[1,1,0]],'f4'),
               f=np.array([[0,1,2],[2,3,4]]),weights=np.array([[1,0,0,0]]*5,'f4'),
               joints=np.zeros((5,4),'i8'))
        m['joints'][1,0]=1
        m['joints'][3,0]=2
        stats={}
        ids,pair,rest=edge_peaks.welded(m,bones=bones,stats=stats)
        self.assertEqual(stats['lip_splits'],1)
        self.assertEqual(len(ids),5)
        self.assertEqual(len(pair),6)
        bones[2]=('mandible',0,[2.,1.,2.])
        with self.assertRaises(ValueError):edge_peaks.welded(m,bones=bones)
        bones[2]=('elbow',0,[1.,0.,-.07])
        with self.assertRaises(ValueError):edge_peaks.welded(m,bones=bones)

    def test_coincident_seams_and_cracked_weights(self):
        m=dict(v=np.array([[0,0,0],[1,0,0],[2,2,0],[1,0,0],[1,1,0]],'f4'),
               f=np.array([[0,1,2],[2,3,4]]),weights=np.array([[1,0,0,0]]*5,'f4'),
               joints=np.zeros((5,4),'i8'))
        ids,pair,rest=edge_peaks.welded(m)
        self.assertEqual(len(rest),5)
        self.assertEqual(len(ids),4)
        m['joints'][3,0]=2
        with self.assertRaises(ValueError):edge_peaks.welded(m)
        m['joints'][3,0]=0
        m['f'][0,0]=-1
        with self.assertRaises(ValueError):edge_peaks.welded(m)


if __name__=='__main__':unittest.main()
