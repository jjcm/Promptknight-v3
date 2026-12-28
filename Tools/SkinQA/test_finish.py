"""Reject mixed camera sources, altered stamps or incomparable decoded meshes."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import sys
import unittest
from unittest.mock import patch

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import finish_compare as compare


def dummy(steps=(0.,0.)):
    mesh=dict(v=np.zeros((2,3)),n=np.zeros((2,3)),uv=np.zeros((2,2)),f=np.array([[0,1,0]]),
              tex=np.zeros((1,1,3)),joints=np.zeros((2,4),int),weights=np.tile([1.,0.,0.,0.],(2,1)))
    records=[struct.pack('<3f4h',x,0,0,0,0,0,32767) for x in steps]
    return [('pelvis',-1,(0.,0.,0.))],mesh,{'idle':(1.,0,False,records)}


class Replay(unittest.TestCase):
    def test_every_vertex_at_each_frame(self):
        result=compare.measure(dummy(),dummy((0.,2.)))
        self.assertEqual(result['peak_joint_cm'],2.)
        self.assertEqual(result['peak_vertex_cm'],2.)
        self.assertEqual(result['vertex_frames'],4)
        self.assertEqual(result['over_1cm'],2)
        self.assertEqual(result['over_1mm'],2)
        self.assertEqual(result['track_changes'],1)
        self.assertEqual(compare.measure(dummy(),dummy())['track_changes'],0)

    def test_rejects_changed_sources_or_track_lengths(self):
        for field in ('v','n','uv','tex'):
            right=dummy()
            right[1][field][0]+=1.
            with self.assertRaises(ValueError):compare.measure(dummy(),right)
        with self.assertRaises(ValueError):compare.measure(dummy(),dummy((0.,0.,0.)))
        with self.assertRaises(ValueError):compare.measure(dummy(),dummy((0.,float('nan'))))

    def test_receipt_bound_to_approved_records(self):
        with TemporaryDirectory() as tmp:
            src=Path(tmp)/'a/gorilla'
            dst=Path(tmp)/'b/gorilla'
            for p in (src,dst):
                p.mkdir(parents=True)
                (p/'surface-complete.json').touch()
            cues={str(i):('take',str(i)) for i in range(51)}
            state=dict(revision=76,result='fixed',portrait='ok')
            rec=dict(slot='gorilla',source_revision=76,worker_revision=76,surface_receipt=True,
                     replayed_parent=False,interruptions=0,warnings=1,elapsed_s=10.,
                     matched_package=True,matched_portrait=True,tracks=51,new_films=0,matched_films=51)
            def test(receipt,after=state,films=cues):
                (dst/'sweep.json').write_text(json.dumps(receipt))
                with patch.object(compare,'reviewed',side_effect=[(state,cues,1),(after,films,1)]):
                    return compare.trial(src,dst,'gorilla')
            self.assertEqual(test(rec)['tracks'],51)
            for failure in (dict(warnings=0),dict(worker_revision=77),dict(surface_receipt=False),
                            dict(matched_package=False),dict(matched_portrait=False),dict(elapsed_s=0),
                            dict(replayed_parent=True),dict(interruptions=1),dict(new_films=1)):
                with self.assertRaises(ValueError):test(dict(rec,**failure))
            with self.assertRaises(ValueError):
                test(rec,films={**cues,'25':('another','25')})
            with self.assertRaises(ValueError):
                test(dict(rec,matched_package=False),after=dict(state,result='changed'))
            (dst/'surface-complete.json').unlink()
            with self.assertRaises(ValueError):test(rec)


if __name__=='__main__':unittest.main()
