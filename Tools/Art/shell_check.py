"""Refit the same Sabin shots across multiple trained readers, preserving originals."""
from pathlib import Path
import argparse,os,json,re,shutil,sys
import numpy as np


def measure(data,a):
    p,r=data['positions'],data['rotations']
    idx=a.index
    ti=[idx['claw'+s]for s in 'RL']
    bends=[idx['clawElbow'+s]for s in 'RL']
    grip=np.array(a.aux['claws']['sockets'])[:,:3]
    at=p[:,ti]-p[:,0:1]+(r[:,ti]@grip[...,None])[...,0]
    el=(p[:,bends]-p[:,0:1])@r[:,0]
    d=r[1:]@np.swapaxes(r[:-1],-1,-2)
    turn=np.degrees(np.arccos(np.clip((np.trace(d,axis1=2,axis2=3)-1.)*.5,-1.,1.)))
    moment,bone=np.unravel_index(turn.argmax(),turn.shape)
    return at,dict(closest_elbow_cm=float(el[...,0].min()),peak_deg=float(turn.max()),
                   bone=a.names[bone],frame=int(moment+1),travel=float(np.linalg.norm(np.diff(at,axis=0),axis=-1).max()))


def audit(label,study,names,actions):
    from fit import run as solve
    from cut import run as edit
    from pose import Actor
    from footage import digest
    base=Path.cwd()
    for s in [label,study,*names,*actions]:
        if not re.fullmatch('[a-z0-9_]{1,36}',s):raise ValueError('Unexpected argument')
    root=base/'studies/turns'/label
    ref=base/'studies/reshoots'/study
    key=json.loads((ref/'tracking.json').read_text())['actor']
    if not re.fullmatch('p[0-9a-f]{32}',key):raise ValueError('Invalid actor')
    a=Actor(ref/'Binds/Local'/key)
    target=root/'results'
    target.mkdir(mode=0o700,exist_ok=False)
    original={}
    result={}
    for name in ['teacher',*names]:
        bank=base/'studies/readers'/name
        src=ref if name=='teacher' else bank/('review2' if (bank/'review2/comparison.json').is_file() else 'review')
        if not src.is_dir() or src.is_symlink() or json.loads((src/'tracking.json').read_text())['actor']!=key:
            raise ValueError('Unmatched study')
        if digest(src/'Binds/Local'/key/'rig.json')!=digest(ref/'Binds/Local'/key/'rig.json'):
            raise ValueError('Unmatched rig')
        dst=target/name
        dst.mkdir(mode=0o700)
        for k in ('assets','Binds'):(dst/k).symlink_to(src/k)
        short=Path('runs')/key
        (dst/short/'clips').mkdir(parents=True)
        for k in ('ref','cues','films'):(dst/short/k).symlink_to(src/short/k)
        os.chdir(dst)
        result[name]={}
        for action in actions:
            pre=src/short/'clips'/action
            post=dst/short/'clips'/action
            post.mkdir()
            det=pre/'det.npz'
            shutil.copy2(det,post/det.name)
            source=digest(ref/short/'films'/(action+'.mp4'))
            if source!=str(np.load(det)['film']):raise ValueError('Mismatched film')
            old=json.loads((pre/'fit.json').read_text())
            after=solve((key,action,False,470,1.,name=='teacher'))
            if old['film']!=after['film'] or old['reader']!=after['reader']:
                raise ValueError('Mismatched source')
            edit(key,[action],force=True)
            data={}
            result[name][action]=dict(film=source,reader=after['reader'],measured=data)
            for stage,location in [('previous',src),('revised',dst)]:
                for phase,tag in [('cut',Path('cut')/(action+'.npz')),('solved',Path('clips')/action/'fit.npz')]:
                    with np.load(location/short/tag)as sample:
                        at,row=measure(sample,a)
                    ident=(stage,phase,action)
                    if name=='teacher':original[ident]=at
                    refpos=original[ident]
                    if refpos.shape!=at.shape:raise ValueError('Mismatched sampling')
                    gaps=np.linalg.norm(at-refpos,axis=-1)
                    row.update(p95=float(np.percentile(gaps,95)),peak=float(gaps.max()))
                    data[stage+'_'+phase]=row
            print(name,action,*[f"{k} {d['closest_elbow_cm']:.1f}/{d['peak_deg']:.1f}/{d['peak']:.1f}"for k,d in data.items()])
        (target/'measured.json').write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('label')
    parser.add_argument('study')
    parser.add_argument('names',nargs='*')
    parser.add_argument('--actions',nargs='+',default=['turn','glide'])
    audit(**vars(parser.parse_args()))
