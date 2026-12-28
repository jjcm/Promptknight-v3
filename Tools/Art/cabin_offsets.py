"""Cross all sampled times for every two occupied seats including late passengers.

The recorded game matrices are independent per seat. Swept hulls of each
leaf rule out non-overlapping ranges. For the remaining leaves, intersect
the original animated triangles for every pair of times. Arbitrary phase
differences can be more extreme than those seen under shared throttle.
"""
from argparse import ArgumentParser
from pathlib import Path
import json
import numpy as np
import cabin_sweep as check
from cabin_sweep import Skin,Surface,native,SAVED

def read(tag,name):
    s=Skin(tag,name)
    assert len(np.unique(s.rate))==1 and set(s.test)=={9} and np.array_equal(s.index,np.arange(s.frames))
    for k,dtype in [('p','d'),('links','B'),('weights','d'),('spin','d'),('off','d')]:
        setattr(s,k,np.ascontiguousarray(getattr(s,k),dtype=dtype))
    tree=Surface(s.tri,s.p)
    native().boundSkin(tree.obj,s.p.ctypes.data,s.links.ctypes.data,s.weights.ctypes.data,
                       s.spin.ctypes.data,s.off.ctypes.data,s.frames,len(s.bones))
    return s,tree

def submesh(s,ids):
    v,t=np.unique(s.tri[ids].ravel(),return_inverse=True)
    return t.reshape(-1,3),s.points(v)

def exact(partA,partB,offset):
    ta,xa=partA
    tb,xb=partB
    assert len(ta)>0 and len(tb)>0
    result=np.zeros((len(xa),len(xb)))
    # Reject time pairs with separated component envelopes.
    lo1,hi1=xa.min(axis=1),xa.max(axis=1)
    lo2,hi2=xb.min(axis=1)+offset,xb.max(axis=1)+offset
    x,y=np.where(np.all((lo1[:,None]<=hi2)&(hi1[:,None]>=lo2),axis=-1))
    if len(x):
        a=Surface(ta,xa[0])
        right={i:Surface(tb,xb[i]) for i in np.unique(y)}
        prev=-1
        for i,j in zip(x,y):
            if i!=prev:
                a.pose(xa[i])
                prev=i
            result[i,j]=a.cross(right[j],offset)
    return result

def test():
    check.selftest()
    z=(0.,0.,0.)
    p=np.array([[-1.,-1.,0.],[1.,-1.,0.],[0.,1.,0.]])
    q=p[:,[0,2,1]]
    a=np.array([p+[10.,0.,0.],p])
    b=np.array([q,q+[11.,0.,0.]])
    t=np.array([[0,1,2]],dtype=np.int32)
    x,y=Surface(t,a[0]),Surface(t,b[0])
    assert len(x.candidates(y,z)[0])==0
    x.bound_range(a.min(axis=0),a.max(axis=0))
    y.bound_range(b.min(axis=0),b.max(axis=0))
    assert all(np.array_equal(row,[0]) for row in x.candidates(y,z))
    assert all(len(row)==0 for row in x.candidates(y,(0.,20.,0.)))
    hits=exact((t,a),(t,b),z)
    assert hits[0,0]==hits[1,1]==0 and abs(hits[1,0]-1.)<1.e-7

def variants(driver,right,left,armed):
    """Use the correct Rover row for every passenger, including mixed crews."""
    seats={'d':driver,'r':right,'l':left}
    if not armed:
        for row,(a,b,offset) in check.PAIRS.items():
            yield row,(seats[a],seats[b],offset)
        return
    # The two passengers can independently stow a weapon. The driver
    # always has the wheel, even if the passenger in back is firing.
    mobile={'D':driver,'R':str(armed/'right'),'L':str(armed/'left'),
            'F':str(armed/'front'),'B':str(armed/'back')}
    slots={'Runner':'DR','Rover front':'DF','Rover rear':'LB','Rover left':'DL',
           'Rover right':'FB','Rover diagonal left':'DB','Rover diagonal right':'FL'}
    for row,(a,b,offset) in check.PAIRS.items():
        f,s=slots[row]
        yield row,(seats[a],seats[b],offset)
        yield row+' / second aiming',(seats[a],mobile[s],offset)
        if f!='D':
            yield row+' / first aiming',(mobile[f],seats[b],offset)
            yield row+' / both aiming',(mobile[f],mobile[s],offset)


def crossed_arms(first,second):
    """Two armed passengers using different weapon classes in an ordered pair."""
    if first is None or Path(first).resolve()==Path(second).resolve():
        raise ValueError("Choose two different passenger captures")
    # Preserve the side and row offsets used in the regular single-gun survey.
    count=0
    for label,(a,b,offset) in variants(None,None,None,Path(first)):
        if label.endswith(' / both aiming'):
            count+=1
            yield label,(a,str(Path(second)/Path(b).relative_to(first)),offset)
    assert count==3


def check_all(driver,right,left,path,only=None,armed=None,other_armed=None):
    test()
    names=sorted(p.stem for p in (SAVED/driver).glob("*.nsb") if only is None or p.stem in only)
    assert names and (only is None or set(names)==set(only))
    data={}
    poses=set()
    hz=set()
    cases=list(variants(driver,right,left,armed) if other_armed is None else crossed_arms(armed,other_armed))
    base={}
    kinds=dict.fromkeys(folder for _,(a,b,_) in cases for folder in (a,b))
    for tag in kinds:
        if only is None and {p.stem for p in (SAVED/tag).glob("*.nsb")}!=set(names):
            raise ValueError("Missing or extra riders in "+str(tag))
        for name in names:
            skin,tree=read(tag,name)
            reference=base.setdefault(name,skin)
            if reference is not skin and (reference.bones!=skin.bones or reference.parent!=skin.parent or any(
                    not np.array_equal(getattr(reference,k),getattr(skin,k)) for k in ('p','tri','links','weights'))):
                raise ValueError("Rider identity reused for different geometry")
            poses.add(skin.frames)
            hz.add(int(skin.rate[0]))
            data[tag,name]=skin,tree
        print(tag,len(names),'rigs',flush=True)
    assert len(poses)==len(hz)==1
    n=poses.pop()
    counts={}
    peak=0.
    hits=0
    possible=0
    tests=0
    overlaps=0
    lookup={}
    for row,(first,second,offset) in cases:
        key=(first,second,offset)
        if key not in lookup:
            candidates=[]
            for x in names:
                sa,tree=data[first,x]
                for y in names:
                    sb,other=data[second,y]
                    p,q=tree.candidates(other,offset)
                    if len(p):
                        candidates.append((x,y,p,q))
            print(row,'possible pairs',len(candidates),'faces',sum(len(p)+len(q) for _,_,p,q in candidates),flush=True)
            worst=0.
            any_pairs=[]
            tally=0
            for x,y,p,q in candidates:
                sa=data[first,x][0]
                sb=data[second,y][0]
                score=exact(submesh(sa,p),submesh(sb,q),offset)
                cut=float(score.max())
                if cut>0:
                    worst=max(worst,cut)
                    at=[int(k) for k in np.unravel_index(score.argmax(),score.shape)]
                    pairs=int((score>0).sum())
                    tally+=pairs
                    any_pairs.append(dict(a=x,b=y,at=at,maximumCm=cut,phasePairs=pairs))
                    print(x,y,at,pairs,round(cut,3),flush=True)
            lookup[key]=dict(placements=len(names)**2,sweptCandidates=len(candidates),offset=offset,
                             worstCm=worst,pairs=any_pairs,phasePairsWithCuts=tally)
        counts[row]=lookup[key]
        possible+=counts[row]['sweptCandidates']
        peak=max(peak,counts[row]['worstCm'])
        hits+=counts[row]['phasePairsWithCuts']
        overlaps+=len(counts[row]['pairs'])
        tests+=n*n*len(names)**2
    result=dict(driver=driver,right=right,left=left,hz=hz.pop(),posesPerOccupant=n,skins=names,seats=counts,
                framePairTests=tests,placements=len(names)**2*len(cases),sweptCandidates=possible,
                placementsWithCuts=overlaps,phasePairsWithCuts=hits,maxCm=peak,
                maxReconstructionErrorCm=max(s.delta for s,_ in data.values()))
    if armed:
        result['armed']=str(armed)
    if other_armed:
        result['otherArmed']=str(other_armed)
    path.write_text(json.dumps(result,indent=2)+'\n')
    print(tests,'pairs',possible,'candidates',hits,'cuts',peak,'max',flush=True)
    return result

if __name__=='__main__':
    ap=ArgumentParser(description=__doc__)
    ap.add_argument('driver')
    ap.add_argument('passenger')
    ap.add_argument('--left')
    ap.add_argument('--armed',type=Path,help="Also pair armed riders with stowed ones. Point to the armed Surface directory.")
    ap.add_argument('--other-armed',type=Path,help="Only cross both-aiming stations against a second weapon capture")
    ap.add_argument('--only',nargs='+')
    ap.add_argument('--original',action='store_true')
    ap.add_argument('--out',type=Path,required=True)
    args=ap.parse_args()
    if args.original:check.layout(100,116,154)
    check_all(args.driver,args.passenger,args.left or args.passenger,args.out,args.only,args.armed,args.other_armed)
