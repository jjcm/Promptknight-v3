"""Independent checks on shipped metres, paint continuity and camera sites.
Uses the same quantised archive that the game reads, never a generator seed.
Run .venv/bin/python Tools/Art/shoreline.py after changing the island.
"""
import argparse
from pathlib import Path
import itertools
import json
import hashlib
import struct
import re
import cv2
import numpy as np
from scipy import ndimage as nd
from skimage.graph import route_through_array
from scipy.spatial import cKDTree

ROOT=Path(__file__).resolve().parents[2]
TITLES='Tea Snow Koi Maple Dunes Wind Salt Moon'.split()
HALF=1920.0
N=1025
CELL=2*HALF/(N-1)


def atlas(file):
    with file.open('rb')as f:
        magic,n,stride,count=struct.unpack('<4sIII',f.read(16))
        assert magic==b'PNI2' and n==N and stride==18 and 10<=count<=1024
        lots=[struct.unpack('<5fii',f.read(28)) for _ in range(count)]
        land=np.fromfile(f,dtype=[('z','<i2'),('road','<u2'),('clear','<i2'),
                    ('w','u1',8),('colour','u1',4)]).reshape(n,n)
    return lots,land


def speeds():
    code=(ROOT/'Source/PromptsNight/NightRules.h').read_text()
    return [float(re.search(key+r'\s*=\s*([0-9.]+)',code).group(1))*.01 for key in ('RunSpeed','DistancePace')]


def crossings(z,walk,survey):
    # In UE walking mode bMaintainHorizontalGroundVelocity is on. Compare
    # horizontal time with the unfolded length as a conservative upper bound.
    def samples(a,b,step=.45):
        return np.rint(np.linspace(a,b,max(2,int(np.linalg.norm(b-a)/step)+1))).astype(int).T

    run,sprint=speeds()
    allpaths=[]
    for label,deg in [('W–E',0),('NW–SE',45),('N–S',90),('NE–SW',135)]:
        delta=np.array([np.sin(np.radians(deg)),np.cos(np.radians(deg))])
        cells=np.unique(np.rint((N-1)/2+np.arange(-N*.773,N*.773)[:,None]*delta).astype(int),axis=0)
        cells=cells[np.all((cells>=0)&(cells<N),axis=1)]
        cells=cells[walk[tuple(cells.T)]]
        a,b=tuple(cells[0]),tuple(cells[-1])
        # Exact walkable grid path, then line-of-sight string pulling
        # to remove any spurious distance from eight-neighbour steps.
        route,_=route_through_array(np.where(walk,1.,np.inf),a,b)
        path=np.array(route)
        pulled=[path[0]]
        i=0
        while i<len(path)-1:
            j=min(len(path)-1,i+121)
            while j>i and not np.all(walk[tuple(samples(path[i],path[j]))]):j-=1
            if j<=i:raise ValueError(f'Gap on {label} from {path[i]}')
            pulled.append(path[j])
            i=j
        long=np.vstack([np.linspace(p,q,1+int(np.linalg.norm(p-q)*4),endpoint=False)
                    for p,q in zip(pulled,pulled[1:])]+[pulled[-1][None]])
        h=nd.map_coordinates(z,long.T,order=1)
        xy=np.linalg.norm(np.diff(long,axis=0),axis=1)*CELL
        metres=float(xy.sum())
        slope=float(np.hypot(xy,np.diff(h)).sum())
        cv2.polylines(survey,[np.array(pulled)[:,::-1].astype(np.int32)],False,(240,252,243),1,lineType=cv2.LINE_AA)
        points=[[*np.round(p[::-1]*CELL-HALF,2),round(z[tuple(p)],2)]for p in pulled]
        for p in (pulled[0],pulled[-1]):cv2.circle(survey,tuple(p[::-1]),5,(40,207,255),-1,cv2.LINE_AA)
        result=dict(direction=label,horizontalM=round(metres,2),overlandM=round(slope,2),
                    runSeconds=round(metres/run,1),sprintSeconds=round(metres/sprint,1),
                    upperSeconds=round(slope/run,1))
        print(label,*list(result.values())[1:])
        allpaths.append(dict(**result,waypoints=points))
    return allpaths


def seams(land,survey,grove=None):
    w=land['w'].astype('f')
    w/=np.maximum(np.sum(w,axis=2,keepdims=True),1.)
    z=land['z']*.01
    view=[]
    records=[]
    d=nd.distance_transform_edt((z>2)&(land['clear']>80))*CELL
    area=land['z']>32
    steep=np.hypot(*np.gradient(z,CELL))
    # Detect borders by adjacent dominant region swaps, including 3-way joins.
    winner=w.argmax(2)
    whole=np.max(w,axis=2)
    delta=np.maximum(np.max(np.abs(np.diff(w,axis=0,prepend=w[:1])),axis=2),
        np.max(np.abs(np.diff(w,axis=1,prepend=w[:,:1])),axis=2))
    print('Blended %.1f%% of land. Climate change per %.2f m at p50/p95/max' % (100*np.mean(whole[area]<.95),CELL),
          np.round(np.percentile(delta[area&(whole<.95)],[50,95,100]),3))
    neighbours={}
    for dx,dy in [(1,0),(0,1)]:
        J,I=np.nonzero(area&(winner!=np.roll(winner,(dy,dx),(0,1))))
        for j,i in zip(J,I):
            if not area[j-dy,i-dx]:continue
            pair=tuple(sorted([int(winner[j,i]),int(winner[j-dy,i-dx])]))
            neighbours.setdefault(pair,[]).append((j,i))
    for a,b in sorted(neighbours):
        cells=np.array(neighbours[a,b])
        if len(cells)<3:continue
        p=tuple(cells.T)
        mix=w[:,:,b]-w[:,:,a]
        grad=np.gradient(nd.gaussian_filter(mix,4.),CELL)
        # Prefer a representative two-colour join in open country, with
        # enough dry ground on both sides to make a useful dolly shot.
        merit=(np.minimum(1,d[p]/96)*1.18+np.minimum(1.,land['road'][p]/4500)*.12-
            np.abs(w[p][:,a]-w[p][:,b])*2-steep[p]*.4-
            (1-w[p][:,a]-w[p][:,b])*2.8)
        j,i=cells[np.argmax(merit)]
        g=np.array([grad[1][j,i],grad[0][j,i]])
        g=g/max(.0001,np.linalg.norm(g))
        x,y=i*CELL-HALF,j*CELL-HALF
        name=TITLES[a]+TITLES[b]
        yaw=np.degrees(np.arctan2(g[1],g[0]))
        # Use the same triangle interpolation and normalisation as the
        # runtime even along diagonals and at the three-way joins.
        from transects import cross
        section=cross(land,dict(worldM=[x,y],yaw=round(float(yaw),1),edge=name),[a,b])
        span=section['width']
        cv2.circle(survey,(int(i),int(j)),7,(81,46,11),-1,cv2.LINE_AA)
        cv2.circle(survey,(int(i),int(j)),5,(84,188,250),1,cv2.LINE_AA)
        cv2.putText(survey,name,(int(i+10),int(j+3)),cv2.FONT_HERSHEY_SIMPLEX,.42,(55,31,18),3,cv2.LINE_AA)
        cv2.putText(survey,name,(int(i+10),int(j+3)),cv2.FONT_HERSHEY_SIMPLEX,.42,(243,250,255),1,cv2.LINE_AA)
        records.append(dict(edge=name,worldM=[x,y],yaw=round(float(yaw),1),width10to90M=span,
                            p95Step=round(float(np.percentile(delta[p],95)),4),cells=len(cells)))
        for suffix,offset,height,tilt in [('',97,152,-53),('Low',21,4.9,-9),('High',-30,421,-87)]:
            pos=np.array([x,y])-g*offset
            if suffix=='Low' and grove is not None:
                # A few metres to either side keeps the view out of nearby
                # branches without clearing vegetation or moving the join.
                grid=np.mgrid[-10:11,-23:24].reshape(2,-1).T
                candidates=pos+grid[:,0,None]*g+grid[:,1,None]*g[::-1]*[-1,1]
                line=candidates[:,None,:]+np.arange(0.,21.,2.)[None,:,None]*g
                gaps=grove.query(line)[0]
                clean=(gaps+np.linspace(0.,2.,gaps.shape[1])).min(1)
                q=(candidates+HALF).T[::-1]/CELL
                ok=(nd.map_coordinates(z,q,order=1)>1.)&(nd.map_coordinates(land['clear'],q,order=1)>120)
                merits=np.minimum(8.,clean)-.078*np.linalg.norm(grid,axis=1)-40*(~ok)
                pos=candidates[merits.argmax()]
            view.append(','.join([name+suffix]+[str(round(v,2))for v in [
                100*pos[0],100*pos[1],height*100,tilt,yaw,74]]))
    return records,view


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--file',type=Path,default=ROOT/'Content/Archipelago/Lantern.pni')
    ap.add_argument('--out',type=Path,default=ROOT/'Saved/Reach/Shore')
    ap.add_argument('--project',type=Path,default=ROOT)
    args=ap.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    lots,land=atlas(args.file)
    z=land['z']*.01
    water=z<.32
    surface=land['colour'][:,:,:3][:,:,::-1].copy()
    surface[water]=(122,84,28)
    survey=surface.copy()
    grade=np.hypot(*np.gradient(z,CELL))
    safe=(~water)&(land['clear']>=200)&(grade<.72)
    safe=nd.binary_erosion(safe,iterations=1)
    paths=crossings(z,safe,survey)
    cv2.imwrite(str(args.out/'lines.png'),survey)
    copse=args.file.with_name('Copse.pnf')
    grove=None
    if copse.exists():
        anchors=np.fromfile(copse,offset=12,dtype=[('p','<f4',2),('rest','u1',16)])
        grove=cKDTree(anchors['p']*.01)
    records,view=seams(land,surface,grove)
    cv2.imwrite(str(args.out/'joins.png'),surface)
    data=dict(source=hashlib.sha256(args.file.read_bytes()).hexdigest(),
        landKm2=round(float((~water).sum()*(CELL**2)*1.e-6),3),
        lots=len(lots),crossings=paths,transitions=records,speedMps=speeds())
    (args.out/'shore.json').write_text(json.dumps(data,indent=2,ensure_ascii=False))
    views=args.project/'Saved/Views'
    views.mkdir(parents=True,exist_ok=True)
    (views/'seams.csv').write_text('\n'.join(view)+'\n')
    print(len(records),'land joins',len(view),'shots',data['landKm2'],'sq km')
    print('widths from 10 to 90%',[q['width10to90M'] for q in records])


if __name__=='__main__':main()
