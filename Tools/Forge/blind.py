"""Score a family prior on held-out cameras from an entirely different skin.
No training, cache mutation, or access to the GPU is needed.
"""
import argparse,os,json,hashlib,time
from pathlib import Path
import torch
import numpy as np
from torch.utils.data import DataLoader
from mocap.model import JointReader,decode,SIZE,HM
from mocap.train import Views

def sha(path):
    with path.open("rb") as f:return hashlib.file_digest(f,'sha256').hexdigest()
def summary(e):
    return dict(mean=round(float(e.mean()),4),p95=round(float(np.quantile(e,.95)),4),
                frac5=round(float((e<=5).mean()),4),frac10=round(float((e<=10).mean()),4))
def test(weights,folder,frames,split=25):
    t=time.monotonic()
    data=json.loads((folder/'labels.json').read_text())
    names=[v['name'] for v in data['keypoints']]
    ck=torch.load(weights,map_location='cpu',weights_only=True)
    assert names==list(ck['names'])
    model=JointReader(len(names))
    model.load_state_dict(ck['state_dict'],strict=True)
    del ck
    model.eval()
    ids=[p for p in sorted(folder.glob('*_meta.json')) if int(p.name[:5])%split==0]
    if len(ids)>frames:ids=[ids[k] for k in np.linspace(0,len(ids)-1,frames).round().astype(int)]
    assert len(ids)>=18
    loader=DataLoader(Views(ids,False),batch_size=4,num_workers=0)
    errors=[]
    with torch.inference_mode():
        for x,target,st in loader:
            pred,confidence=decode(model(x).float())
            err=(pred*(SIZE/HM)-target).norm(dim=-1)*st[:,None,2]/(SIZE*st[:,None,3])
            errors.append(err.numpy())
    e=np.vstack(errors)
    return dict(family=folder.name,source=weights.name,sha256=sha(weights),folder=folder.parent.parent.name,
                split=split,frames=[int(p.name[:5]) for p in ids],seconds=round(time.monotonic()-t,3),
                front=summary(e[::2]),side=summary(e[1::2]),all=summary(e),
                joints={name:summary(e[:,i]) for i,name in enumerate(names)})
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('folder',type=Path)
    ap.add_argument('reader',type=Path)
    ap.add_argument('report',type=Path)
    ap.add_argument('--split',type=int,default=25)
    ap.add_argument('--frames',type=int,default=48)
    args=ap.parse_args()
    scores=test(args.reader,args.folder,args.frames,args.split)
    args.report.parent.mkdir(parents=True,exist_ok=True)
    args.report.write_text(json.dumps(scores,indent=2)+'\n')
    print('front',scores['front'],'side',scores['side'],'seconds',scores['seconds'])
