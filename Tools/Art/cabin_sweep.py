"""Measure intersections of actual seated rider meshes, using the game's positions.

Driver and passenger take separate -NightCabinSurvey -NightSkinTrace samples,
the latter adding -NightPassenger. The same steering input and hidden wheel
are held at zero for every passenger. Include identical skins on both seats.
"""
from argparse import ArgumentParser
import ctypes as ct
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import json
from functools import lru_cache
import numpy as np
from skin_motion import Skin,SAVED

# Seat offsets from NightCabin::Station in centimetres. Common hip position,
# suspension travel, vehicle rotation and lean cancel in the relative frame.
# First letter D or P selects the wheel; L/R is the pose of the left/right seat.
def layout(runner,rover,pitch,height=14):
    global PAIRS
    assert runner>0 and rover>0 and pitch>0
    PAIRS={
        "Runner": ("d","r",(0,runner,0)),
        "Rover front": ("d","r",(0,rover,0)),
        "Rover rear": ("l","r",(0,rover,0)),
        "Rover left": ("d","l",(-pitch,0,height)),
        "Rover right": ("r","r",(-pitch,0,height)),
        "Rover diagonal left": ("d","r",(-pitch,rover,height)),
        "Rover diagonal right": ("r","l",(-pitch,-rover,height)),
    }

layout(156,156,229)

@lru_cache
def native():
    src=Path(__file__).with_suffix('.cpp')
    key=hashlib.sha256(src.read_bytes()+src.with_name('surface_cut.h').read_bytes()).hexdigest()[:18]
    lib=SAVED/('cabin-'+key+('.dylib' if sys.platform=='darwin' else '.so'))
    if not lib.exists():
        SAVED.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=SAVED) as temp:
            output=Path(temp)/lib.name
            subprocess.run(['c++','-std=c++17','-O3','-fPIC','-shared','-Wall','-Wextra','-Werror',str(src),'-o',str(output)],check=True)
            os.replace(output,lib)
    api=ct.CDLL(str(lib))
    ptr,num,real=ct.c_void_p,ct.c_int,ct.c_double
    for k,params,r in [('buildTree',[num,num,ptr,ptr],ptr),('poseTree',[ptr,ptr],None),
                       ('boundSkin',[ptr]*6+[num,num],None),('rangeTree',[ptr]*3,None),('candidateFaces',[ptr,ptr,real,real,real,ptr,ptr],None),
                       ('freeTree',[ptr],None),('skinTree',[ptr]*6,None),('readTree',[ptr,ptr],None),('checkParts',[ptr,ptr,real,real,real,ptr],real),('checkPair',[ptr,ptr,real,real,real],real)]:
        f=getattr(api,k)
        f.argtypes=params
        f.restype=r
    return api

class Surface:
    def __init__(self,ref,p):
        api=native()
        x=np.ascontiguousarray(p,dtype='d')
        faces=np.ascontiguousarray(ref,dtype='i')
        assert np.isfinite(x).all() and faces.shape[1]==3 and x.shape[1]==3
        assert faces.min()>=0 and faces.max()<len(x)
        self.count=len(x)
        self.faces=len(faces)
        self.obj=api.buildTree(self.count,len(faces),faces.ctypes.data,x.ctypes.data)

    def __del__(self):
        if getattr(self,'obj',None):
            native().freeTree(self.obj)
            self.obj=None

    def pose(self,p):
        assert p.shape==(self.count,3)
        x=np.ascontiguousarray(p,dtype='d')
        native().poseTree(self.obj,x.ctypes.data)

    def skin(self,s,frame):
        assert self.count==len(s.p)
        native().skinTree(self.obj,s.p.ctypes.data,s.links.ctypes.data,s.weights.ctypes.data,
                          s.spin[frame].ctypes.data,s.off[frame].ctypes.data)

    def bound_range(self,lo,hi):
        assert lo.shape==hi.shape==(self.count,3) and np.all(lo<=hi)
        low,high=(np.ascontiguousarray(x,dtype='d') for x in (lo,hi))
        native().rangeTree(self.obj,low.ctypes.data,high.ctypes.data)

    def candidates(self,b,offset):
        x,y=np.zeros(self.faces,np.uint8),np.zeros(b.faces,np.uint8)
        native().candidateFaces(self.obj,b.obj,*offset,x.ctypes.data,y.ctypes.data)
        return np.flatnonzero(x),np.flatnonzero(y)

    def points(self):
        p=np.empty((self.count,3),dtype='d')
        native().readTree(self.obj,p.ctypes.data)
        return p

    def cuts(self,b,offset):
        lengths=np.zeros(self.faces)
        total=native().checkParts(self.obj,b.obj,*offset,lengths.ctypes.data)
        assert abs(total-lengths.sum())<1e-6
        return lengths

    def cross(self,b,offset):
        return native().checkPair(self.obj,b.obj,*offset)

def selftest():
    # The two triangles span a one-centimetre segment on their common axis.
    p=np.array([[-1.,-1.,0.],[1.,-1.,0.],[0.,1.,0.]])
    q=p[:,[0,2,1]]
    a,b=Surface([[0,1,2]],p),Surface([[0,1,2]],q)
    assert abs(a.cross(b,(0.,0.,0.))-1.)<1e-8
    assert np.allclose(a.cuts(b,(0.,0.,0.)),[1.])
    assert a.cross(a,(0.,0.,0.))==0.
    b.pose(q+[0.,100.,0.])
    assert a.cross(b,(0.,100.,0.))==0.
    assert abs(a.cross(b,(0.,-100.,0.))-1.)<1e-8
    # More than a leaf of triangles to exercise partitioning and refitting.
    tris=np.arange(72).reshape(-1,3)
    v=np.arange(24)[:,None,None]*[4.,0.,0.]
    c=Surface(tris,(p+v).reshape(-1,3))
    d=Surface(tris,(q+v+[-8.,0.,0.]).reshape(-1,3))
    assert abs(c.cross(d,(0.,0.,0.))-22.)<1e-8
    d.pose((q+v+[0.,0.,2.]).reshape(-1,3))
    assert c.cross(d,(0.,0.,0.))==0.
    assert abs(c.cross(d,(0.,0.,-2.))-24.)<1e-8

def measure(driver,right,left,frames,only,out,*,front=None,back=None):
    # Adjacent-row gun poses can differ even on the same side of the car.
    # The unarmed survey and external viewers keep the shared R/L poses.
    if (front is None)!=(back is None):
        raise ValueError("Both right-hand Rover stations are required")
    roles=dict(d=driver,l=left,r=right)
    slots={}
    if front is not None:
        roles.update(f=front,b=back)
        slots={"Rover front":"df","Rover rear":"lb","Rover right":"fb",
               "Rover diagonal left":"db","Rover diagonal right":"fl"}
    names=sorted(p.stem for p in (SAVED/driver).glob("*.nsb") if only is None or p.stem in only)
    assert names and (only is None or set(names)==set(only))
    poses={}
    trees={}
    error=0
    for tag in dict.fromkeys(roles.values()):
        for name in names:
            s=Skin(tag,name)
            assert len(np.unique(s.rate))==1 and set(s.test)=={9}
            assert np.array_equal(s.index,np.arange(s.frames))
            error=max(error,s.delta)
            for prop,kind in [('p','d'),('links','B'),('weights','d'),('spin','d'),('off','d')]:
                setattr(s,prop,np.ascontiguousarray(getattr(s,prop),dtype=kind))
            poses[tag,name]=s
            trees[tag,name]=tree=Surface(s.tri,s.p)
            for sample in {frames[0],frames[-1]}:
                tree.skin(s,sample)
                assert np.max(np.abs(tree.points()-s.mesh(sample)))<1e-5
        print(tag,len(names),'skins',flush=True)
    score=np.zeros((len(frames),len(PAIRS),len(names),len(names)))
    for f,index in enumerate(frames):
        for key,tree in trees.items():tree.skin(poses[key],index)
        for j,(label,(a,b,offset)) in enumerate(PAIRS.items()):
            if label in slots:
                a,b=slots[label]
            for i,x in enumerate(names):
                subject=trees[roles[a],x]
                for k,y in enumerate(names):
                    score[f,j,i,k]=subject.cross(trees[roles[b],y],offset)
        print(index,'total',round(score[f].sum(),2),'worst',round(score[f].max(),2),'hits',int((score[f]>.05).sum()),flush=True)
    report=dict(unit="cm of crossing curves on deformed triangles",tolerance=.05,
                driver=driver,right=right,left=left,front=front,back=back,poses=frames,hz=int(s.rate[0]),maxReconstructionErrorCm=error,skins=names,
                framePairTests=int(score.size),placements=len(PAIRS)*len(names)**2,placementsOverTolerance=int((score.max(0)>.05).sum()),
                cumulativeCm=round(float(score.sum()),4),maxCm=round(float(score.max()),4),rows={})
    for j,label in enumerate(PAIRS):
        v=score[:,j]
        where=np.unravel_index(np.argmax(v),v.shape)
        worst=dict(a=names[where[1]],b=names[where[2]],frame=frames[where[0]])
        rows=[(x,names[k],round(float(v[:,i,k].max()),3),frames[int(v[:,i,k].argmax())]) for i,x in enumerate(names)
              for k in range(len(names)) if v[:,i,k].max()>.05]
        report['rows'][label]=dict(offset=PAIRS[label][2],cumulativeCm=round(float(v.sum()),4),maxCm=round(float(v.max()),4),
             worst=worst,placementsOverTolerance=len(rows),pairs=rows)
        print(label,len(rows),round(v.max(),2),worst,flush=True)
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text(json.dumps(report,indent=1)+'\n')
    np.save(out.with_suffix('.npy'),score)
    print(out,report['framePairTests'],report['placementsOverTolerance'])

if __name__=='__main__':
    a=ArgumentParser(description=__doc__)
    a.add_argument('driver')
    a.add_argument('passenger')
    a.add_argument('--left')
    a.add_argument('--frames',type=int,nargs='+',default=[0,6,13,20,26,32,38,45,51])
    a.add_argument('--only',nargs='+')
    a.add_argument('--all',action='store_true')
    a.add_argument('--original',action='store_true',help='0.3.20 station offsets')
    a.add_argument('--out',type=Path,required=True)
    args=a.parse_args()
    selftest()
    if args.original:layout(100,116,154)
    if args.all:args.frames=list(range(Skin(args.driver,next((SAVED/args.driver).glob('*.nsb')).stem).frames))
    measure(args.driver,args.passenger,args.left or args.passenger,args.frames,args.only,args.out)
