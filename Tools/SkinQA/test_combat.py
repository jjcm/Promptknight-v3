"""CSV controls for real Unreal gameplay checks. No Unreal process required."""
import csv
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parent))
import combat
import report


class Samples(unittest.TestCase):
    def setUp(self):
        session=tempfile.TemporaryDirectory()
        self.addCleanup(session.cleanup)
        self.root=Path(session.name)
        self.source=self.root/'actor.csv'

    def table(self,rows,name='actor'):
        with (self.root/(name+'.csv')).open('w',newline='') as f:
            writer=csv.DictWriter(f,fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)

    def drives(self):
        return [dict(skin='test',weapon=g,profile=p,hz=hz,frames=hz*12,tracks=51,
                     grip_max_cm=.42,plant_p95_cm=.09,joint_max_deg=41.,root_max_cm=12.,
                     slide_max_cm_per_frame=2.,slide_p95_cm_per_frame=.5,
                     joint_p95_deg=16.,gear_turn_max=40.)
                for g in range(5)for p in range(8)for hz in combat.HZ]

    def test_matrix(self):
        rows=self.drives()
        def run(log='Night drive checks completed'):
            self.table(rows)
            return combat.drive(self.source,'test',log)
        result=run()
        self.assertEqual(result['frames'],177120)
        self.assertEqual(result['failures'],0)
        self.assertEqual(run('Night drive checks failed')['failures'],1)
        rows[-1]['joint_max_deg']=85.
        self.assertEqual(run()['failures'],1)
        rows[-1]['joint_max_deg']=float('nan')
        with self.assertRaises(ValueError):run()
        rows[-1]=rows[0]
        with self.assertRaises(ValueError):run()
        rows.pop()
        with self.assertRaises(ValueError):run()

    def test_choice_belongs_to_this_exact_export(self):
        package=self.root/'actor.pns'
        package.write_bytes(b'first version')
        self.assertFalse(combat.solo_grip(package))
        data=dict(sha256=combat.digest(package),mallet={'one_hand':'wide'})
        package.with_suffix('.json').write_text(json.dumps(data))
        self.assertTrue(combat.solo_grip(package))
        package.write_bytes(b'changed')
        with self.assertRaises(ValueError):combat.solo_grip(package)

    def test_playback_separates_the_right_grip_from_the_free_hand(self):
        good=dict(right_hand_cm=.48,left_hand_cm=1.001)
        self.assertEqual(combat.hands([good])['slips'],0)
        bad=combat.hands([good,dict(right_hand_cm=.481,left_hand_cm=1.)])
        self.assertEqual((bad['slips'],bad['brushes']),(1,1))
        for data in [[],[dict(left_hand_cm=2)],[dict(good,left_hand_cm=1.e30)],
                     [good,dict(good,right_hand_cm=float('nan'))]]:
            with self.assertRaises(ValueError):combat.hands(data)

    def test_melee_rejects_partial_samples(self):
        rolls=[dict(skin='test',station=i,stroke=j,at=.23+.928*j+.79*26/60,
                    plane_gap_cm=.01,frame_gap_cm=.02,closest_cm=.1,sole_cm=1.,grip_cm=.003,
                    peak_deg=18.,step_cm=6.,plane_offset_cm=10.)
               for i in range(1,7)for j in range(12)]
        poses=[]
        for i in range(1,7):
            for j in range(721):
                t=j/60-.23
                stroke=max(0,min(11,int(t/.928)))
                phase=max(0.,min(1.,(t-.928*stroke)/.79))
                poses.append(dict(skin='test',station=i,stroke=stroke,tick=j,
                                  phase=round(phase,4),ankle_error_cm=0.))
        tools=[dict(p,vertices=1000,every=1,bell_cm=.7,shaft_cm=.4,trim_cm=.1,collar_cm=.2)
               for p in poses]
        self.table(rolls)
        self.table(poses,'actor-poses')
        def check():
            self.table(tools,'actor-tool')
            return combat.hammer(self.source,'test','Night practice checks 72/72 contacts')
        clear=check()
        self.assertEqual(clear['surface']['vertices'],4326000)
        self.assertGreaterEqual(clear['impact']['frames'],72)
        self.assertEqual(clear['failures'],0)
        tools[-1]['shaft_cm']=-.4
        clash=check()
        self.assertEqual(clash['surface']['core'],1)
        self.assertEqual(clash['closest']['shaft'],dict(station=6,stroke=11,tick=720,
                                                        phase=1.,gap_cm=-.4,joint=None))
        self.assertEqual(clash['impact']['core'],0)
        self.assertEqual(clash['failures'],1)
        tools[-1]['vertices']=850
        with self.assertRaises(ValueError):check()
        tools[-1]['vertices']=1000
        tools[-1]['phase']=poses[-1]['phase']=0.
        self.table(poses,'actor-poses')
        with self.assertRaises(ValueError):check()
        tools[-1]['phase']=poses[-1]['phase']=1.
        self.table(poses,'actor-poses')
        tools[-1]['every']=2
        with self.assertRaises(ValueError):check()
        tools.pop()
        with self.assertRaises(ValueError):check()

    def test_quantized_shaft_is_relative_to_its_support(self):
        import numpy as np
        import poses
        from types import SimpleNamespace
        from night_bundle import bundle
        path=combat.PROJECT/'Content/Wardrobe/guest_biscuit.pns'
        image,hammer,packet={},{},bytearray()
        _,_,bones,tracks,*_=bundle(path,portrait=image,hammer=hammer,swing=packet)
        rest=np.asarray([b[2] for b in bones])
        index={b[0]:i for i,b in enumerate(bones)}
        actor=SimpleNamespace(index=index,p=rest,h=image['size'][2],kind='quadruped',
                              aux={},surface=lambda:image['surface'])
        actor.at=lambda key:rest[index[key]]
        cuts=list(poses.frames(actor,bones,tracks,dict(track='run',frame=0),packet))
        shots=cuts[30:]
        self.assertEqual(len(shots),5*hammer['reps'])
        for rep in range(hammer['reps']):
            swing=shots[rep*5:(rep+1)*5]
            self.assertEqual([r[1]for r in swing if r[4]],[26])
            for *_,p,gear in swing:
                self.assertTrue(gear and np.isfinite(p.weapon).all())
                base=p.at(hammer['anchor'])
                self.assertLess(np.linalg.norm(p.weapon-base),actor.h*1.5)
                self.assertGreater(np.linalg.norm(gear[0]['v']-p.weapon,axis=1).max(),55.*hammer['scale'])

    def test_timing_requires_all_practice_stations(self):
        rows=[dict(skin='test',station=i,tick=j,phase=.12,us=99 if j<500 else 108)
              for i in range(1,7) for j in range(721)]
        self.table(rows)
        result=combat.timing(self.source,'test')
        self.assertEqual(result['median_us'],99.)
        self.assertEqual(result['p95_us'],108.)
        self.table(rows[:-1])
        with self.assertRaises(ValueError):combat.timing(self.source,'test')

    def test_broad_phase_verification_is_explicit(self):
        import mounted
        tag=self.root.name
        command='commandline="" '+' '.join(['-NightCast=test','-NightOut='+tag,
                '-NightCache='+tag,*combat.MODES['hammer']])
        for invalid in ('','-NightCheckSitesLater','-NightCheckSites -NightAllSites'):
            (self.root/(tag+'.log')).write_text(command+' '+invalid+'""\n')
            with self.assertRaisesRegex(ValueError,'broad phase verification'):
                mounted.analyze(self.root,{'test':{}},verify_hull=True)

    def test_report_tied_to_the_package(self):
        data=dict(run='test',mode='drive',sha256='a'*64,data=dict(hz=list(combat.HZ),
            frames=177120,combinations=240,failures=0))
        path=self.root/'test.drive.json'
        state=dict(result='a'*64)
        path.write_text(json.dumps(data))
        self.assertEqual(report.gameplay(self.root,'test','drive',state),data['data'])
        state['result']='b'*64
        with self.assertRaises(ValueError):report.gameplay(self.root,'test','drive',state)


if __name__=='__main__':unittest.main()
