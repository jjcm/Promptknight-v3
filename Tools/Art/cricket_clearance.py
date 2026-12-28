"""Audit five gun envelopes against all stored skin vertices on a crawler.

The game animates the mechanical stand separately. This measures separation
of the gun itself from the creature on the stored animation samples, before
any dynamic aim offset or gait blending. No face-only sampling or pruning.
"""
import argparse,sys,json
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
from scipy.sparse import csr_matrix

from cricket_repeat import QA,ROOT,DEST
from step_preview import digest
from beats import unpack
from night_bundle import bundle
sys.path.insert(0,str(ROOT/'Tools/Forge'))
from clearance import boxes

def skin_matrix(mesh,bones):
    v=mesh['points'].astype(float)
    weights,indices=mesh['weights'],mesh['joints']
    assert np.allclose(weights.sum(axis=1),1.) and indices.max()<len(bones)
    # Each weighted homogeneous rest position contributes one rotated
    # vector and one translation per bone. The operator remains constant.
    n=len(v)
    xyzw=np.column_stack((v,np.ones(n)))
    rows=np.arange(n).repeat(16)
    cols=(4*indices[:,:,None]+np.arange(4)).ravel()
    data=(weights[:,:,None]*xyzw[:,None,:]).ravel()
    matrix=csr_matrix((data,(rows,cols)),shape=(n,4*len(bones)))
    matrix.eliminate_zeros()
    return matrix

def samples(op,bones,track,step=8):
    raw=track[3]
    size=len(raw[0])
    pos,rot,_=unpack(bones,track)
    rest=np.array([p for _,_,p in bones])
    p=pos-np.einsum('fbjk,bk->fbj',rot,rest)
    mat=np.concatenate((rot,p[:,:,:,None]),axis=3)
    batched=b''.join(raw)
    count=len(raw)
    center=np.ndarray((count,3),'<f',batched,size-24,(size,4))
    q=np.ndarray((count,4),'<i2',batched,size-12,(size,2))
    mount=Rotation.from_quat(q.astype(float)/32767.).as_matrix()
    scales=np.ndarray((count,),'<f',batched,size-4,(size,))
    assert np.all(np.isfinite(scales)) and scales.min()>0.
    # Transform the bone matrices into the prop frame once per sample.
    x=mat[:count].copy()
    x[:,:,:,3]-=center[:,None,:]
    local=np.einsum('fij,fbik->fbkj',mount,x).reshape(count,-1,3)
    for j in range(0,count,step):
        group=local[j:j+step]
        xyz=op@group.transpose(1,0,2).reshape(op.shape[1],-1)
        yield j,xyz.reshape(op.shape[0],len(group),3),scales[j:j+step].astype(float)

def inspect(path):
    mesh={}
    key,n,bones,library,*_=bundle(path,mesh=mesh)
    op=skin_matrix(mesh,bones)
    closest=[]
    total=0
    names=['Pistol','SMG','Rifle','Shotgun','Sniper']
    for name,track in library.items():
        g=track[1]
        if g<0:continue
        centers,extent=boxes(g)
        shot=None
        bad=0
        for start,v,s in samples(op,bones,track):
            # Multiplication by the prop scale happens after the comparison.
            # Scaling the boxes before subtraction avoids a division per point.
            x,y,z=v.transpose(2,0,1)
            best=np.full(x.shape,np.inf)
            for c,e in zip(centers,extent):
                dx=np.abs(x-c[0]*s)-e[0]*s
                dy=np.abs(y-c[1]*s)-e[1]*s
                dz=np.abs(z-c[2]*s)-e[2]*s
                np.minimum(best,np.maximum(np.maximum(dx,dy),dz),out=best)
            assert np.isfinite(best).all()
            bad+=int(np.sum(best.min(axis=0)<0.))
            i,j=np.unravel_index(best.argmin(),best.shape)
            candidate=(float(best[i,j]),int(start+j),int(i))
            if shot is None or candidate<shot:shot=candidate
        distance,frame,i=shot
        dominant=bones[mesh['joints'][i,mesh['weights'][i].argmax()]][0]
        row=dict(track=name,gun=names[g],frames=len(track[3]),overlapFrames=bad,
                 leastGapCm=round(distance,5),nearestFrame=frame,nearestVertex=i,bone=dominant)
        closest.append(row)
        total+=row['frames']
    assert len(closest)==31 and total>3000
    for gun in names:
        print(path.stem[:7],gun,min((r['leastGapCm'],r['track'],r['bone']) for r in closest if r['gun']==gun))
    return dict(skinSHA256=digest(path),vertices=int(n),samples=total,vertexSamples=total*n,
                overlapFrames=sum(r['overlapFrames'] for r in closest),
                leastGapCm=min(r['leastGapCm'] for r in closest),tracks=closest)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file',type=Path)
    args=parser.parse_args()
    if args.file:
        result=inspect(args.file)
        print('Frames overlapping',result['overlapFrames'])
    else:
        data=dict(method='Smallest signed maximum-axis gap from the posed skin to the conservative weapon boxes. Measurements in centimetres at stored gameplay samples before aim offsets or blending. Excludes the intentional support mount. The test does not sample triangle interiors or certify all intermediate poses.',
                green=inspect(ROOT/'Content/Wardrobe/guest_fiddle.pns'),
                blue=inspect(next((QA/'antenna44/Skins').glob('*.pns'))))
        (DEST/'GunClearance.json').write_text(json.dumps(data,indent=2,allow_nan=False)+'\n')
        print('Frames overlapping',data['green']['overlapFrames'],data['blue']['overlapFrames'])
