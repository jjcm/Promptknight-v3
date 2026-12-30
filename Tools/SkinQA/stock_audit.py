"""Offline second opinion on face clearance in a finished .pns.

Read only trusted local packs. Compare every triangle touching a dominant
head vertex to the convex components of all three weapon models. Include
recorded cell/slide motion. Report frame counts without serializing any vertices.
No release decision uses this test. The pack by itself excludes runtime
aim and contact offsets. Use matched Unreal traces for those corrections.
Neither path covers poses between samples, expressions or rarity add-ons.
"""
import argparse
import csv
from functools import lru_cache
import json
from pathlib import Path
import sys
from types import SimpleNamespace

import numpy as np
from scipy.spatial import ConvexHull
from scipy.spatial.transform import Rotation

TOOLS=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(TOOLS/'Art'),str(TOOLS/'Forge')]
import arsenal,beats,inspect_motion,mechanism,night_bundle

GROUP=32
EPS=.0005  # cm, keep the boundary undecided


def certify(triangles,planes,scale,margin,depth=2):
    """A separating plane must clear all three corners of a triangle.

    Rejecting by vertex distance alone misses a triangle cutting through a
    tube. Where no single plane works, cover the original by four children.
    A negative test is inconclusive unless we see a point inside a hull.
    """
    if len(triangles)>128:
        states=[certify(triangles[i:i+128],planes,scale,margin,depth)
                for i in range(0,len(triangles),128)]
        return max(states)
    if not len(triangles):return 0
    d=(triangles@planes[:,:3].T+planes[:,3])*scale
    if not np.isfinite(d).all():raise ValueError('Nonfinite distance')
    gap=d.min(1).max(1)
    select=gap<margin+EPS
    if not select.any():return 0
    if np.any(d.max(2)<-EPS):return 2
    if depth==0:return 1
    v=triangles[select]
    mid=(v+np.roll(v,1,1))*.5
    edges=np.stack((v,mid,np.roll(mid,-1,1)),axis=2).reshape(-1,3,3)
    return certify(np.concatenate((edges,mid)),planes,scale,margin,depth-1)


def turns(gun,controls):
    """Mirror UPerformer::Present, with XYZ columns in prop space.

    Groups 0 through 3 are fixed, magazine, slide, and the alternate
    magazine on model 1. The latter tilts further on the same rail.
    """
    lift,press=controls.T
    u=np.clip((lift-.24)/.64,0.,1.)
    turn=u*u*(3.-2.*u)
    tilt=(-5.,-10.,-7.5,13.,-4.)[gun]
    yaw=-8. if gun==3 else 3.
    roll=-9. if gun==4 else 3.5 if gun==3 else 0.
    spin=np.tile(np.eye(3),(len(lift),4,1,1))
    for part,factor in ((1,.93),(3,1.18)):
        # Unreal's positive pitch lifts forward X, positive roll lowers Y.
        spin[:,part]=Rotation.from_euler('ZY',np.column_stack((turn*yaw,-turn*tilt*factor)),degrees=True).as_matrix()
    spin[:,2]=Rotation.from_euler('x',-press[:,None]*roll,degrees=True).as_matrix()
    return spin


def slides(gun,controls):
    motion=np.zeros((len(controls),4,3))
    motion[:,1:3]=controls[:,:,None]*mechanism.TRAVEL[gun]
    motion[:,3]=motion[:,1]
    return motion


@lru_cache(maxsize=10)
def solids(gun,swept=False):
    if not 0<=gun<5:raise ValueError('Unknown weapon')
    unique={}
    for model in range(3):
        count=0
        for part in range(3):
            for h in arsenal.make(gun,True,part=part,model=model):
                count+=1
                group=3 if part==1 and model==1 else part
                pad=0.
                if swept and part:
                    # Older traces have no bolt phase. Cover the whole
                    # path so a clear result covers every possible phase.
                    end=turns(gun,np.ones((1,2)))[0,group]
                    pad=np.linalg.norm(h,axis=1).max()*np.linalg.norm(end-np.eye(3),ord=2)
                    h=np.vstack([h,h+mechanism.TRAVEL[gun,part-1]])
                key=group,h.tobytes()
                if key not in unique:
                    planes=np.unique(ConvexHull(h).equations,axis=0)
                    unique[key]=(h.min(0),h.max(0),group,planes,pad,[])
                variants=unique[key][-1]
                if model not in variants:variants.append(model)
        if count!=len(arsenal.make(gun,True,model=model)) or count==0:
            raise ValueError('Unmapped moving weapon part')
    lo,hi,part,planes,pads,variants=zip(*unique.values())
    return np.array(lo),np.array(hi),np.array(part),planes,variants,np.array(pads)


def check_geometry(root):
    """Match every emitted surface to its corresponding convex components.

    The cooker stores a combined weapon as well as three articulated
    sections. Verify the moving section points, triangle order and rails.
    """
    import struct
    for model,tag in enumerate(('', 'B', 'C')):
        with (root/f'Arsenal{tag}.pnw').open('rb') as f:
            if f.read(4)!=b'PNW3':raise ValueError('Expected an articulated kit')
            for i in range(21):
                size,count,*rail=struct.unpack('<II3f',f.read(20))
                points=np.fromfile(f,dtype='<f4',count=size*12).reshape(size,12)[:,:3]
                ids=np.fromfile(f,dtype='<u4',count=count).reshape(-1,3)
                hull_size,=struct.unpack('<I',f.read(4))
                if len(f.read(hull_size*12))!=hull_size*12:raise ValueError('Truncated hull')
                if i<6:continue
                part,gun=divmod(i-6,5)
                expected=arsenal.moving_part(gun,part,model)
                offset=mechanism.TRAVEL[gun,part-1] if part else np.zeros(3)
                if (not np.array_equal(points,expected['v'].astype('<f4')) or
                        not np.array_equal(ids,expected['f']) or
                        not np.array_equal(rail,offset.astype('<f4'))):
                    raise ValueError(f'Model {model}, gun {gun}, part {part} differs from the shipped mesh')
            if f.read(1):raise ValueError('Unexpected geometry')


def partition(mesh,head):
    j=mesh['joints']
    w=mesh['weights']
    if not (np.isfinite(mesh['v']).all() and np.isfinite(w).all() and np.all(w>=0)
            and np.max(abs(w.sum(1)-1.))<.0001):
        raise ValueError('Invalid mesh')
    dominant=((j==head)&(w==w.max(1,keepdims=True))).any(1)
    f=mesh['f']
    f=f[dominant[f].any(1)]
    count=len(f)
    if not count:raise ValueError('No head triangles to verify')
    # Nearby triangles usually stay together. The order only affects cost.
    # Every group is bounded again after posing each individual frame.
    cells=np.floor(mesh['v'][f].mean(1)/6.).astype(np.int32)
    order=np.lexsort(cells.T)
    order=np.pad(order,(0,-count%GROUP),mode='edge')
    ids,tris=np.unique(f[order],return_inverse=True)
    return count,ids,tris.reshape(-1,GROUP,3)


def frame(xyz,tris,parts,move,scale,margin,spin=None):
    lo,hi,part,planes,variants,pads=parts
    if not (np.isfinite(xyz).all() and np.isfinite(move).all() and .01<=scale<=10.
            and np.isfinite(margin) and margin>=0.):
        raise ValueError('Invalid pose or margin')
    if spin is not None:
        if not np.isfinite(spin).all():raise ValueError('Invalid orientation')
        rot=spin[part]
        m=(rot@((lo+hi)*.5)[:,:,None])[:,:,0]
        e=(abs(rot)@((hi-lo)*.5)[:,:,None])[:,:,0]
        lo,hi=m-e,m+e
    radius=(margin+EPS)/scale+pads[:,None]
    shift=move[part]
    low=lo+shift-radius
    high=hi+shift+radius
    nearby=np.flatnonzero(((low<=xyz.max(0))&(high>=xyz.min(0))).all(1))
    state=np.zeros(3,dtype=np.uint8)
    if not len(nearby):return state
    tri=xyz[tris]
    mn=tri.min(2)
    mx=tri.max(2)
    a,b=mn.min(1),mx.max(1)
    for k in nearby:
        models=variants[k]
        if all(state[j]==2 for j in models):continue
        groups=np.flatnonzero(((low[k]<=b)&(high[k]>=a)).all(1))
        if not len(groups):continue
        i,j=np.nonzero(((low[k]<=mx[groups])&(high[k]>=mn[groups])).all(2))
        if not len(i):continue
        local=tri[groups[i],j]-shift[k]
        if spin is not None:local=local@spin[part[k]]
        result=certify(local,planes[k],scale,margin+pads[k]*scale)
        state[models]=np.maximum(result,state[models])
    return state


def edge_hits(left,right):
    """Witnesses only. Discard parallel, edge-on and touching cases."""
    normal=np.cross(right[:,1]-right[:,0],right[:,2]-right[:,0])
    norm=np.maximum(np.linalg.norm(normal,axis=-1),1.e-12)
    distance=((left-right[:,:1])*normal[:,None]).sum(2)/norm[:,None]
    other=np.roll(distance,-1,axis=1)
    pair,edge=np.nonzero((distance<-EPS)&(other>EPS)|(distance>EPS)&(other<-EPS))
    if not len(pair):return np.empty((0,3))
    t=distance[pair,edge]/(distance[pair,edge]-other[pair,edge])
    a=left[pair,edge]
    p=a+t[:,None]*(left[pair,(edge+1)%3]-a)
    target=right[pair]
    side=np.roll(target,-1,axis=1)-target
    test=np.cross(side,p[:,None]-target)
    widths=np.linalg.norm(side,axis=-1)
    areas=(test*normal[pair,None]).sum(2)
    inside=(areas>EPS*widths*norm[pair,None]).all(1)
    return p[inside]


def crossings(left,right):
    """Actual surface cuts in centimetres, independent of the hull margin.

    Empty output cannot certify clearance. A strict crossing of the face
    interior is a positive control for a penetration in a replay.
    """
    if not (np.isfinite(left).all() and np.isfinite(right).all()):
        raise ValueError('Bad triangle coordinates')
    if not len(left) or not len(right):return np.empty((0,3))
    lo,hi=right.min(1),right.max(1)
    use=(left.max(1)>=lo.min(0)).all(1)&(left.min(1)<=hi.max(0)).all(1)
    left=left[use]
    if not len(left):return np.empty((0,3))
    lo2,hi2=left.min(1),left.max(1)
    use=(hi>=lo2.min(0)).all(1)&(lo<=hi2.max(0)).all(1)
    right,lo,hi=right[use],lo[use],hi[use]
    results=[]
    for start in range(0,len(left),64):
        take=slice(start,start+64)
        mask=(hi2[take,None]>=lo).all(2)&(lo2[take,None]<=hi).all(2)
        i,j=np.nonzero(mask)
        if not len(i):continue
        a,b=left[i+start],right[j]
        results.extend((edge_hits(a,b),edge_hits(b,a)))
    return np.vstack(results) if results else np.empty((0,3))


@lru_cache(maxsize=15)
def facets(gun,model):
    result=[]
    for index in range(3):
        part=arsenal.moving_part(gun,index,model)
        result.append((3 if index==1 and model==1 else index,part['v'][part['f']]))
    return tuple(result)


def witness(gun,model,head,scale,spin,move):
    for group,piece in facets(gun,model):
        actual=(piece@spin[group].T+move[group])*scale
        if len(crossings(head*scale,actual)):
            return True
    return False


def props(records):
    if not records or any(len(row)<24 for row in records):
        raise ValueError('Missing prop poses')
    packet=np.frombuffer(b''.join(row[-24:] for row in records),
                         dtype=[('p','<f4',3),('r','<i2',4),('s','<f4')])
    origin,scale=packet['p'].astype(float),packet['s'].astype(float)
    r=packet['r'].astype(float)/32767.
    if not (np.isfinite(origin).all() and np.max(np.abs(np.linalg.norm(r,axis=1)-1))<.002):
        raise ValueError('Invalid prop transform')
    return origin,Rotation.from_quat(r).as_matrix(),scale


def measure(actor,bones,track,travel,region,margin):
    _,gun,_,records=track
    n=len(records)
    p,r,_=beats.unpack(bones,track)
    parts=solids(gun)
    origins,rots,scales=props(records)
    if travel is None:travel=np.zeros((n,2))
    else:
        if travel.shape!=(n,2) or not ((travel>=0)&(travel<=1)).all():
            raise ValueError('Missing motion samples')
    return observe(actor,p,r,parts,origins,rots,scales,slides(gun,travel),region,margin,turns(gun,travel))


def observe(actor,p,r,parts,origins,rots,scales,motion,region,margin,spin,verify=None):
    count,ids,tris=region
    n=len(scales)
    values=[]
    cuts=[[],[],[]]
    for base in range(0,n,8):
        step=slice(base,min(base+8,n))
        world=inspect_motion.vertices(actor,p[step],r[step],ids)
        for i,v in enumerate(world,base):
            if not .01<=scales[i]<=10:raise ValueError('Invalid prop scale')
            xyz=((v-origins[i])@rots[i])/scales[i]
            values.append(frame(xyz,tris,parts,motion[i],scales[i],margin,None if spin is None else spin[i]))
            if verify is not None:
                for model in np.flatnonzero(values[-1]):
                    if witness(verify,int(model),xyz[tris.reshape(-1,3)[:count]],scales[i],spin[i],motion[i]):
                        cuts[model].append(i)
    states=np.array(values)
    result=[]
    for model,s in enumerate(states.T):
        peak=int(np.argmax(s))
        result.append(dict(model=model,clear=int(sum(s==0)),unresolved=int(sum(s==1)),
                           inside_hull=int(sum(s==2)),inspect_frame=peak if s[peak] else None))
        if verify is not None:
            result[-1].update(crossings=len(cuts[model]),first_cut=next(iter(cuts[model]),None))
    return dict(frames=n,triangles=count,parts=len(parts[0]),margin_cm=margin,variants=result)


def check(path,tracks,margin=.5):
    mesh={}
    _,_,bones,data,_,_,drive=night_bundle.bundle(path,mesh=mesh)
    names,_,rest=zip(*bones)
    m=dict(v=mesh['points'],f=mesh['triangles'],joints=mesh['joints'],weights=mesh['weights'].astype('f'))
    if names.count('head')!=1 or m['joints'].max()>=len(bones):raise ValueError('Unexpected bones')
    a=SimpleNamespace(p=np.asarray(rest),surface=lambda:m)
    region=partition(m,names.index('head'))
    return {k:measure(a,bones,data[k],drive.get(k),region,margin) for k in tracks}


def rehearsal(tag,key,margin=.5,channels=None):
    """Use -NightDriveTrace in a single-gun combat scenario.

    The matrices include runtime contact corrections. A possible overlap
    with the volume swept by a mechanism needs a frame with its real phase.
    """
    from skin_motion import Skin,SAVED
    if not __debug__:raise ValueError('Trace pin verification requires assertions')
    skin=Skin(tag,key)
    with (SAVED/tag/(key+'.csv')).open() as csvfile:
        rows=list(csv.DictReader(csvfile))
    n=skin.frames
    if (not rows or n!=len(rows) or len(set(skin.test))!=1 or
            any(i!=int(v['frame']) for i,v in enumerate(rows))):
        raise ValueError('Expected a single matching prop trace')
    gun=int(skin.test[0])
    m=dict(v=skin.p,f=skin.tri,joints=skin.links,weights=skin.weights.astype('f'))
    region=partition(m,[b.lower() for b in skin.bones].index('head'))
    a=SimpleNamespace(p=skin.rest,surface=lambda:m)
    q=np.asarray([[float(v[k]) for k in ('x','y','z','w')] for v in rows])
    if not np.allclose(np.linalg.norm(q,axis=1),1.,atol=.001):
        raise ValueError('Invalid trace prop')
    rot=Rotation.from_quat(q).as_matrix()
    s=np.array([float(v['scale']) for v in rows])
    inline='cell' in rows[0] or 'slide' in rows[0]
    swept=channels is None and not inline
    if inline:
        if channels:raise ValueError('Trace already contains articulation samples')
        if not all(int(v['visible'])==gun for v in rows):raise ValueError('Expected a single visible prop')
        controls=np.array([[float(v['cell']),float(v['slide'])] for v in rows])
        if not ((controls>=0)&(controls<=1)).all():raise ValueError('Invalid articulation')
        motion=slides(gun,controls)
        spin=turns(gun,controls)
    elif swept:
        # Simple linear sweeps do not enclose the tilt. Pad them by a
        # bound on the rotational displacement of each point.
        motion=np.zeros((n,4,3))
        spin=None
    else:
        with Path(channels).open() as csvfile:
            parts=list(csv.DictReader(csvfile))
        if (len(parts)!=n or len({v['profile'] for v in parts})!=1 or
            not np.allclose(skin.phase,np.arange(n)/skin.rate,atol=.0001) or
            any(v['skin']!=key or int(v['gun'])!=gun or int(v['visible'])!=gun or
                int(v['frame'])!=i or int(v['hz'])!=skin.rate[i] or
                abs(float(v['scale'])-s[i])>.00001 for i,v in enumerate(parts))):
            raise ValueError('Mismatched articulation trace')
        controls=np.array([[float(v['cell']),float(v['slide'])] for v in parts])
        if not ((controls>=0)&(controls<=1)).all():raise ValueError('Invalid articulation')
        motion=slides(gun,controls)
        spin=turns(gun,controls)
    row=observe(a,skin.at,skin.spin,solids(gun,swept),skin.lip,rot,s,motion,region,margin,spin,None if swept else gun)
    row.update(swept=swept,hz=int(skin.rate[0]),pin_error_cm=round(skin.delta,6))
    return row


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('pack',type=Path,help='A .pns file, or the tag when using --trace')
    ap.add_argument('--trace',action='store_true',help='Read a -NightDriveTrace tag followed by cast keys')
    ap.add_argument('--channels',type=Path,help='Matching -NightHull CSV for one trace, same profile and rate')
    ap.add_argument('tracks',nargs='+')
    ap.add_argument('--margin',type=float,default=.5)
    opts=ap.parse_args()
    if opts.channels and (not opts.trace or len(opts.tracks)!=1):ap.error('Select a single trace')
    evidence=({k:rehearsal(opts.pack,k,opts.margin,opts.channels) for k in opts.tracks} if opts.trace
              else check(opts.pack,opts.tracks,opts.margin))
    print(json.dumps(evidence,indent=2,allow_nan=False))
