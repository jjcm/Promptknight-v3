"""Read a runtime UE skin trace. Positions in cm. Never re-pose or retarget.

Each frame contains the final FK matrices and 61 equally spaced skinned
points. Verify the replay against those before measuring any geometry.
The vertex and triangle tables come directly from Wardrobe on this run.
"""
import argparse
import json
import numpy as np
from pathlib import Path
from scipy.spatial.transform import Rotation

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'/'Surface'
ACTIONS=['pistol','smg','rifle','shotgun','scope','mallet','wall162','wall230','wall102','steer']


def norm(p):
    return np.linalg.norm(p,axis=-1)


def unit(x):
    return x/np.maximum(norm(x)[...,None],1.e-13)


class Skin:
    def __init__(self,tag,key):
        self.key=key
        path=SAVED/tag/(key+'.nsb')
        with path.open('rb') as f:
            version,n,m,b,pins=map(int,np.fromfile(f,'<i4',5))
            assert version==1 and m%3==0 and 1<b<256 and n>0
            self.rest=np.fromfile(f,'<f4',b*3).reshape(b,3).astype(float)
            self.bones=[]
            self.parent=[]
            for _ in range(b):
                j,size=map(int,np.fromfile(f,'<i4',2))
                self.bones.append(f.read(size).decode())
                self.parent.append(j)
            raw=np.fromfile(f,[('bind','<3f4'),('links','4u1'),('bias','4u1')],n)
            self.p=raw['bind'].astype(float)
            self.links=np.ascontiguousarray(raw['links'])
            self.weights=raw['bias']/255.
            assert np.max(self.links)<b and np.allclose(self.weights.sum(axis=1),1.)
            self.tri=np.fromfile(f,'<u4',m).reshape(-1,3).astype(np.int32)
            assert 0<=self.tri.min()<=self.tri.max()<n
            rows=np.fromfile(f,'<f4').reshape(-1,7+7*b+3*pins).astype(float)
        assert np.isfinite(rows).all()
        self.info=rows[:,:7]
        self.rate=rows[:,0].astype(int)
        self.test=rows[:,1].astype(int)
        self.index=rows[:,2].astype(int)
        self.phase=rows[:,3]
        self.lip=rows[:,4:7]
        joint=rows[:,7:7+7*b].reshape(-1,b,7)
        self.at=joint[:,:,:3]
        self.spin=Rotation.from_quat(joint[:,:,3:].reshape(-1,4)).as_matrix().reshape(-1,b,3,3)
        self.off=self.at-np.einsum('fbjk,bk->fbj',self.spin,self.rest)
        self.frames=len(rows)
        ids=np.arange(pins,dtype=int)*(n-1)//(pins-1)
        stamped=rows[:,7+7*b:].reshape(-1,pins,3)
        self.delta=float(norm(stamped-self.points(ids)).max())
        assert self.delta<.002,(key,self.delta)
        for hz,test in np.unique(self.info[:,:2],axis=0):
            seq=self.index[(self.rate==hz)&(self.test==test)]
            assert np.array_equal(seq,np.arange(len(seq))),(key,hz,test)
        self.area=None

    def sample(self,hz,test,i):
        return int(np.where((self.rate==hz)&(self.test==test)&(self.index==i))[0].item())

    def describe(self,i):
        return dict(hz=int(self.rate[i]),test=int(self.test[i]),frame=int(self.index[i]),
                    phase=round(float(self.phase[i]),5))

    def points(self,ids,frames=slice(None)):
        ids=np.asarray(ids)
        out=np.zeros((len(self.info[frames]),len(ids),3))
        for slot in range(4):
            joint=self.links[ids,slot]
            weight=self.weights[ids,slot]
            take=np.where(weight>0)[0]
            if not len(take):continue
            which=joint[take]
            rotated=np.einsum('fnxy,ny->fnx',self.spin[frames][:,which],self.p[ids[take]])
            out[:,take,:]+=(rotated+self.off[frames][:,which])*weight[take][None,:,None]
        return out

    def mesh(self,i):
        return self.points(np.arange(len(self.p)),slice(i,i+1))[0]

    def seams(self):
        """Every candidate must be a split in an oppositely traversed edge.

        Bind coincidence alone counts nothing. Reject ambiguous junctions,
        zero-length edges and near-back-to-back surfaces. These are suspected
        seams for inspection. No vertex is ever welded by this diagnostic.
        """
        p,f=self.p,self.tri
        _,ids,remap=np.unique(p,axis=0,return_index=True,return_inverse=True)
        remap=remap.ravel()
        u,v,w=p[f.T]
        normal=unit(np.cross(v-u,w-u))
        self.area=norm(np.cross(v-u,w-u))*.5
        self.geo=remap[f]
        a,b=f.ravel(),f[:,[1,2,0]].ravel()
        la,lb=remap[a],remap[b]
        label=np.minimum(la,lb)*len(p)+np.maximum(la,lb)
        order=np.argsort(label)
        edges=label[order]
        where=np.r_[0,1+np.flatnonzero(np.diff(edges)),len(order)]
        both=where[:-1][np.diff(where)==2]
        l,r=order[both],order[both+1]
        ok=(la[l]==lb[r])&(la[l]!=lb[l])&(lb[l]==la[r])
        ok&=np.einsum('ij,ij->i',normal[l//3],normal[r//3])>-.75
        ok&=(self.area[l//3]>1.e-7)&(self.area[r//3]>1.e-7)
        pairs=np.stack([np.r_[a[l[ok]],b[l[ok]]],np.r_[b[r[ok]],a[r[ok]]]],axis=1)
        pairs=np.unique(np.sort(pairs[pairs[:,0]!=pairs[:,1]],axis=1),axis=0)
        # Compare actual coefficients, allowing reordered or repeated slots.
        weights=np.zeros((len(p),len(self.bones)),dtype=np.int16)
        np.add.at(weights,(np.arange(len(p))[:,None],self.links),np.rint(self.weights*255).astype(np.int16))
        self.unique=ids
        variant=np.any(weights!=weights[ids[remap]],axis=-1)
        unsafe=pairs[np.any(weights[pairs[:,0]]!=weights[pairs[:,1]],axis=-1)]
        self.pairs=pairs
        self.uncertain=unsafe
        facts=dict(key=self.key,vertices=len(p),triangles=len(f),frames=self.frames,
                   duplicate_positions=len(p)-len(ids),mixed=int(variant.sum()),
                   split_pairs=len(pairs),different=len(unsafe),error_cm=round(self.delta,7),
                   largest_gap_cm=0.,over_mm=0)
        if len(unsafe):
            miss=norm(self.points(unsafe[:,0])-self.points(unsafe[:,1]))
            i,j=np.unravel_index(np.argmax(miss),miss.shape)
            facts.update(largest_gap_cm=round(float(miss[i,j]),6),over_mm=int((miss.max(axis=0)>.1).sum()),
                         where=self.describe(i),pair=unsafe[j].tolist(),
                         at=np.round(p[unsafe[j,0]],3).tolist(),
                         links=[{self.bones[k]:int(weights[q,k])for k in np.flatnonzero(weights[q])}for q in unsafe[j]])
        return facts


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('keys',nargs='*')
    p.add_argument('--out',type=Path)
    p.add_argument('--expect',type=int)
    args=p.parse_args()
    keys=args.keys or sorted(src.stem for src in (SAVED/args.tag).glob('*.nsb'))
    if args.expect:assert len(keys)==args.expect,len(keys)
    result=[Skin(args.tag,key).seams() for key in keys]
    assert result
    for k in ['vertices','triangles','frames','duplicate_positions','mixed','split_pairs','different','over_mm']:
        print(k,sum(row[k]for row in result))
    for row in sorted(result,key=lambda r:-r['largest_gap_cm']):
        if row['mixed']:print(row['key'],row['mixed'],row['different'],row['over_mm'],row['largest_gap_cm'],row.get('where'))
    print('Largest error against skin points in Unreal, cm',max(row['error_cm'] for row in result))
    if args.out:
        args.out.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':main()
