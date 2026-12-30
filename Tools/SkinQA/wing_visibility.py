"""Compare the visible part of the same folded wings in two trusted game exports.

Use a depth test on the actual packet triangles. Do not reuse the torso
clearance approximation from the shoulder fitter. No player identifiers,
texture data or source prompt enter the resulting report.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

import numpy as np

ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'Tools/Art'),str(ROOT/'Tools/Forge')]
from night_bundle import bundle
from beats import unpack
from cricket_clearance import skin_matrix
import studio

FREE='idle walk left right reverse turn start stop crouch_walk run sprint'.split()
VIEWS=(55,90,125)
EXTRA=(30,68,107,143)


def manifest(src):
    mesh={}
    _,n,bones,takes,_,_,_=bundle(src,mesh=mesh)
    if len(takes)!=51 or n<2000:raise ValueError('Expected a complete game rig')
    return dict(mesh=mesh,bones=bones,takes=takes,sha256=hashlib.sha256(src.read_bytes()).hexdigest())


def compare(first,second,alternate=False):
    views=EXTRA if alternate else VIEWS
    elevation=21 if alternate else 11
    times=(np.arange(10)+.19)/10 if alternate else np.linspace(.04,.96,9)
    old=manifest(first)
    new=manifest(second)
    if old['bones']!=new['bones']:raise ValueError('Joint frames differ')
    a=old['mesh']
    b=new['mesh']
    for key in ['joints','weights','points','triangles']:
        if a[key].shape!=b[key].shape:raise ValueError('Need matched surfaces')
    if not np.array_equal(a['triangles'],b['triangles']):raise ValueError('Topology changed')
    names=[j[0] for j in old['bones']]
    keep=set()
    for side in 'LR':
        keep.update(names.index(part+side) for part in ('elbow','wrist','palm'))
    for j in range(len(names)):
        if names[j].startswith('roll'):keep.add(j)
    def tip(m):return (np.isin(m['joints'],list(keep))*m['weights']).sum(1)>.65
    # Tension smoothing can move weights. Use the same triangles in both
    # renders, and report every changed weight on the measured portion.
    mask=tip(a)&tip(b)&np.all(a['points']==b['points'],axis=1)
    selected=a['triangles'][mask[a['triangles']].all(1)]
    idx=np.unique(selected)
    if len(idx)<300:raise ValueError('Missing wing tips')
    changed=(a['weights'][idx]!=b['weights'][idx])|(a['joints'][idx]!=b['joints'][idx])
    revised=int(np.count_nonzero(np.any(changed,axis=1)))
    for name,track in old['takes'].items():
        after=new['takes'][name]
        if track[:3]!=after[:3] or len(track[3])!=len(after[3]):raise ValueError('Clip timing changed')
        if name not in FREE and track[3]!=after[3]:raise ValueError('An unrelated clip changed')
    print('Checking',len(selected),'distal triangles',flush=True)
    def run(info):
        m=info['mesh']
        bones=info['bones']
        rest=np.array([p for _,_,p in bones])
        op=skin_matrix(m,bones)
        counts={}
        for key in FREE:
            track=info['takes'][key]
            p,r,_=unpack(bones,track)
            shift=p-np.einsum('abij,bj->abi',r,rest)
            mats=np.concatenate((r,shift[:,:,:,None]),axis=-1)
            ids=times*(len(p)-1)
            scores=[]
            views_at=[]
            for i in np.round(ids).astype(int):
                v=op@mats[i].reshape(-1,3,4).transpose(0,2,1).reshape(-1,3)
                for side,sign in [('L',-1),('R',1)]:
                    center=p[i,names.index('elbow'+side)]
                    wrist=names.index('wrist'+side)
                    # Test only the near wing on each side. The far wing
                    # may legitimately be behind the rest of the character.
                    tri=selected[np.sign(a['points'][selected,1].mean(1))==sign]
                    for yaw in views:
                        camera=r[i,names.index('chest')]@studio.camera(sign*yaw,elevation)
                        w=196
                        px=104./w
                        def depth(faces):
                            mesh=dict(v=v,f=faces,n=m['points'],uv=np.zeros((len(v),2)),
                                      tex=np.zeros((2,2,3),dtype=np.uint8))
                            return studio.project(mesh,w,w,camera,px,w*.5,center,flat=True)[1]
                        wing=depth(tri)
                        full=depth(m['triangles'])
                        mask_visible=np.isfinite(wing)
                        visible=int(np.count_nonzero(wing[mask_visible]+.01>=full[mask_visible]))
                        total=int(np.count_nonzero(mask_visible))
                        if total<100 or not np.isfinite(p[i,wrist]).all():raise ValueError('Incomplete rendering')
                        scores.append((visible,total))
                        views_at.append((int(i),side,sign*yaw))
            data=np.array(scores)
            if not len(scores):raise ValueError('No measurements')
            frame,side,angle=views_at[int(np.argmin(data[:,0]/data[:,1]))]
            counts[key]=dict(samples=len(scores),leastVisible=dict(frame=frame,side=side,yaw=angle),
                        minVisiblePct=round(float(min(data[:,0]/data[:,1]))*100,2),
                        visiblePct=round(float(data[:,0].sum()/data[:,1].sum())*100,2),
                        mostlyHidden=int(sum(data[:,0]<.25*data[:,1])))
            print(key,counts[key]['visiblePct'],counts[key]['mostlyHidden'],flush=True)
        return dict(sha256=info['sha256'],views=sum(r['samples'] for r in counts.values()),
                 mostlyHidden=sum(r['mostlyHidden'] for r in counts.values()),byAction=counts)
    return dict(yawDegrees=list(views),elevationDegrees=elevation,phases=times.round(4).tolist(),
        sameTriangles=len(selected),matchingTipVertices=len(idx),changedInfluences=revised,
        unchangedOtherClips=51-len(FREE),
        method='From both sides in the moving chest frame, compare pixels of the near wing alone with the same triangles after occlusion by the full packed character. Mark a view mostly hidden below 25 percent. Assesses body occlusion, not artistic merit.',
        before=run(old),after=run(new))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before',type=Path)
    parser.add_argument('after',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--alternate',action='store_true',help='Use different times, yaw and elevation')
    args=parser.parse_args()
    result=compare(args.before,args.after,args.alternate)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
