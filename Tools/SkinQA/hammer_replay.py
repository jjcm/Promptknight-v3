"""Measure recovery after known losses of camera evidence on a finished job.

The source folder is opened only for reading. All solves run in a private
temporary tree. Only aggregate frame counts and checks leave the tree.
"""
from contextlib import chdir
import argparse,json,os,re,shutil,sys,tempfile
from pathlib import Path
from unittest.mock import patch
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Forge'))
import hammer_clear,hammer_recovery,hammer_review,hammer_track
from footage import digest


def challenge(job):
    job=job.resolve(strict=True)
    role=job.name
    if not re.fullmatch('[a-z0-9_]{1,64}',role):raise ValueError('Unexpected actor id')
    source=Path('runs')/role
    with chdir(job):
        _,meta=hammer_review.selected(role)
    take=meta['take']
    clip=source/'clips'/take
    bind=Path('Binds/Local')/role
    asset=Path('assets')/role/'creature.json'
    want=[r['beat']['contact'] for r in meta['strikes']]
    report=dict(rig=meta['rig'],originalFrames=want,trials=[])
    with tempfile.TemporaryDirectory() as temp,chdir(temp):
        for path in (bind/'surface.npz',bind/'rig.json',clip/'fit.npz',clip/'mallet.npz',
                     source/'ref/mallet.npz',source/'films'/(take+'.mp4'),asset):
            if (job/path).resolve()!=job/path:raise ValueError('Expected private local files')
            path.parent.mkdir(exist_ok=True,parents=True)
            shutil.copyfile(job/path,path)
        if digest(clip/'fit.npz')!=meta['motion'] or digest(bind/'surface.npz')!=meta['surface']:
            raise ValueError('Motion or surface changed')
        cfg=json.loads(asset.read_bytes())
        cfg['bind']=str(bind)
        asset.write_text(json.dumps(cfg))
        # Recompute camera tracks from the verified movie and reference.
        # Preserve cuff, shoulder, and gripping-hand choices. A wide grip
        # can be necessary even on a take that was filmed with both hands.
        side,front,head,scale=hammer_track.run(role,take,replace=True,cache=False)
        options=dict(cuffs=tuple(meta.get('adjusted_cuffs',())),compact=bool(meta.get('compact_grip')),
                     support_roll=meta.get('support_roll_rad',.45),windup='windup_pitch_rad' in meta,
                     reach=meta.get('shoulder_reach',0),solo=meta.get('one_hand'))
        if options['solo']:
            report.update(grip=options['solo'],filmed_one_hand=meta['recorded_one_hand'])
        for case in ('control','profile_hidden','both_hidden','both_fixed'):
            a,b=side.copy(),front.copy()
            if case!='control':
                a[:,:2]=side[0,:2]
                a[:,2]=0.
            if case in ('both_hidden','both_fixed'):
                b[:,:2]=front[0,:2]
                b[:,2]=0.
            if case=='both_fixed':a[:,2]=b[:,2]=2.
            with patch.object(hammer_track,'run',return_value=(a,b,head,scale)),\
                    patch.object(hammer_track,'front_first',return_value=(a,b)):
                try:
                    result=hammer_clear.measure(role,take,180000,save=False,**options)
                except hammer_recovery.NoArc:
                    if case=='control':raise
                    report['trials'].append(dict(case=case,status='no_arc'))
                    continue
                if case=='both_fixed':raise ValueError('Clear static views passed')
                if meta.get('recorded_one_hand') and (case=='both_hidden' or
                        result.get('arc_source')=='two_wrists'):
                    raise ValueError('A free hand cannot reconstruct a missing tool')
                hits=[s['beat']['contact'] for s in result['strikes']]
                status=hammer_review.obstruction(result) or 'accepted'
                if case=='control' and (result['performance']!=meta['performance'] or status!='accepted'):
                    raise ValueError('Baseline changed')
                report['trials'].append(dict(case=case,status=status,method=result.get('arc_source','profile'),
                     frames=hits,maxFrameError=max(min(abs(x-y) for y in want) for x in hits),
                     maxSlipCm=round(max(s['maxSlip'] for s in result['strikes']),4),
                     handleCm=round(min(s['handle'][0] for s in result['strikes']),4)))
        if (clip/'clearance.json').exists():raise RuntimeError('Unexpected diagnostic write')
    return report


if __name__=='__main__':
    os.umask(0o077)
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('job',nargs='+',type=Path)
    args=cli.parse_args()
    print(json.dumps([challenge(f) for f in args.job],indent=2))
