"""Look for repeating motifs in actual Unreal renders of Lantern Shoals.

From the project root, use --plan, film -NightViews=earth, then --shots.
The existing island, draw distances, lighting and planting are unchanged.
"""
from pathlib import Path
import argparse
import json
import math

import cv2
import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree

from shoreline import atlas, CELL, HALF, ROOT, TITLES

HEIGHT=1950.       # cm above ground
LENS=75.           # horizontal degrees


def plan(project,receipt):
    folder=project/'Content/Archipelago'
    _,land=atlas(folder/'Lantern.pni')
    z=land['z'].astype(float)*.01
    grove=np.fromfile(folder/'Copse.pnf',offset=12,dtype=[('p','<f4',2),('rest','u1',16)])
    field=cKDTree(grove['p']*.01)
    shore=json.loads(receipt.read_text())
    weight=land['w'].astype(float)
    weight/=np.maximum(1.,weight.sum(-1,keepdims=True))
    # Real openings in the canopy. A mostly level floor gives a more
    # nearly constant sampling footprint for a straight-down camera.
    slope=nd.maximum_filter(np.hypot(*np.gradient(z,CELL)),size=9)
    flat=(land['clear']>1250)&(land['road']>1350)&(z>3.)
    lines=[]
    covered=[]
    def aim(name,ij,score):
        xy=ij[:,::-1]*CELL-HALF
        space=field.query(xy)[0]
        a=score+np.minimum(20.,space)-np.minimum(25.,slope[tuple(ij.T)]*52.)
        if covered:
            # Do not let the three tests of a junction share one patch.
            # Two complete image diagonals leave a guard band between views.
            sep=cKDTree(covered).query(xy)[0]
            a=np.where(sep>=70.,a,-np.inf)
        if not len(a) or not np.isfinite(a).any():raise ValueError(f'No separate sample for {name}')
        best=np.argmax(a)
        covered.append(xy[best])
        x,y=xy[best]
        lines.append(f'Bed{name},{x*100:.1f},{y*100:.1f},{HEIGHT},-90,0,{LENS}')
    for i,label in enumerate(TITLES):
        ij=np.argwhere(flat&(weight[:,:,i]>.95))
        aim(label,ij,0.)
    for entry in shore['transitions']:
        label=entry['edge']
        a,b=[i for i,k in enumerate(TITLES) if k in label]
        shared=weight[:,:,a]+weight[:,:,b]
        ij=np.argwhere(flat&(weight[:,:,a]>.3)&(weight[:,:,b]>.3)&(shared>.925))
        disparity=np.abs(weight[:,:,a]-weight[:,:,b])[tuple(ij.T)]
        aim(label,ij,-15.*disparity-26.*(1.-shared[tuple(ij.T)]))
    print(len(lines),'terrain views')
    (project/'Saved/Views/earth.csv').write_text('\n'.join(lines)+'\n')


def strongest(im):
    # Slide the middle half of the actual view over the full field. Remove
    # light gradients and cap contrast from tree shadows. Report the best
    # repeat at any offset beyond the size of a small clump of grass.
    span=2*HEIGHT*.01*math.tan(math.radians(LENS*.5))
    grey=cv2.cvtColor(im,cv2.COLOR_BGR2GRAY).astype('f')
    y,x=grey.shape
    pixels=x/span
    near=cv2.GaussianBlur(grey,(0,0),pixels*.024)
    far=cv2.GaussianBlur(grey,(0,0),pixels*.22)
    band=near-far
    rms=float(np.sqrt(np.mean(band*band)))
    band=np.clip(band,-3*rms,3*rms)
    center=band[y//4:-y//4,x//4:-x//4]
    score=cv2.matchTemplate(band,center,cv2.TM_CCOEFF_NORMED)
    j,i=np.indices(score.shape)
    dx=(i-x//4)/pixels
    dy=(j-y//4)/pixels
    score[np.hypot(dx,dy)<.85]=-1
    at=np.unravel_index(score.argmax(),score.shape)
    return dict(correlation=round(float(score[at]),4),offsetM=[round(float(v[at]),2)for v in (dx,dy)],contrast=round(rms,3))


def control(im):
    # Positive control for every sample. Tile a two-metre piece from the
    # same camera at the same pixel density and rerun the identical test.
    h,w=im.shape[:2]
    n=round(w/(HEIGHT*.01*math.tan(math.radians(LENS*.5))))
    sample=im[(h-n)//2:(h-n)//2+n,(w-n)//2:(w-n)//2+n]
    return np.tile(sample,(math.ceil(h/n),math.ceil(w/n),1))[:h,:w]


def check(project,shots,dest):
    output=[]
    for row in (project/'Saved/Views/earth.csv').read_text().splitlines():
        label=row.split(',')[0]
        if not label.startswith('Bed'):continue
        source=shots/(label+'.png')
        im=cv2.imread(str(source))
        if im is None:raise ValueError(f'Missing shot {source}')
        result=strongest(im)
        test=strongest(control(im))
        output.append(dict(name=label[3:],source=row,**result,control=test['correlation']))
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_text(json.dumps(output,indent=2)+'\n')
    print('Checked',len(output),'views. Weakest positive control',min(o['control'] for o in output))
    for o in sorted(output,key=lambda o:-o['correlation'])[:5]:
        print(o['name'],o['correlation'],o['offsetM'],o['contrast'])
    assert len(output)>=len(TITLES) and len(set(o['name'] for o in output))==len(output)
    sites=np.array([o['source'].split(',')[1:3] for o in output],float)*.01
    assert cKDTree(sites).query(sites,k=2)[0][:,1].min()>=70.,'Overlapping terrain controls'
    assert all(o['control']>.9 and o['contrast']>.25 for o in output),'Control or contrast check failed'
    assert all(o['correlation']<.32 for o in output),'Inspect repeated patches'


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--project',type=Path,default=ROOT)
    parser.add_argument('--shore',type=Path,default=ROOT/'Saved/Reach/Shore/shore.json')
    parser.add_argument('--plan',action='store_true')
    parser.add_argument('--shots',type=Path)
    parser.add_argument('--out',type=Path,default=ROOT/'Saved/Reach/Shore/earth.json')
    args=parser.parse_args()
    if args.plan:plan(args.project,args.shore)
    if args.shots:check(args.project,args.shots,args.out)
