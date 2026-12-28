"""Check the portrait camera against both eye patches in the shipped quadrupeds."""
from pathlib import Path
import argparse
import json
import sys
from types import SimpleNamespace

import numpy as np
from night_bundle import bundle

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'Tools/Forge'))
import faceview


def measure(key,folder):
    rec={}
    _,_,bones,*_=bundle(ROOT/'Content/Wardrobe'/(key+'.pns'),portrait=rec)
    index={name:j for j,(name,parent,v) in enumerate(bones)}
    actor=SimpleNamespace(surface=lambda:rec['surface'],kind=rec['kind'],h=rec['size'][2],
                          at=lambda label:np.array(bones[index[label]][2]),index=index,aux={})
    assert actor.kind=='quadruped' and len(rec['eyes'])==2
    cam=faceview.look(actor,folder/key)
    axis=np.asarray(cam['axes'])
    centers=[]
    for eye in rec['eyes']:
        xyz=actor.at('head')+eye['lid'].reshape(-1,3)
        xy=(xyz-np.array(cam['mid']))@axis[:,:2]/(cam['step']*cam['size'])
        centers.append(xy.mean(0))
        assert np.max(np.abs(xy))<.48,(key,'clipped eye')
    left,right=sorted(centers,key=lambda pt:pt[0])
    gap=right-left
    assert gap[0]>.075 and abs(gap[1])<.11,(key,'sightline',gap)
    return dict(skin=key,yaw=round(cam['yaw'],2),separation=round(float(gap[0]),4),
                heightDifference=round(float(abs(gap[1])),4))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out',type=Path,default=ROOT/'Saved/QA/portraits')
    args=parser.parse_args()
    rows=[measure(k,args.out) for k in ('dash','dash_meshy','guest_biscuit','guest_fox','guest_ice','guest_mochi')]
    (args.out/'stock.json').write_text(json.dumps(rows,indent=2)+'\n')
    print('Verified',len(rows),'paired eye views')
