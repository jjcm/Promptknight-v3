"""Match final game-ready edits from the same films, with only the reader changed.

Do not phase-align loops, drop hard frames or treat the longer solve as truth.
The comparison uses the same normalized clip time as the Unreal evaluator.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
QA=ROOT/'Saved/QA'
REPORT=ROOT/'Proof/Validation/Timing/Readers'


def read(p):
    return json.loads(p.read_text())


def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def stats(v):
    a=np.array(v,dtype=float).ravel()
    assert len(a) and np.isfinite(a).all()
    return dict(zip(('median','p95','p99','peak'),np.round(np.percentile(a,[50,95,99,100]),4).tolist()))


def snapshot(data,sockets,indices):
    points=data['positions']
    root=points[:,0:1]
    c=points[:,indices]+(data['rotations'][:,indices]@sockets[...,None])[...,0]
    snap=dict(joints_cm=points[:,1:]-root,grips_cm=c-root,root_cm=root)
    if 'prop' in data:snap.update(gun_cm=data['prop'][:,None]-root,forward=data['q'][:,None,:,0])
    return snap


def compare(name,take,cache):
    for v in (name,take,cache):assert re.fullmatch('[a-z0-9_]+',v)
    folder=QA/name
    trial=folder/take
    ref=folder/'teacher'
    label=read(trial/'finished.json')
    design=read(folder/'training.json')
    source=read(folder/'review/comparison.json')
    key=label['key']
    assert re.fullmatch('p[0-9a-f]{32}',key)
    assert key==source['actor']==design['actor'] and label['label']==name and design['trial']['goal']
    assert source['takes']==37 and source['clips']==51 and source['hammer']['strikes']==2
    assert design['initial']==source['initial'] and design['study']==label['source']
    assert label['before']['reader']==source['before']!=source['after']==label['after']['reader']
    assert sha(QA/cache/'Skins'/(key+'.pns'))==label['before']['bundle']
    assert sha(trial/'Export'/(key+'.pns'))==label['after']['bundle']
    assert set(label['before']['films'].values())=={r['film']for r in source['rows']}
    return dict(design=design,source=source,comparison=label,**compare_tracks(ref,trial,label))


def compare_tracks(ref,trial,label):
    """Compare matched edits at their recorded phases, including all hard frames."""
    key=label['key']
    rigs=[read(root/'Binds/Local'/key/'rig.json') for root in (ref,trial)]
    assert rigs[0]==rigs[1]
    a=rigs[0]
    ii=[a['names'].index('claw'+side)for side in 'RL']
    sockets=np.array(a['aux']['claws']['sockets'])[:,:3]
    assert sockets.shape==(2,3) and len(set(ii))==2
    groups={}
    rows=[]
    labels=label['before']['films']
    assert len(labels)==51 and labels==label['after']['films']
    # The 37th take supplies the separate hammer track.
    assert len(set(labels.values()))==36
    for action,film in sorted(labels.items()):
        pair=[]
        for branch,root in [('before',ref),('after',trial)]:
            p=root/'runs'/key/'cut'/action
            assert sha(p.with_suffix('.npz'))==label[branch]['tracks'][action]
            meta=read(p.with_suffix('.json'))
            assert meta['name']==action and meta['film']==film and meta['reader']==label[branch]['reader']
            with np.load(p.with_suffix('.npz'),allow_pickle=False)as f:
                assert meta['frames']==len(f['positions'])
                pair.append((meta,snapshot(f,sockets,ii)))
        (m,left),(n,right)=pair
        for field in ('source','loop','weapon','frames'):assert m[field]==n[field],(action,field,m[field],n[field])
        assert m['length']>0 and n['length']>0 and (m['loop'] or m['length']==n['length'])
        item=dict(action=action,trial_length=n['length'],source=m['source'],frames=m['frames'],length=m['length'],clip=film,loop=m['loop'])
        assert set(left)==set(right) and (m['weapon']<0 or 'gun_cm' in left)
        for channel,positions in left.items():
            if channel in ('gun_cm','forward') and m['weapon']<0:continue
            if channel=='forward':
                delta=np.linalg.norm(positions-right[channel],axis=-1)
                delta=np.degrees(2*np.arcsin(np.clip(.5*delta,0,1)))
                channel='aim_deg'
            else:delta=np.linalg.norm(positions-right[channel],axis=-1)
            groups.setdefault(channel,[]).append(delta.ravel())
            item[channel]=stats(delta)
            if channel=='grips_cm':
                frame,side=np.unravel_index(delta.argmax(),delta.shape)
                item.update(peak_frame=int(frame),peak_claw='RL'[side])
        rows.append(item)
    return dict(clips=rows,
                summary={k:stats(np.concatenate(v)) for k,v in groups.items()},
                measurements=dict(grips='Distances between corresponding claw sockets at the same normalized playback phase, in centimetres relative to the body root.',
                                  joints='All moving joint positions, excluding root translation. No phase matching.',
                                  aim='Angle between forward gun axes in degrees. Includes only clips with an equipped weapon.'))


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('name')
    ap.add_argument('take')
    ap.add_argument('cache')
    ap.add_argument('--publish',action='store_true')
    args=ap.parse_args()
    report=compare(args.name,args.take,args.cache)
    for channel,s in report['summary'].items():print(channel,s)
    for row in sorted(report['clips'],key=lambda a:-a['grips_cm']['p95'])[:6]:
        print(row['action'],row['grips_cm'],row['peak_claw'],row['peak_frame'])
    if args.publish:
        REPORT.mkdir(exist_ok=True,parents=True)
        (REPORT/(args.name+'.json')).write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
