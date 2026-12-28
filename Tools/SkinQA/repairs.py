"""Recheck privately held, reproducible synthetic failures without a GPU.

The JSON summary intentionally contains measurements only. All writes, including
motion diagnostics, go to a scratch copy rather than the selected plates or films.
"""
import argparse
from contextlib import chdir
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile

import cv2
import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import study


def read(path):return json.loads(path.read_bytes())


def verified(folder,case):
    expected=study.request(study.cases()[case])
    job=read(folder/'request.json')
    meta=read(folder/'binding.json')
    actor=read(folder/'spec.json')
    if (job!={**expected,'rig':'auto'} or meta['generator']!='TRELLIS.2'
            or not meta['verified'] or expected['id']!=meta['id'] or actor['id']!=meta['id']
            or actor['original']!=expected['prompt'] or (folder/'reference.jpg').exists()):
        raise ValueError('Use only the original private study subjects')
    return actor,meta


def crown(m):
    """Independent white-pearl detector for this specific two-eye test."""
    import studio
    v=m['v']
    size=384
    center=(v.max(0)+v.min(0))*.5
    frame=studio.project(m,size,size,studio.camera(0),np.ptp(v,0).max()*1.10/size,
                         size*.5,center,flat=True)[0]
    rgb=frame[:,:,:3]
    bright=(frame[:,:,3]>0)&(rgb.min(2)>180)&(np.ptp(rgb,axis=2)<36)
    bright[size//2:]=False
    _,_,stats,centers=cv2.connectedComponentsWithStats(bright.astype('uint8'))
    ids=[k for k in range(1,len(stats)) if stats[k,-1]>=100]
    if len(ids)==2 and not min(centers[ids,0])<size/2.<max(centers[ids,0]):
        raise ValueError('Both pearls on the same side')
    return dict(patches=len(ids),pixels=sorted(int(stats[k,-1]) for k in ids))


def direction(folder):
    import anatomy,facing,studio
    actor,meta=verified(folder,'jellyfish')
    plate=folder/'Concepts'/f"{int(meta['index'])}.png"
    source=folder/'Art/Local'/(actor['id']+'.glb')
    with source.open('rb') as f:
        if hashlib.file_digest(f,'sha256').hexdigest()!=meta['mesh_sha256']:
            raise ValueError('Different jellyfish sculpt')
    raw=studio.load(source)
    anatomy.Rig(actor,raw)
    before=crown(raw)
    fixed=studio.load(source)
    model=anatomy.Rig(actor,fixed,concept=plate)
    after=crown(fixed)
    comparison=model.conversion['facing']
    # Control for double flipping a front-facing reconstruction, then a
    # deliberate eyeless design and a decoration resembling paired eyes.
    check=facing.choose(actor,fixed,plate)
    protected=['A jellyfish with a pair of eye-shaped spots on its tail',
               'An eyeless lavender jellyfish with a solid bell',
               'A stylized floating satellite with an opaque visor']
    if any(facing.choose(dict(actor,original=text),raw,plate) for text in protected):
        raise ValueError('Turned an ambiguous actor')
    if (before['patches']!=0 or after['patches']!=2 or not comparison['turn'] or
            check['turn'] or check['front']['weak']<.42):
        raise ValueError('Jellyfish orientation regression')
    return dict(source='One identical textured reconstruction, no replacement colors',
                before=before,after=after,views=comparison,forward_control=check,
                protected_designs=len(protected),wrong_turns=0)


def swing(row):
    import hammer_review
    strikes=row['strikes']
    return dict(passes=hammer_review.quality(row),
                handle_cm=round(min(v['handle'][0] for v in strikes),4),
                bell_cm=round(min(v['bell'][0] for v in strikes),4),
                worst_cuff_vertices=max(v['badGrip'] for v in strikes),
                peak_step_deg=round(max(v['maxJointStep'] for v in strikes),3),
                max_hand_error_cm=round(max(v['maxSlip'] for v in strikes),5))


def grip(folder,name='wizard'):
    import hammer_clear,hammer_review,hammer_seat,pose
    role=verified(folder,name)[0]['id']
    root=Path('runs')/role
    bind=Path('Binds/Local')/role
    key=Path('assets')/role/'creature.json'
    key.parent.mkdir(parents=True)
    cfg=read(folder/key)
    cfg['bind']=str(bind)
    key.write_text(json.dumps(cfg))
    shutil.copytree(folder/bind,bind)
    shutil.copyfile(folder/'tracking.json','tracking.json')
    shutil.copytree(folder/root/'ref',root/'ref')
    for group in ('films','cues'):
        (root/group).mkdir()
        for src in (folder/root/group).glob('swing*'):
            shutil.copyfile(src,root/group/src.name)
    actor=pose.Actor(bind)
    results={}
    for take in hammer_review.TAKES:
        part=root/'clips'/take
        shutil.copytree(folder/part,part)
        sources=hammer_review.evidence(role,take)
        baseline=hammer_clear.measure(role,take,180000)
        arms=hammer_review.cuff_sides(baseline)
        rolled=hammer_clear.measure(role,take,180000,cuffs=arms)
        if arms!=('L',) or hammer_review.cuff_sides(rolled)!=arms:
            raise ValueError('Expected captured left sleeve obstruction')
        final=hammer_review.measure_grip(role,take)
        if not hammer_review.quality(final) or hammer_review.evidence(role,take)!=sources:
            raise ValueError('Capture changed or failed clearance')
        data=(part/'swing.pnm').read_bytes()
        packet,seat=hammer_seat.finished(actor,data,{},compact=True)
        frames=final['samples']*len(final['strikes'])
        if packet!=data or any(seat[k]['surface']['contact']!=frames for k in 'RL'):
            raise ValueError('Quantized grip did not stay on the handle')
        results[take]=dict(initial=swing(baseline),roll=swing(rolled),compact=swing(final),
            support_roll_rad=final['support_roll_rad'],
            hands_checked=2*frames,quantized_handle_cm=round(seat['compact']['handle_cm'],4),
            quantized_bell_cm=round(seat['compact']['bell_cm'],4))
    return dict(source='Fixed pre-stretch capture, both strikes on all three original takes',
                new_films=0,frames_per_strike=61,takes=results)


def arm_motion(before,after,case='wizard'):
    """Compare the full movement review before and after a stock refit."""
    from production_quality import ARMED
    actor,_=verified(before,case)
    if verified(after,case)!=verified(before,case):
        raise ValueError('Compare the same synthetic binding')
    key=actor['id']
    receipt=read(before/'motion-complete.json')
    if (receipt['id']!=key or not receipt['evidence'] or
            receipt!=read(after/'motion-complete.json')):
        raise ValueError('Original films and tracking receipts must agree')
    def capture(folder):
        info=read(folder/'Export'/(key+'.quality.json'))
        p=folder/'runs'/key
        data=read(p/'cut_audit.json')
        grips=read(p/'cut_grips.json')
        if len(data)!=51 or set(grips)!=set(ARMED):
            raise ValueError('Unfinished action review')
        values={}
        for name in sorted(ARMED):
            row=data[name]
            pair=grips[name]
            release=pair['support']['release']
            if (row['frames']!=pair['frames'] or pair['primary']['release']
                    or (release and not name.startswith('reload'))):
                raise ValueError('Unverified hand samples')
            sides=['primary'] if release else ['primary','support']
            values[name]=dict(frames=row['frames'],step_deg=row['angular_step_degrees']['max'],
                              speed_deg_s=row['angular_speed_degrees']['max'],
                              accel_deg_per_60hz_step2=row['angular_accel_deg_per_60hz_step2']['max'],
                              face_gap_cm=row['face_gap_cm'],primary_cm=row['rear_grip_error_cm']['max'],
                              palm_surface_max_cm=pair['primary']['min_distance_cm']['max'],
                              loose_frames=sum(pair[s]['loose'] for s in sides))
        return info,values
    old,initial=capture(before)
    new,final=capture(after)
    if old['passed'] or not new['passed'] or new['blockers']:
        raise ValueError('Expected a held trial followed by a passing one')
    selected={}
    for name,a in initial.items():
        b=final[name]
        if b['frames']!=a['frames']:raise ValueError('Changed action duration')
        if a['step_deg']-b['step_deg']>1.:
            selected[name]=dict(before=a,after=b)
    if not selected or any(row['track'] not in selected for row in old['blockers']):
        raise ValueError('Unexplained change in verdict')
    if case=='fridge' and (initial['reload']['palm_surface_max_cm']<=1.5 or
            initial['reload']['step_deg']<=90. or final['reload']['step_deg']>25.
            or final['reload']['palm_surface_max_cm']>.5 or final['reload']['loose_frames']):
        raise ValueError('Expected recovered stance and continuous palm contact')
    return dict(source=f'Same {case}, camera and motion receipts',new_films=0,
                tracks=len(initial),blockers=[len(old['blockers']),0],improved=selected)


def forearm_measures(folder):
    """Independent check on the six free-arm joints in the exact cooked actor."""
    sys.path.insert(0,str(HERE.parent/'Art'))
    import beats
    actor,meta=verified(folder,'mantis')
    key=actor['id']
    path=folder/'Export'/(key+'.pns')
    state=read(folder/'state.json')
    with path.open('rb') as raw:
        if (state['stage']!='ready' or
                hashlib.file_digest(raw,'sha256').hexdigest()!=state['result']):
            raise ValueError('Mismatched actor package')
    mesh={}
    name,count,bones,tracks,*_=beats.bundle(path,mesh=mesh)
    if name!=key:raise ValueError('Unexpected actor')
    import forearms
    summary=forearms.measure(bones,tracks,mesh,face=True)
    return summary,tracks,bones,mesh


def mantis_motion(before,after):
    """Verify that raising the claws left the other 16 joint channels intact."""
    for file in ('request.json','binding.json','spec.json','fitted.json','motion-complete.json','tracking.json'):
        if not read(before/file) or read(before/file)!=read(after/file):
            raise ValueError('Changed motion source during forearm recut')
    if read(after/'recut.json')!=dict(result=read(before/'state.json')['result'],source=before.name):
        raise ValueError('Wrong recut baseline')
    old,a,bones,m=forearm_measures(before)
    new,b,end,n=forearm_measures(after)
    if (bones!=end or set(old)!=set(new) or
            any(not np.array_equal(m[k],n[k]) for k in ('points','triangles'))):
        raise ValueError('The comparison needs the same rest geometry and all original actions')
    # Export relaxes a small number of weights against the full set of
    # moving poses. Compare actual mass per joint, ignoring influence order.
    def influences(mesh):
        values=np.zeros((len(mesh['points']),len(bones)),dtype=np.int16)
        for j in range(4):
            values[np.arange(len(values)),mesh['joints'][:,j]]+=np.rint(mesh['weights'][:,j]*255).astype(np.int16)
        if not (values.sum(axis=1)==255).all():raise ValueError('Invalid packed weights')
        return values
    transfer=np.abs(influences(m)-influences(n)).sum(axis=1)//2
    if (transfer>0).mean()>.0025 or transfer.max()>13:
        raise ValueError('Unexpected redistribution of skin weights')
    independent=[i for i,(name,*_) in enumerate(bones) if not name.startswith('claw')]
    if len(independent)!=16:raise ValueError('Expected two three-joint branches')
    changed={}
    frames=0
    for label,initial in sorted(old.items()):
        final=new[label]
        frames+=initial['frames']
        if a[label][:3]!=b[label][:3] or initial['frames']!=final['frames']:
            raise ValueError('Duration, loop, mount or sample count changed')
        max_shift=0.
        for left,right in zip(a[label][3],b[label][3],strict=True):
            if (left[:12]!=right[:12] or left[-12:]!=right[-12:] or
                    any(left[12+8*i:20+8*i]!=right[12+8*i:20+8*i] for i in independent)):
                raise ValueError('Unexpected change to body or weapon orientation in '+label)
            mount=lambda data:np.frombuffer(data[-24:-12],'<f4')
            move=float(np.linalg.norm(mount(right)-mount(left)))
            if not np.isfinite(move) or move>(12. if label=='swap' else .01):
                raise ValueError('Unexpected mount translation in '+label)
            max_shift=max(max_shift,move)
        if any(v['under_floor'] or v['crossed'] for v in final['arms'].values()):
            raise ValueError('Remaining claw floor or side violation in '+label)
        if a[label]!=b[label]:
            changed[label]=dict(before=initial,after=final,max_mount_shift_cm=round(max_shift,5))
    if set(changed)!={'carry_smg','heal','run','sprint','swap'}:
        raise ValueError('Expected the five affected clips')
    if (old['swap']['arms']['R']['nearest_face_cm']>.5 or
            new['swap']['arms']['R']['nearest_face_cm']<5.):
        raise ValueError('Weapon exchange still grazes the face')
    def total(items,label):
        return sum(side[label] for row in items.values() for side in row['arms'].values())
    return dict(source='Same 22-joint cooked mantis, four feet and two raised arms',new_films=0,
                tracks=len(old),frames=frames,other_joints_unchanged=len(independent),
                vertices=len(transfer),vertices_reweighted=int((transfer>0).sum()),
                max_weight_change_255=int(transfer.max()),
                floor_tol_cm=.06,below_floor=[total(x,'under_floor') for x in (old,new)],
                crossed=[total(x,'crossed') for x in (old,new)],affected=changed)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--jellyfish',required=True,type=Path)
    ap.add_argument('--wizard',required=True,type=Path)
    ap.add_argument('--fridge',type=Path)
    ap.add_argument('--wizard-pair',nargs=2,metavar=('BEFORE','AFTER'),type=Path)
    ap.add_argument('--fridge-pair',nargs=2,metavar=('BEFORE','AFTER'),type=Path)
    ap.add_argument('--mantis-pair',nargs=2,metavar=('BEFORE','AFTER'),type=Path)
    ap.add_argument('--output',required=True,type=Path)
    args=ap.parse_args()
    os.umask(0o077)
    study.offline()
    jelly,wizard=args.jellyfish.resolve(),args.wizard.resolve()
    with tempfile.TemporaryDirectory() as stage,chdir(stage):
        summary=dict(jellyfish=direction(jelly),wizard=grip(wizard))
    if args.fridge:
        fridge=args.fridge.resolve()
        with tempfile.TemporaryDirectory() as stage,chdir(stage):
            summary['fridge']=grip(fridge,'fridge')
    if args.wizard_pair:summary['stock']=arm_motion(*args.wizard_pair)
    if args.fridge_pair:summary['reload']=arm_motion(*args.fridge_pair,case='fridge')
    if args.mantis_pair:summary['forearms']=mantis_motion(*args.mantis_pair)
    args.output.write_text(json.dumps(summary,indent=2,allow_nan=False)+'\n')
    print('Checked original observations on',', '.join(summary))


if __name__=='__main__':main()
