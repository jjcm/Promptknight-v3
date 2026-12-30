"""Derive a silhouette from single-subject, white-studio renders for TRELLIS."""
import json
from pathlib import Path
import cv2
import numpy as np
import detached
import pale_surface
import studio_frame
import sys

def cut(path, dest,threshold=None,*,spec=None,studio=False):
    im=cv2.imread(str(path),cv2.IMREAD_COLOR)
    edge=np.concatenate([im[0],im[-1],im[:,0],im[:,-1]])
    white=np.median(edge,0)
    d=np.linalg.norm(im.astype(float)-white,axis=2)
    if threshold is None:threshold=72 if 'sumi' in path.stem else 22
    pad=0
    if studio:im,d,pad=studio_frame.quiet_margin(im,d,white)
    mask=(d>threshold).astype('uint8')
    mask=cv2.morphologyEx(mask,cv2.MORPH_CLOSE,np.ones((3,3),np.uint8))
    n,l,stats,centroids=cv2.connectedComponentsWithStats(mask,8)
    area=stats[:,4]
    if n<2:raise ValueError('No silhouette')
    obj=1+int(np.argmax(area[1:]))
    missing=detached.from_components(stats,obj,mask.size)
    mask=(l==obj).astype('uint8')
    mask,restored=pale_surface.repair(d,white,mask,threshold)
    # Fill islands of specular white inside the subject, but keep armpits clear.
    n,labels,stats,centroids=cv2.connectedComponentsWithStats(1-mask,8)
    inside=(stats[:,4]<mask.size*.0025)
    mask[inside[labels]]=1
    mask=cv2.morphologyEx(mask,cv2.MORPH_CLOSE,np.ones((3,3),np.uint8))
    initial=int(mask.sum())
    if spec and spec.get('rig')=='crawler':
        import crawler_layout
        mask=crawler_layout.cut_shadow(im,mask,spec)
    x,y,w,h=cv2.boundingRect(mask)
    if w<im.shape[1]*.18 or h<im.shape[0]*.18 or not .045 < mask.mean() < .90:
        raise ValueError(f"Wrong size or background for a complete subject: {path}, {mask.mean()}, {w}x{h}")
    a=cv2.GaussianBlur(mask*255,(3,3),.6)
    dest.parent.mkdir(exist_ok=True,parents=True)
    assert cv2.imwrite(str(dest),np.dstack((im,a)))
    src=json.loads(path.with_suffix('.json').read_text())
    if pad:src['studio_padding']=pad
    if restored:src['pale_repair']=restored
    if missing:src['detached']=missing
    if initial!=int(mask.sum()):src['exterior_shadow_pixels']=initial-int(mask.sum())
    src.update(box=[x,y,w,h],coverage=float(mask.mean()),variant=path.stem)
    dest.with_suffix('.json').write_text(json.dumps(src,indent=2))
    dest.with_suffix('.txt').write_text(src["prompt"]+"\n")
    print(path.stem,'->',dest,src['box'],round(src['coverage'],3))
    return src
if __name__=="__main__":
    for name in sys.argv[1:]:
        cut(Path('Plates')/(name+'.png'),Path('Concepts')/(name.rsplit('_',1)[0]+'.png'))
