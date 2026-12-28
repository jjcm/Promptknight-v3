"""Fit breakable roadside discoveries to holes in the original shelter survey.
The survey samples threats at eight compass bearings. These are the first
points of the 15 groups missing nearby cover from at least 3/4 of them.
Keep the search independent of the follow-up pass (which includes the props).
"""
from collections import Counter
import argparse
import math

import numpy as np
from scipy.spatial import cKDTree
from scipy.ndimage import map_coordinates

from shoreline import HALF, CELL, ROOT, atlas

# field, centre of exposed area in cm, preferred facing (downhill or to trail)
GAPS=[
    (2,-86812,-80812,62), (2,-164812,-44812,115), (2,-158812,27188,168),
    (4,57188,-176812,-61), (4,45188,-146812,18), (4,87188,-50812,-40), (4,81188,-32812,82),
    (5,123188,-26812,102), (5,75188,-2812,-123), (5,141188,81188,-27),
    (6,93188,75188,-140), (6,51188,81188,-31), (6,123188,111188,13), (6,51188,147188,123),
    (7,-32812,147188,74),
    # The two largest gaps extend another 60 m. Smaller cairns along their outer edges.
    (2,-86812,-74812,-12), (6,99188,75188,136),
    # Four of eight sight lines at this marsh gap had no nearby cover.
    # Keep this after the waystones to preserve the earlier site order.
    (7,-74812,135188,42),
    # Last 60 m survey cell with no shelter against 3/4 of nearby rifles.
    (5,165188,33188,180),
]
def place():
    folder=ROOT/'Content/Archipelago'
    _,land=atlas(folder/'Lantern.pni')
    tree=cKDTree(np.fromfile(folder/'Copse.pnf',dtype=[('xy','<f',2),('etc','V16')],offset=12)['xy'])
    shrubs=cKDTree(np.fromfile(folder/'Briar.pnf',dtype=[('xy','<f',2),('etc','V16')],offset=12)['xy'])
    def sample(frame,xy):
        uv=(xy*.01+HALF)/CELL
        return map_coordinates(frame,np.stack([uv[...,1],uv[...,0]]),output=float,order=1,mode='nearest')
    def vector(angle):
        return np.stack([np.cos(angle),np.sin(angle)],axis=-1)
    ring=vector(np.arange(16)*math.pi/8)*355
    t=np.arange(1800)+1
    delta=vector(t*2.39996323)*(400+np.sqrt(t[:,None]/t[-1])*1500)
    rows=[]
    seen=Counter()
    for region,x,y,angle in GAPS:
        xy=np.rint(delta+[x,y])
        z=sample(land['z'],xy)
        # The cactus planter is buried 70 cm and its widest rim measures
        # 176.5 cm from the centre. Sample 31.5 cm past it on the dune.
        radius=208 if region==4 and seen[region]==3 else 355
        h=sample(land['z'],xy[:,None]+ring*(radius/355))
        road=sample(land['road'],xy)
        reserved=sample(land['clear'],xy)
        nearest=tree.query(xy)[0]
        weeds=shrubs.query(xy)[0]
        grade=np.max(abs(h-z[:,None]),axis=1)
        colour=sample(land['w'][...,region],xy)
        face=np.deg2rad(angle)+.67*np.cos(t*2.22)
        lens=xy+vector(face)*870
        level=sample(land['z'],lens)-z
        viable=((z>=55)&(grade<52)&(road>850)&(reserved>770)&(nearest>840)&(weeds>380)
                &(colour>83)&(tree.query(lens)[0]>416)&(level>-135)&(level<135))
        if not np.any(viable):raise ValueError((x,y,'no support'))
        flank=sample(land['z'],xy+vector(face+np.pi/2)*208)-sample(land['z'],xy-vector(face+np.pi/2)*208)
        score=grade+abs(flank)*.63+abs(level+28)*.105+abs(np.linalg.norm(delta,axis=1)-815)*.032
        i=np.argmin(np.where(viable,score,np.inf))
        pos=xy[i].astype(int)
        yaw=round(math.degrees(face[i]))
        pin=seen[region]
        seen[region]+=1
        rows.append((region,pin,*pos,yaw,z[i],grade[i],nearest[i],road[i]))
    return rows

def record(rows,check):
    file=ROOT/'Source/PromptsNight/NightDrifts.inl'
    code=['// Tools/Art/finds.py fits these anchors to the painted terrain.']
    views=[]
    for r,v,x,y,yaw,z,slope,near,road in rows:
        assert near>840 and road>850 and slope<52
        code.append(f'    {{{r},{v},{x},{y},{yaw}}},')
        rad=math.radians(yaw)
        views.append(f'Find{r}_{v},{x+870*math.cos(rad):.1f},{y+870*math.sin(rad):.1f},{z+239:.1f},-8.5,{yaw+180},62,water')
    data='\n'.join(code)+'\n'
    if check:
        assert file.read_text()==data, 'Siting has changed. Review the roadside scenes before accepting.'
    else:file.write_text(data)
    staging=ROOT/'Saved/Views'
    staging.mkdir(exist_ok=True,parents=True)
    (staging/'finds.csv').write_text('\n'.join(views)+'\n')
    print('Fits',len(rows),'max fall %.1f cm'%max(p[6] for p in rows),'min trunk %.1f m'%(min(p[7] for p in rows)*.01))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    record(place(),**vars(parser.parse_args()))
