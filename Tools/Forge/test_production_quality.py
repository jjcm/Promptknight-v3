"""Exercise the acceptance boundary without generating or retaining player data."""
import unittest
from pathlib import Path
from types import SimpleNamespace
from contextlib import chdir
import tempfile

from courier import read,save
import production_quality as q


def fixture(kind='biped',legs=2):
    def peak(value):return {'max':value}
    motion={}
    bounds={}
    grips={}
    for name in q.TRACKS:
        loop=name in q.GAITS
        clip=dict(frames=64,duration_seconds=1.,loop=loop,footing={},max_fk_error_cm=0.,
                  edge_length_ratio=dict(p01=.65,p99=1.2),worst_joint='knee',worst_frame=4,
                  angular_step_degrees=peak(6.),angular_speed_degrees=peak(360.))
        motion[name]=clip
        bounds[name]=dict(low=0.,high=110.,radius=52.,bone='pad')
        if loop:
            clip['seam_degrees']=peak(3.)
            for j in range(legs):
                clip['footing'][str(j)]=dict(frames=28,gap_cm=peak(.02),integrated_slide_cm=.04,
                                              grounded_step_cm=peak(.019))
        if name in q.ARMED:
            clip.update(face_gap_cm=2.,gear_floor_cm=12.,prop_accel_cm_per_60hz_step2=peak(.2))
            if kind in q.HANDS:
                release=name.startswith('reload')
                clip.update(rear_grip_error_cm=peak(.02),fore_grip_distance_cm=peak(27. if release else .1),
                            heading_offset_degrees=peak(2.),skin_clearance_cm=.6)
                grips[name]=dict(frames=64,primary=dict(samples=22,release=False,min_distance_cm=dict(min=-.6,max=.01)),
                                 support=dict(samples=32,release=release,min_distance_cm=dict(min=-.5,max=26. if release else .01)))
    return dict(kind=kind,motion=motion,bounds=bounds,grips=grips,feet=legs)


class Quality(unittest.TestCase):
    def test_oversize_packet_tries_lossless_before_altering_surface(self):
        import pack, zlib, struct
        from unittest.mock import patch
        raw=bytes(range(128))*2048
        ordinary=zlib.compress(raw,3)
        tight=zlib.compress(raw,9)
        self.assertLess(len(tight),len(ordinary))
        header=b'PNS7'+struct.pack('<I',len(raw))
        with patch('pack.zlib.compress',wraps=zlib.compress) as compressor:
            self.assertEqual(pack.encode_packet(b'PNS7',raw,len(header+ordinary)),header+ordinary)
            compressor.assert_called_once_with(raw,3)
        encoded=pack.encode_packet(b'PNS7',raw,len(header+ordinary)-1)
        self.assertEqual(encoded,header+tight)
        self.assertEqual(zlib.decompress(encoded[8:]),raw)
        self.assertEqual(pack.encode_packet(b'PNS7',raw,1),encoded)
        self.assertEqual(pack.encode_packet(b'PNS7',raw,1,repack=True),encoded)

    def test_known_body_plans(self):
        self.assertEqual((len(q.TRACKS),len(q.ARMED)),(51,31))
        with self.assertRaises(ValueError):q.assess(**fixture('crawler',4))
        self.assertEqual(q.assess(**fixture('crawler',4),forearms=True)['contacts'],48)
        for kind,feet in [('biped',2),('quadruped',4),('crawler',6),('crawler',8),('crawler',10),
                          ('ray',0),('hover',0),('radial',0),('serpent',0)]:
            report=q.assess(**fixture(kind,feet))
            self.assertTrue(report['passed'])
            self.assertEqual(report['contacts'],12*feet)
            self.assertFalse(report['warnings'])
            self.assertEqual(report['frames'],51*64)

    def test_packed_contact_cannot_hide_an_open_grip_or_deep_clip(self):
        for raw,packed in ((1.4926,1.5012),(1.5012,1.4926)):
            data=fixture()
            pair=data['grips']['swap']
            pair['support']['min_distance_cm'].update(max=raw)
            pair['support']['packed_distance_cm']=dict(min=-.7,max=packed)
            pair['primary']['packed_distance_cm']=dict(min=-4.001,max=.12)
            result=q.assess(**data)
            self.assertEqual({(b['metric'],b['point'],b['value']) for b in result['blockers']},
                             {('palm_gap_cm','support',1.5012),('palm_depth_cm','primary',-4.001)})
            self.assertFalse(result['passed'])

    def test_check_packet_ranges_and_preserve_intentional_release(self):
        data=fixture()
        data['grips']['reload']['support']['packed_distance_cm']=dict(min=-.8,max=25.)
        self.assertTrue(q.assess(**data)['passed'])
        for invalid in (float('nan'),False,'2'):
            data['grips']['swap']['primary']['packed_distance_cm']=dict(min=-1.,max=invalid)
            with self.assertRaises(ValueError):q.assess(**data)

    def test_sharp_jump_and_loop(self):
        data=fixture('quadruped',4)
        turn=data['motion']['turn']
        turn.update(worst_joint='tail0',worst_frame=14,angular_step_degrees={'max':81.96})
        data['motion']['left']['seam_degrees']['max']=38.
        report=q.assess(**data)
        self.assertFalse(report['passed'])
        self.assertEqual(report['peaks']['joint_step_deg']['point'],'tail0@14')
        self.assertEqual({i['metric'] for i in report['blockers']},{'loop_join_deg','joint_step_deg'})

    def test_carry_touchdown_and_reversal(self):
        data=fixture('quadruped',4)
        carry=data['motion']['carry_smg']
        carry.update(angular_accel_deg_per_60hz_step2={'max':30.},accel_frame=7,accel_joint='elbowL')
        carry['footing']['3']['integrated_slide_cm']=2.4
        report=q.assess(**data)
        self.assertEqual(report['warnings'][0]['point'],'elbowL@7')
        self.assertEqual(report['blockers'][0]['track'],'carry_smg')

    def test_review_and_hard_limits(self):
        data=fixture()
        data['motion']['run']['footing']['1']['integrated_slide_cm']=.8
        report=q.assess(**data)
        self.assertTrue(report['passed'])
        self.assertEqual(report['warnings'][0]['metric'],'foot_slide_cm')
        data['motion']['run']['footing']['1']['integrated_slide_cm']=2.1
        data['motion']['fire_sniper']['skin_clearance_cm']=-6.
        data['grips']['aim_smg']['support']['min_distance_cm']['max']=3.
        data['motion']['reload']['rear_grip_error_cm']['max']=17.
        data['motion']['jump']['edge_length_ratio']['p99']=4.
        data['bounds']['sprint']['low']=-7.
        report=q.assess(**data)
        self.assertFalse(report['passed'])
        self.assertEqual({i['metric'] for i in report['blockers']},
                         {'foot_slide_cm','skin_clearance_cm','palm_gap_cm','rear_grip_cm','stretched_edge_p99','lowest_cm'})

    def test_opaque_and_skin_eyes(self):
        data=fixture()
        self.assertTrue(q.assess(**data,socket={'enabled':False})['passed'])
        eyes=[dict(coverage=1.,contrast=.7,repaired=.01) for _ in range(2)]
        eyes[1]['coverage']=.61
        report=q.assess(**data,socket=dict(enabled=True,eyes=eyes))
        self.assertFalse(report['passed'])
        self.assertEqual(report['blockers'][0]['point'],1)

    def test_missing_or_invalid_measurements_do_not_pass(self):
        for change in [lambda d:d['motion'].pop('jump'),
                       lambda d:d['grips']['reload']['primary'].update(release=True),
                       lambda d:d['grips']['aim_pistol'].update(frames=1),
                       lambda d:d['motion']['walk']['footing'].pop('0'),
                       lambda d:d['motion']['run']['footing']['1'].update(frames=0),
                       lambda d:d['motion']['idle'].update(duration_seconds=float('nan')),
                       lambda d:d['bounds']['idle'].update(low=float('-inf'))]:
            data=fixture()
            change(data)
            with self.assertRaises(ValueError):q.assess(**data)

    def test_refit_receipt_records_only_selected_edits_and_known_limits(self):
        with tempfile.TemporaryDirectory() as folder,chdir(folder):
            job=SimpleNamespace(kind='biped',runfolder=Path('runs'),summary={})
            Path('runs/cut').mkdir(parents=True)
            info=dict(shoulder_refit=dict(style='fire',pass_number=1,reason='private'))
            for name in ('fire_smg','swap','private'):
                save(Path('runs/cut')/(name+'.json'),info)
            q.record(job,dict(blockers=[dict(metric=k) for k in ('rear_grip_cm','private','rear_grip_cm')]))
            self.assertEqual(job.summary,dict(weapon_refits=['fire_smg'],motion_checks=['rear_grip_cm']))
            save(Path('runs/cut/fire_smg.json'),{})
            q.record(job,dict(blockers=[]))
            self.assertEqual(job.summary,dict(weapon_refits=[],motion_checks=[]))

    def test_grade_counts_unique_published_actions_only(self):
        source=fixture()
        source['motion']['idle']['angular_step_degrees']['max']=32.
        clean=q.assess(**source)
        self.assertTrue(clean['warnings'])
        self.assertEqual(q.grade(clean),dict(grade='normal',affected_animations=[]))
        self.assertIsNone(q.grade(clean,hammer=True))
        self.assertEqual(q.grade(clean,hammer=True,exhausted=True)['affected_animations'],['swing'])
        source['motion']['aim_pistol']['rear_grip_error_cm']['max']=2.
        source['grips']['aim_pistol']['primary']['min_distance_cm']['max']=2.4
        report=q.assess(**source)
        self.assertEqual(len(report['blockers']),2)
        self.assertIsNone(q.grade(report))
        self.assertEqual(q.grade(report,exhausted=True),dict(grade='imperfect',affected_animations=['aim_pistol']))
        self.assertEqual(q.grade(report,hammer=True,exhausted=True)['affected_animations'],['aim_pistol','swing'])
        source['motion']['left']['footing']['0']['integrated_slide_cm']=3.5
        pair=q.assess(**source)
        self.assertEqual(q.grade(pair,exhausted=True)['affected_animations'],['aim_pistol','left'])
        self.assertIsNone(q.grade(pair,hammer=True,exhausted=True))
        source['bounds']['idle']['low']=-6.
        self.assertIsNone(q.grade(q.assess(**source),exhausted=True))

    def test_no_concession_for_missing_evidence_geometry_or_severe_motion(self):
        for metric,value in [('fk_error_cm',.002),('compressed_edge_p01',.20),
                ('stretched_edge_p99',4.),('eye_coverage',.75),('not_a_gate',1),
                ('joint_step_deg',159.),('palm_gap_cm',43.),('palm_gap_cm',float('nan'))]:
            self.assertIsNone(q.affected([dict(track='carry_smg',metric=metric,value=value)]),metric)
        for invalid in [None,[],{},dict(blockers=[],passed=False),dict(blockers=[],passed=True,tracks=51,frames=0)]:
            if isinstance(invalid,dict):self.assertIsNone(q.grade(invalid,exhausted=True))
        self.assertIsNone(q.affected([dict(track='swing_v3',metric='gun_floor_cm',value=-3.)]))

    def test_private_verdict_retains_strict_blockers_in_receipt(self):
        with tempfile.TemporaryDirectory() as folder,chdir(folder):
            job=SimpleNamespace(key='study',kind='quadruped',bind=Path('bind'),runfolder=Path('runs'),summary={})
            for path in (job.bind,job.runfolder,Path('Export')):path.mkdir()
            data=fixture(job.kind,4)
            data['bounds']['walk']['low']=-6.1
            save(job.bind/'rig.json',dict(aux={}))
            save(job.runfolder/'cut_audit.json',data['motion'])
            save(Path('Export/study.bounds.json'),data['bounds'])
            with self.assertRaises(ValueError):q.verify(job)
            job.grade_review=True
            job.imperfect_swing=True
            report=q.verify(job)
            self.assertEqual(report['affected_animations'],['swing','walk'])
            self.assertFalse(report['passed'])
            self.assertEqual(report['grade'],'imperfect')
            self.assertEqual(read(Path('Export/study.quality.json'))['blockers'][0]['metric'],'lowest_cm')
            job.grade_review=False
            with self.assertRaises(ValueError):q.verify(job)

    def test_stale_success_is_replaced_on_failure(self):
        with tempfile.TemporaryDirectory() as folder,chdir(folder):
            job=SimpleNamespace(key='study',kind='quadruped',bind=Path('bind'),runfolder=Path('runs'))
            for path in (job.bind,job.runfolder,Path('Export')):path.mkdir()
            data=fixture(job.kind,4)
            save(job.bind/'rig.json',dict(aux={}))
            save(job.runfolder/'cut_audit.json',data['motion'])
            save(Path('Export/study.bounds.json'),data['bounds'])
            self.assertTrue(q.verify(job)['passed'])
            data['motion']['idle'].pop('angular_step_degrees')
            save(job.runfolder/'cut_audit.json',data['motion'])
            with self.assertRaises(ValueError):q.verify(job)
            self.assertFalse(read(Path('Export/study.quality.json'))['passed'])

if __name__=='__main__':unittest.main()
