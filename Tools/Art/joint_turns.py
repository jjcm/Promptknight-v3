"""Measure wrap-safe angular speeds and local winding on UE contact chains."""
import argparse
import json
import re
from pathlib import Path

from skin_motion import ACTIONS, SAVED, Skin, np


def angles(x,y):
    # Frobenius product is the trace of the relative rotation.
    return np.degrees(np.arccos(np.clip(((x*y).sum(axis=(-1,-2))-1)*.5,-1.,1.)))


def chain(bones):
    # These are the contact bonenames in the hand / radial / foreleg rigs.
    keep=r'(?:t[07]_[0-9]+|(?:front|carpal|elbow|shoulder|upperarm|clavicle|forearm|wrist|palm|hand)[LR])'
    return np.asarray([j for j,bone in enumerate(bones) if re.fullmatch(keep,bone)],dtype=int)


def moments(s,j,fs):
    R=s.spin[fs][:,j]
    P=s.spin[fs][:,np.array(s.parent)[j]]
    Q=np.swapaxes(P,-1,-2)@R
    def describe(x):
        i,k=np.unravel_index(np.argmax(x),x.shape)
        f=fs[i+len(fs)-len(x)]
        return dict(peak=round(float(x[i,k]),3),p99=round(float(np.percentile(x,99)),3),
            joint=s.bones[j[k]],here=s.describe(int(f)))
    return dict(local=describe(angles(P,R)),turn=describe(angles(R[1:],R[:-1])),
                flex=describe(angles(Q[1:],Q[:-1])))


def audit(tag,key):
    s=Skin(tag,key)
    j=chain(s.bones)
    if not len(j):return []
    sets=[]
    for hz,n in np.unique(s.info[:,:2].astype(int),axis=0):
        fs=np.where((s.test==n)&(s.rate==hz))[0]
        if len(fs)>1:sets.append(dict(action=ACTIONS[n],hz=int(hz),test=int(n),**moments(s,j,fs)))
    return sets


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag',nargs='+')
    p.add_argument('--keys',nargs='+')
    p.add_argument('--out',type=Path)
    p.add_argument('--show',nargs='+',default=['turn','local'],choices=['turn','local','flex'])
    args=p.parse_args()
    output={}
    for tag in args.tag:
        result=output[tag]={}
        keys=args.keys or sorted(f.stem for f in (SAVED/tag).glob('*.nsb'))
        for key in keys:
            sets=result[key]=audit(tag,key)
            if not sets:continue
            print(tag,key,end='')
            for condition in [lambda i:i<6,lambda i:6<=i<9,lambda i:i==9]:
                sub=[item for item in sets if condition(item['test'])]
                print(' |',end='')
                if sub:
                    for metric in args.show:
                        x=max((item[metric]for item in sub),key=lambda x:x['peak'])
                        print(' %.1f° %s@%d/%d'%(x['peak'],x['joint'],x['here']['test'],x['here']['frame']),end='')
            print()
    if args.out:args.out.write_text(json.dumps(output,indent=2)+'\n')
