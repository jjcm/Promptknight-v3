"""Bake the coast, roads, building pads and continuous pigment field for Lantern Shoals.

Coordinates below are metres. The runtime file stores integer centimetres.
Every view of the island shares a single, non-tiling map of these swatches.
"""
import argparse
import json
import math
from pathlib import Path
import struct

import numpy as np
import cv2

ROOT=Path(__file__).resolve().parents[2]
HALF=1920.
N=1025
CELL=2*HALF/(N-1)
MID=(N-1)//2
TEX=4096
COLOURS=(
    ('Lantern','2f795a','94bf49','ced670','549458'),
    ('Beacon','455a82','829fc3','e3eef4','adbece'),
    ('Koi','175d57','469952','9ebb6c','ca7492'),
    ('Market','6d3239','a94a33','dd9442','cf4f2d'),
    ('Sunwash','b57b52','dd8e4c','f4d596','d77f5e'),
    ('Windward','7f802d','c6a532','efd36a','9baf52'),
    ('Saltglass','428ea2','79ced0','d5eee4','b4bdee'),
    ('Moon','393577','6461a2','aa8cba','8483ce'))
# X, Y, market-ring radius. Keep door spacing and cover sizes human-scale.
POI=((0,0,12.5),(-647,603,11.9),(-1060,-472,12.4),(-216,-1110,14.5),
     (892,-774,12.7),(1190,260,12.8),(467,1060,13.),(-423,1240,8.7),
     (-1150,295,18.2),(628,467,16.3))
NAMES=('Lantern Plaza','Beacon Hill','Koi Gardens','Night Market','Sunwash','Windward',
       'Saltglass','Moon Steps','Pearl Keep','Sun Citadel')
# A painted spline through each pass. Small branches end at coves and overlooks.
LINKS=[
    [0,(-161,221),(-482,347),1], [0,(-267,-8),(-545,-289),(-784,-257),2],
    [0,(95,-262),(-90,-541),(-61,-841),3], [0,(289,-156),(394,-433),(752,-535),4],
    [0,(403,157),(811,12),(1064,174),5], [0,(-56,317),(202,617),(164,901),6],
    [1,(-591,929),7],[1,(-960,571),8],[2,(-1198,-202),(-1079,60),8],
    [2,(-768,-671),(-680,-987),3],[3,(217,-1063),(504,-1254),4],
    [4,(1185,-513),(1141,-134),5],[5,(1031,679),(671,820),6],[6,(149,1271),(-235,1168),7],
    [1,(-260,741),(202,617),9],[0,(277,313),9],[5,(858,527),9],[6,(504,773),9],
    [8,(-792,207),(-482,347)],[(403,157),(596,-116),(394,-433)],
    [(-545,-289),(-331,-601),(-90,-541)],[(95,-262),(394,-433)],
    [(1031,679),(1174,915)],[(504,-1254),(291,-1459)],
    [2,(-1271,-603),(-1350,-887)],[8,(-1351,336),(-1520,182)],
    [1,(-1010,793),(-977,1171)], [7,(-519,1479)],
    [(-61,-841),(286,-795),(394,-433)], [(811,12),(976,-300),(1185,-513)],
    [5,(1402,184),(1466,-141)],[(164,901),(-154,934),(-591,929)]]
cv2.setNumThreads(5)
RNG=np.random.default_rng(19790631)
Y,X=np.mgrid[-MID:MID+1,-MID:MID+1].astype('f')*CELL


def rgb(hexcode):
    return np.array(list(bytes.fromhex(hexcode)),dtype='f')/255.


def s(a,b,x):
    t=np.clip((x-a)/(b-a),0.,1.)
    return t*t*(3.-2.*t)


def soften(x,sigma):
    return cv2.GaussianBlur(x,(0,0),sigma)


def noise(k,size=N):
    return cv2.resize(RNG.standard_normal((k,k),dtype=np.float32),(size,size),interpolation=cv2.INTER_CUBIC)


def uv(xy):
    return np.int32(np.rint(np.asarray(xy)/CELL+MID))


def pick(src,pos):
    x,y=uv(pos)
    return src[y,x]


def coast():
    a=np.arctan2(Y,X)
    # Odd harmonics form different headlands on opposite sides without
    # extending the north/south or east/west crossing.
    r=1688+67*np.sin(3*a-.46)+74*np.cos(5*a+1)+54*np.sin(9*a+.38)+28*np.cos(15*a-.47)
    r+=14*noise(25)+6*noise(61)+2.9*noise(131)
    shore=r-np.hypot(X,Y)
    for x,y,wide,long,depth in ((-1357,-575,157,232,282),(263,1593,230,195,286),
                (-1518,181,256,201,148),(1422,-83,161,198,194),(868,1301,178,190,256),
                (-535,-1630,199,306,233),(1434,-820,232,147,216)):
        shore-=depth*np.exp(-((X-x)/wide)**2-((Y-y)/long)**2)
    return shore


def biomes():
    # Warp the ecotones at three scales. Feather both across a ridge and
    # along the flanks. A third climate can enter before the first is gone.
    x=X+67*noise(7)+26*noise(21)+8*noise(69)+2.2*noise(159)
    y=Y+65*noise(8)+24*noise(23)+9*noise(63)+2.1*noise(151)
    influence=[]
    for i,(px,py,_) in enumerate(POI[:8]):
        d=np.hypot(x-px,y-py)*[1.28,.99,.97,.95,.95,1.,1.01,.98][i]
        influence.append(d)
    d=np.stack(influence,axis=2)
    # At exactly matched distances the contributions are equal. The compact
    # envelope has zero derivative at both ends of each transition.
    a=1.-s(0.,np.maximum(128.,235.+noise(11)*36.)[...,None],d-d.min(axis=2,keepdims=True))
    return np.ascontiguousarray(a/a.sum(axis=2,keepdims=True),dtype='f')


def roads():
    raster=np.ones((N,N),np.uint8)*255
    lines=[]
    for link in LINKS:
        p=np.asarray([POI[pt][:2]if type(pt)is int else pt for pt in link])
        nodes=np.concatenate([p[[0]],p,p[[-1]]])
        seg=[]
        for j in range(len(p)-1):
            a,b,c,d=nodes[j:j+4]
            t=np.linspace(0,1,int(np.linalg.norm(c-b)/2)+2,endpoint=False)[:,None]
            seg.append(.5*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t))
        line=np.vstack(seg+[p[[-1]]])
        cv2.polylines(raster,[uv(line)],False,0)
        lines.append(line)
    distance=cv2.distanceTransform(raster,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*CELL
    return lines,distance


def terrain(shore,w,road):
    def summit(x,y,a,b):return np.exp(-((X-x)/a)**2-((Y-y)/b)**2)
    # Hand placed massifs, kettle lakes, tea terraces and tablelands.
    broad=noise(9)*4.5+noise(23)*2.95+noise(52)*1.27
    corr=noise(15)*5.6+noise(39)*1.7
    ridges=np.abs(noise(17)+noise(46)*.34)
    soft=noise(73)*.55+noise(143)*.31+noise(287)*.087
    fold=9*np.sin(X*.014+Y*.005+noise(16)*.5)+5*np.cos(Y*.019)
    tea=29+broad+fold
    tea+=1.5*np.sin(tea*.61)*s(400,80,np.hypot(X-41,Y-98))
    # Let summits run under the neighbouring soils. Cutting a 100 m mountain
    # exactly on a pigment boundary makes a ruler-straight false escarpment.
    peaks=98*summit(-810,760,301,258)+47*summit(-500,407,203,290)
    peaks+=68*summit(-1081,280,264,310)+31*summit(-414,989,171,215)
    range1=42
    range1+=broad+corr-4*ridges
    koi=31+broad+corr*.55+26*summit(-1037,23,326,506)+23*summit(-745,-634,404,302)
    amber=22+broad*1.3+fold*.59+33*summit(-185,-932,317,255)
    desert=19+broad*.66+3.2*np.cos(.025*X+.013*Y+.27*corr)
    for x,y,h,k in ((730,-869,43,216),(1257,-454,36,161),(317,-1279,39,202),(434,-597,28,151),(1062,-907,30,173)):
        desert+=h*s(1.51,.43,np.hypot(X-x,Y-y)/k+broad*.025)
    wind=28+broad*.82+fold*.81+28*summit(949,172,263,659)+36*summit(673,511,302,313)
    salt=9+broad*.55+21*summit(703,927,360,197)+15*summit(278,1248,118,202)
    moon=7.6+broad*.5+17*summit(-403,1143,247,214)+7*summit(-93,759,201,317)
    grade=soften(w,10.)
    z=sum(a*grade[...,k] for k,a in enumerate((tea,range1,koi,amber,desert,wind,salt,moon)))
    z+=peaks*(.90+.1*grade[...,1])
    z=np.maximum(z,3.6)+soft
    # Pools have organically graded sandbanks. Keep all through-roads dry.
    for x,y,r,v in ((-1193,-321,94,62),(-925,-482,74,43),(-557,1140,87,56),
                 (-281,1315,115,52),(-191,1065,54,67),(406,1172,109,74),(596,975,69,119)):
        t=np.hypot((X-x)/r,(Y-y)/v)+.014*bounded(corr)
        cut=s(1.7,.48,t)*s(27.,81.,road)
        z=(1-cut)*z+cut*(-2.6+soft*.34)
    z=z*(1.-.025*s(20.,0.,road))
    z+=s(18.,3.,road)*(soften(z,2.1)-z)*.89
    # Cinch all shores to actual sea level and use deeper shelves offshore.
    shelf=np.clip(shore*.084,-9.,4.)+soft*.27
    z=shelf+(z-shelf)*s(19.,159.+s(9.,78.,z)*92.,shore)
    for _ in range(10):
        grad=np.hypot(*np.gradient(z))/CELL
        z+=(soften(z,2.6)-z)*s(.36,.72,soften(grad,1.8))*.83
    return z


def bounded(q):
    return np.clip(q,-15.,15.)

def sites(z,road,w,shore,lines):
    lots=[]
    used=np.zeros((N,N),np.uint8)
    centers=[]
    valid=np.ones((N,N),np.uint8)
    grad=np.hypot(*np.gradient(z))/CELL
    def pad(x,y,kind,level,yaw,edition,flat):
        ix,iy=uv((x,y))
        radius=flat+(38 if 8<=kind<18 else 27)
        k=int(np.ceil(radius/CELL))+2
        bounds=np.s_[iy-k:iy+k+1,ix-k:ix+k+1]
        dist=np.hypot(X[bounds]-x,Y[bounds]-y)
        level=round(float(level),2)
        z[bounds]+=(level-z[bounds])*(1.-s(flat, radius,dist))
        centers.append((x,y))
        lots.append(dict(x=float(x),y=float(y),height=level,kind=int(kind),radius=flat-5,
                         yaw=float(yaw),edition=int(edition)))
        cv2.circle(used,(ix,iy),int(np.ceil((flat-5)/CELL)),255,-1)
        valid[bounds][dist<radius+10]=0
    for i,(x,y,flat) in enumerate(POI):
        pad(x,y,10+i if i<8 else i,pick(z,(x,y)),math.atan2(-y,-x),i+1,flat+9.)
    # Small clusters occur at staggered intervals along the roads. There are
    # both isolated homes and villages. No radial grid of repeated houses.
    per_region=np.zeros(8,int)
    path_points=np.vstack([line[::7]for line in lines])
    candidates=[]
    for points in lines:
        for i in range(7,len(points)-8,3):
            heading=points[i+7]-points[i-7]
            direction=heading/np.linalg.norm(heading)
            for sign in (-1,1):
                offset=RNG.uniform(23.,55.)
                x,y=points[i]+sign*offset*np.array([-direction[1],direction[0]])
                if max(abs(x),abs(y))>1770:continue
                if pick(shore,(x,y))<71 or pick(road,(x,y))<19 or pick(grad,(x,y))>.245:continue
                region=pick(w,(x,y)).argmax()
                candidates.append((x,y,region,points[i]))
    order=RNG.permutation(len(candidates))
    for distance in [143,96,74,54]:
        for pos in order:
            x,y,region,target=candidates[pos]
            if per_region[region]>=11 or not pick(valid,(x,y)):continue
            if any((x-u)**2+(y-v)**2<distance**2 for u,v in centers):continue
            point=uv((x,y))
            ix,iy=point
            r=z[iy-7:iy+8,ix-7:ix+8]
            floor=pick(z,(x,y))
            if floor<3.1 or np.max(abs(r-floor))>8.4:continue
            yaw=math.atan2(target[1]-y,target[0]-x)+RNG.uniform(-.275,.275)
            pad(round(x,2),round(y,2),region,floor,yaw,RNG.integers(1,999991),20)
            per_region[region]+=1
    # Extra small camps are placed off the beaten track. Their distance field
    # also reserves space in the tree, grass and surrounding boulder pass.
    count=0
    for pts in RNG.permutation(path_points):
        start=pts+RNG.normal(size=2)*132.
        x,y=start
        if max(abs(x),abs(y))>1740 or pick(shore,start)<42 or pick(grad,start)>.25 or pick(z,start)<1.7:continue
        if pick(road,start)<16 or any((x-u)**2+(y-v)**2<131**2 for u,v in centers):continue
        pad(round(x,2),round(y,2),20+pick(w,start).argmax(),pick(z,start),
            math.atan2(pts[1]-y,pts[0]-x),RNG.integers(1,999991),13)
        count+=1
        if count==145:break
    # Fit new streets to ground and approach lanes after the original
    # homesteads have settled. Each district has a stable, independent seed.
    # Frontage is more important than radial distance from the market.
    wards=[]
    for district,(ox,oy,_) in enumerate(POI):
        rng=np.random.default_rng(0xABBA760+district)
        lanes=np.vstack([p[::3] for p in lines])
        lanes=lanes[np.hypot(lanes[:,0]-ox,lanes[:,1]-oy)<133.]
        homes=(5,4,4,6,4,5,4,4,4,3)[district]
        region=district if district<8 else 1 if district==8 else 5
        added=0
        civic=district<8
        for index in range(-int(civic),homes):
            major=index<0
            flat=23.8 if major else 20.
            # Sample both banks of several approaches. Reject dead front
            # gardens which would throw a new alley through another house.
            xy=lanes[rng.integers(len(lanes),size=620)]
            theta=rng.uniform(0,2*math.pi,len(xy))
            pts=xy+np.column_stack([np.cos(theta),np.sin(theta)])*rng.uniform(flat,flat+34.,(len(xy),1))
            roadmap=np.sum((pts[:,None,:]-lanes[None,:,:])**2,axis=2)
            ends=lanes[roadmap.argmin(axis=1)]
            gap=np.sqrt(roadmap.min(axis=1))
            dist=np.hypot(pts[:,0]-ox,pts[:,1]-oy)
            u,v=uv(pts).T
            keep=(dist>48.)&(dist<(91. if major else 133.))&(shore[v,u]>57.)
            keep&=(road[v,u]>flat-2.)&(gap<52.)&(gap>flat-1.)&(grad[v,u]<.27)&(z[v,u]>2.8)
            weights=rng.uniform(0,11,len(pts))+grad[v,u]*59.+np.abs(gap-(flat+6.))*.46
            weights+=np.abs(dist-(63. if major else rng.uniform(65.,116.)))*.4
            sites=np.array(centers)
            radii=np.array([l['radius'] for l in lots])
            for idx in np.argsort(np.where(keep,weights,np.inf)):
                if not keep[idx]:break
                p=pts[idx];end=ends[idx]
                delta=end-p
                ds=np.linalg.norm(sites-p,axis=1)
                if np.any(ds<radii+flat+10.):continue
                along=np.clip((sites-p)@delta/(delta@delta),0,1)
                if np.any(np.linalg.norm(sites-p-along[:,None]*delta,axis=1)<radii*.87+3.):continue
                x,y=np.round(p,2)
                ix,iy=uv((x,y))
                window=z[iy-7:iy+8,ix-7:ix+8]
                level=float(np.median(window))
                gap_z=np.abs(z[uv(end)[1],uv(end)[0]]-level)
                if np.max(abs(window-level))>8.2 or gap_z>1.5+(gap[idx]-flat)*.29:continue
                yaw=math.atan2(delta[1],delta[0])+rng.uniform(-.15,.15)
                pad(x,y,30+district if major else region,level,yaw,rng.integers(1,999991),flat)
                added+=1
                break
            else:
                if major:raise ValueError('missing civic plot at '+NAMES[district])
            if major and (not added or lots[-1]['kind']!=30+district):
                raise ValueError('missing civic plot at '+NAMES[district])
        wards.append(added)
    print('New town plots',wards)
    import headlands
    headlands.extend(z,road,w,shore,lines,lots,pad,(X,Y,CELL,uv,s))
    clearance=(cv2.distanceTransform(255-used,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)
               -cv2.distanceTransform(used,cv2.DIST_L2,cv2.DIST_MASK_PRECISE))*CELL
    print('Estate count',per_region.tolist(),'camps',count)
    return lots,clearance


def earthworks(z,lots):
    """Keep tested door levels exact. Relax only slopes beyond the porch."""
    locked=np.zeros_like(z,dtype=np.uint8)
    for lot in lots:
        x,y,r=lot['x'],lot['y'],lot['radius']
        i,j=uv((x,y))
        b=math.ceil((r+8)/CELL)
        grid=np.s_[j-b:j+b+1,i-b:i+b+1]
        hold=np.hypot(X[grid]-x,Y[grid]-y)<=r+4.9
        locked[grid][hold]=255
        z[grid][hold]=lot['height']
    dist=cv2.distanceTransform(255-locked,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*CELL
    # The outer banks settle around neighbouring contours independently of
    # the circular reservation. Preserve terraces, surf and cliff faces.
    mask=(1.-s(18.,57.,dist))*(dist>0)*s(-.3,2.,z)
    for k in range(15):
        slope=np.hypot(*np.gradient(z,CELL))
        move=.9*mask*(.14+.86*s(.18,.55,soften(slope,1.35)))
        z+=move*(soften(z,1.63)-z)


def footpaths(lots,lines,road):
    """Curved spurs off the trunk network. Remote foragers leave a faint trace."""
    rng=np.random.default_rng(63590)
    links=[]
    # Keep the early road survey for erosion and siting, then trim the
    # painter and the playable road distance field at the dry high tide line.
    for i,line in enumerate(lines):
        if np.allclose(line[-1],(-519,1479)):
            lines[i]=line[line[:,1]<1442.]
    main=np.ones_like(road,dtype=np.uint8)
    for line in lines:cv2.polylines(main,[uv(line)],False,0)
    road[:]=cv2.distanceTransform(main,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*CELL
    rack=np.vstack(lines)
    # Sample the centre line between height nodes too. A diagonal on a
    # whole-cell grid can miss a connection when a player crosses the saddle.
    fine=4
    raster=np.ones((fine*(N-1)+1,)*2,dtype=np.uint8)
    t=np.linspace(0,1,64)[:,None]
    for lot in lots:
        if 8<=lot['kind']<18:continue
        camp=20<=lot['kind']<28
        civic=30<=lot['kind']<38
        a=np.array([lot['x'],lot['y']])
        aim=lot['yaw']
        n=np.array([math.cos(aim),math.sin(aim)])
        # An approach starts outside the sill, never beneath the walls.
        front=(31. if 40<=lot['kind']<48 else lot['radius']*.84 if 50<=lot['kind']<58
               else 13. if 60<=lot['kind']<68 else 6.5 if camp else 16.8 if civic else 10.1)
        a=a+n*front
        elbow=a+n*(5. if camp else 7.3)
        roadEnd=rack[np.argmin(np.sum((rack-elbow)**2,axis=1))]
        delta=roadEnd-a
        gap=np.linalg.norm(delta)
        if camp and (gap>74 or rng.random()>.41 or np.dot(n,delta)<0):continue
        side=delta[::-1]*[-1,1]
        bend=a+.66*delta+side*rng.uniform(-.24,.24)
        reach=(1-t)**3*a+3*(1.-t)**2*t*elbow+3*(1.-t)*t**2*bend+t**3*roadEnd
        links.append((reach,camp))
        cv2.polylines(raster,[np.rint((reach/CELL+MID)*fine).astype('i')],False,0)
    narrow=cv2.distanceTransform(raster,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)[::fine,::fine]*(CELL/fine)
    # The narrower approach includes an extra metre for interpolation.
    np.minimum(road,narrow+1.18,out=road)
    return links


def ground(z,w):
    macro=noise(29)*.46+noise(73)*.27+noise(16)*.58
    value=macro+noise(133)*.145+noise(258)*.09+noise(426)*.046
    accent=noise(47)*.6+noise(143)*.36+noise(331)*.18
    crumb=noise(187)*.054
    drift=noise(51)*.29+noise(251)*.16
    # paint() reads the shared stream next. Those twelve fields stay in their
    # original order, and all the brushwork below draws from its own seed.
    own=np.random.default_rng(0x5f3c1d9)
    def grain(k):
        return cv2.resize(own.standard_normal((k,k),dtype=np.float32),(N,N),interpolation=cv2.INTER_CUBIC)
    Yg,Xg=np.gradient(z,CELL)
    slope=np.hypot(Xg,Yg)
    land=np.maximum(z,0.)
    rise=np.tanh((land-soften(land,22.))/5.)
    # Slopes steer the brush. A wandering sea wind takes over on the flats.
    turn=.43+.62*grain(10)+.34*grain(31)
    wind=np.cos(turn),np.sin(turn)
    fy,fx=np.gradient(soften(z,5.),CELL)
    pitch=np.maximum(np.hypot(fx,fy),1e-6)
    lead=s(.02,.10,pitch)
    def heading(u,v):
        side=np.where(u*wind[0]+v*wind[1]<0.,-1.,1.).astype('f')/pitch
        u=wind[0]+(u*side-wind[0])*lead
        v=wind[1]+(v*side-wind[1])*lead
        size=np.maximum(np.hypot(u,v),1e-6)
        return u/size,v/size
    row,col=np.mgrid[:N,:N].astype('f')
    def sweep(pigment,way,reach):
        # Drag a loaded brush both ways along the heading. Every stroke bends
        # with the ground and runs dry at either end.
        total=pigment.copy()
        for stride in (-1.5,1.5):
            x,y=col.copy(),row.copy()
            u,v=way
            for k in range(1,reach+1):
                a,b=[cv2.remap(q,x,y,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)for q in way]
                side=np.where(a*u+b*v<0.,-1.,1.).astype('f')
                u,v=a*side,b*side
                x+=stride*u
                y+=stride*v
                total+=(1.-(k/(reach+1.))**2)*cv2.remap(pigment,x,y,cv2.INTER_LINEAR,
                                                       borderMode=cv2.BORDER_REFLECT_101)
        total-=total.mean()
        return np.clip(total/total.std(),-2.4,2.4)
    contour,fall=heading(-fy,fx),heading(fx,fy)
    ey,ex=np.gradient(grain(24)+.4*grain(57))
    curl=np.maximum(np.hypot(ex,ey),1e-6)
    # One hand for each country, in the order of COLOURS.
    strokes=(sweep(grain(384),contour,10),            # clipped tea
             sweep(grain(240),fall,9),                # snow chutes
             sweep(grain(250),(-ey/curl,ex/curl),8),  # drifts of petals
             sweep(grain(330),fall,6),                # leaf fall
             sweep(grain(200),(-wind[1],wind[0]),9),  # dune crests
             sweep(grain(410),wind,12),               # combed hay
             sweep(grain(78),contour,8),              # brine threads
             sweep(grain(220),contour,8))             # marsh folds
    # Vary pressure across each slope. A continuous set of high contrast
    # loops reads like contour lines during the drop. Leave broader quiet
    # clearings, let a little local grain interrupt the long runs of pigment.
    wash=np.random.default_rng(0xa13719)
    def stain(k):
        return cv2.resize(wash.standard_normal((k,k),dtype=np.float32),(N,N),interpolation=cv2.INTER_CUBIC)
    pressure=.28+.45*s(-.8,1.6,.64*stain(33)+.31*stain(68)+.25*stain(110))
    strokes=tuple(mark*pressure+stain(93+17*i)*.21 if i!=6 else .74*mark+.25*stain(61)
                  for i,mark in enumerate(strokes))
    # Where climates meet, the strokes of each reach into the other. Only the
    # pigment moves, and it keeps to the survey around every settlement.
    calm=np.ones_like(z)
    for x,y,ring in POI:
        calm=np.minimum(calm,s(ring+45.,ring+230.,np.hypot(X-x,Y-y)))
    share=w*np.exp(.54*calm[...,None]*np.clip(np.stack(strokes,axis=2),-1.6,1.6))
    share/=share.sum(axis=2,keepdims=True)
    # Two shadows of unlike hue mix to soot, so both sides lighten at a border.
    value+=.45*(1.-s(.5,.94,w.max(axis=2)))
    rgbfield=np.zeros((N,N,3),'f')
    for i,(_,lo,mid,hi,bloom) in enumerate(COLOURS):
        mark=strokes[i]
        if i==0:
            # Dark clipped rows follow each terrace, with sun on the treads.
            t=value*.7+mark*.36+rise*.28
            high=s(.07,1.48,t)*.9
            flowers=s(.5,1.9,accent*.5-mark)*.46
        elif i==1:
            # Chutes carry the snow down the fall line into blue shade.
            t=value*.6+mark*.42+rise*.35
            high=np.maximum(s(.07,1.48,t)*.93,s(53.,78.,z+9.*t))*s(.71,.41,slope)
            flowers=s(.45,1.9,accent*.4-mark)*.34
        elif i==2:
            # Petals drift in curls and settle in the hollows.
            t=value*.72+mark*.3+rise*.34
            high=s(.15,1.6,t)*.8
            flowers=s(.3,1.9,accent*.75+mark*.62-rise*.3)*.66
        elif i==3:
            # Copper leaves lie where they blew, over vermilion and wine.
            t=value*.62+mark*.24+rise*.32
            high=s(.35,1.9,mark+accent*.55-rise*.35)*.6
            flowers=s(-.3,1.5,accent*.9-mark*.3)*.5
        elif i==4:
            # Pale crests, each with a shaded slip face. Beds of uneven depth
            # show only where a tableland breaks away.
            upwind=cv2.remap(mark,col-3.*wind[0],row-3.*wind[1],cv2.INTER_LINEAR,borderMode=cv2.BORDER_REFLECT_101)
            beds=np.interp(z+2.4*macro,np.cumsum(own.uniform(1.1,5.6,64)),own.uniform(-1.,1.,64)).astype('f')
            t=value*.6+mark*.26+(mark-upwind)*.34+rise*.2+beds*s(.1,.3,slope)*.34
            high=s(.1,1.4,t)*.86
            flowers=s(.6,1.9,accent*.8-mark*.5)*.42
        elif i==5:
            # The wind combs long swaths of hay. Green keeps to the hollows.
            t=value*.52+mark*.46+rise*.2
            high=s(-.1,1.62,t)*.9
            flowers=s(.25,1.8,accent*.8-mark*.4-rise*.45)*.6
        elif i==6:
            # Brine threads the crust and pinches out between pale plates.
            vein=np.abs(mark)
            brine=s(1.,.3,vein/(.18+.2*s(-.7,.9,accent)))*s(-.9,.1,accent)
            t=value*.74+rise*.2-brine*.5
            high=np.maximum(s(.07,1.48,t)*.93,.84*s(6.,21.,z+t*4.))*(1.-.72*brine)
            flowers=s(.55,1.9,accent*.7+vein*.6)*.5
        else:
            # Wet folds stay indigo and mauve heath stands out of them.
            t=value*.66+mark*.36+rise*.4
            high=s(.15,1.6,t)*.84
            flowers=s(.1,1.9,accent*.75+mark*.55)*.62
        base=rgb(lo)+(rgb(mid)-rgb(lo))*s(-1.94,.09,t)[...,None]
        base+=(rgb(hi)-base)*high[...,None]
        base+=(rgb(bloom)-base)*flowers[...,None]
        rgbfield+=base*share[...,i,None]
    # Broken colour. A warm and a cool of one value keep a calm field alive.
    warm=(grain(34)*.6+grain(90)*.4)[...,None]
    rgbfield*=1.+warm*np.array([.026,0.,-.034],'f')
    along=1.+.05*strokes[0][...,None]
    bare=s(.29,.65,slope+crumb)[...,None]
    rock=share@np.stack([rgb(k)for k in ('747d68','64627a','66786f','8a6560','c59472','9a8656','8a9fb2','5d5884')])
    rgbfield+=(rock*along-rgbfield)*bare
    # Headlands pinch the strand and coves widen it, but never at the water.
    # No swash lays sand around a pool, so there the turf often reaches it.
    water=(z<=0.).astype(np.uint8)
    sea=cv2.connectedComponents(water)[1]
    surf=cv2.distanceTransform((sea!=sea[0,0]).astype(np.uint8),cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*CELL
    edge=cv2.distanceTransform(1-water,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*CELL
    inland=s(60.,150.,surf)
    # Land within 90 m, less what a straight coast has at the same distance.
    cove=(soften((1-water).astype('f'),24.)-.5-edge*.0044)*(1.-inland)
    bank=np.clip(grain(21)*.55+grain(48)*.4+strokes[1]*.24-cove*3.2,-1.15,1.15)*s(100.,50.,edge)
    beach=s(4.15,.55,z+drift+bank*s(.2,2.1,z))
    beach*=1.-.8*inland*s(-.35,.8,grain(62)+.5*strokes[7])
    sand=share@np.stack([rgb(k)for k in ('e4bd84','bccbce','dbb58b','d8a877','eec88f','e7c67f','b4d8dc','d4b3a2')])
    sand*=along*(1.-.14*inland[...,None])
    rgbfield+=(sand-rgbfield)*beach[...,None]
    # Broad occlusion from landforms, sunward banks and valley colour.
    occ=np.clip((z-soften(z,3.1))*.052+(z-soften(z,15.))*.008,-.19,.051)
    light=np.clip(1.+(Xg*.11-Yg*.12)+occ,.77,1.13)
    rgbfield*=light[...,None]
    return np.clip(rgbfield,.02,.995)


def full(plane):
    # pixel centres of a texel-centred image across [-Half, Half]
    u=(np.arange(TEX,dtype='f')+.5)*(N-1)/TEX
    xx,yy=np.meshgrid(u,u)
    return cv2.remap(plane,xx,yy,cv2.INTER_CUBIC,borderMode=cv2.BORDER_REFLECT_101)


def approaches():
    """Common main gate and the procession of shorter side paths at each fort."""
    rows=ROOT/'Source/PromptsNight/NightApproaches.inl'
    result=[(0,10,0,42,0,4.6,0)]
    for line in rows.read_text().splitlines():
        if not line.startswith('{'):continue
        row=tuple(map(float,line.strip('{}, ').split(',')))
        assert len(row)==7 and 40<=row[0]<48 and row[5]>0
        result.append(row)
    return result

def court(k,u,v,paths):
    worn=np.zeros_like(u)
    for kind,x,y,tx,ty,width,bend in paths:
        if kind and kind!=k:continue
        dx,dy=tx-x,ty-y
        t=np.clip(((u-x)*dx+(v-y)*dy)/(dx*dx+dy*dy),0.,1.)
        arc=4.*bend*t*(1.-t)/math.hypot(dx,dy)
        d=np.hypot(u-x-t*dx+dy*arc,v-y-t*dy-dx*arc)
        groove=s(1.38,.38,d/(width*(1.19-.32*t)))
        np.maximum(worn,groove*(.87 if kind else .97),out=worn)
    return worn

def paint(low,z,lines,w,lots,links):
    im=full(low)
    # Continuous strokes, broken margins and narrow verge. The warp in
    # asphalt and grass edges is in world metres, never in tiled UVs.
    px=TEX/(2*HALF)
    axis=(np.arange(TEX,dtype='f')+.5)/px-HALF
    # Measure to the centre line itself. A rasterised line steps sideways by
    # whole texels, which notches both verges at a regular pitch. Road and rim
    # end within 12 m, so the rest of the plane only has to be far away.
    dist=np.full((TEX,TEX),99.,'f')
    for line in lines:
        for a,b in zip(line[:-1],line[1:]):
            x0,y0=np.int32((np.minimum(a,b)+HALF-13.)*px)
            x1,y1=np.int32((np.maximum(a,b)+HALF+13.)*px)
            x,y=axis[x0:x1]-a[0],axis[y0:y1,None]-a[1]
            u,v=b-a
            t=np.clip((x*u+y*v)/max(u*u+v*v,1e-9),0.,1.)
            near=dist[y0:y1,x0:x1]
            np.minimum(near,np.hypot(x-t*u,y-t*v),out=near)
    short=np.ones((TEX,TEX),np.uint8)
    for reach,camp in links:
        cv2.polylines(short,[np.rint((reach+HALF)*px-.5).astype('i')],False,0,
                      thickness=1 if camp else 2)
    # Find the road ends that meet neither a town nor another road. Asking for
    # 110 m clear of both keeps every junction beyond the reach of the taper.
    # Where a doorstep path turns off close to the end, the road dwindles to a
    # footpath as far as that turning and does not leave it adrift.
    hubs=[(lot['x'],lot['y'])for lot in lots if 8<=lot['kind']<18]
    turnings=np.array([reach[-1]for reach,_ in links])
    ends=[]
    for i,line in enumerate(lines):
        others=np.vstack(lines[:i]+lines[i+1:]+[hubs])
        for run in (line,line[::-1]):
            if np.hypot(*(others-run[0]).T).min()<110.:continue
            tip=np.hypot(*(turnings-run[0]).T).min()
            if tip<36.:
                away=np.hypot(*(run-run[0]).T)
                trace=run[(away>tip-.1)&(away<tip+62.)]
                cv2.polylines(short,[np.rint((trace+HALF)*px-.5).astype('i')],False,0,thickness=2)
            else:tip=0.
            way=run[min(24,len(run)-1)]-run[0]
            ends.append((run[0],way/np.hypot(*way),tip))
    print('Worn road ends',np.rint([(*end,tip)for end,_,tip in ends]).astype(int).tolist())
    foot=cv2.distanceTransform(short,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)/px
    rng=np.random.default_rng(390110)
    # Paint a broken yard, threshold and wear under the eaves of each
    # building. Separate strokes under supplies and the central camp lane.
    gates=approaches()
    yard=np.zeros_like(dist)
    for lot in lots:
        k=lot['kind']
        x=int((lot['x']+HALF)*px);y=int((lot['y']+HALF)*px)
        if 50<=k<58:continue
        town=8<=k<18 or 30<=k<38 or 40<=k<48
        camp=20<=k<28
        r=lot['radius']*.86 if town else 4.9 if camp else 11.5 if 60<=k<68 else 8.4
        a=lot['yaw']
        p=math.ceil((2*r+8)*px)
        j,i=np.mgrid[-p:p,-p:p].astype('f')/px
        u=i*math.cos(a)+j*math.sin(a)
        v=j*math.cos(a)-i*math.sin(a)
        level=yard[y-p:y+p,x-p:x+p]
        for b in range(6 if town else 5 if camp else 4):
            if b:
                cx,cy=rng.uniform(-r*.81,r*.95,2)
                sx,sy=rng.uniform(.20,.78,2)*r
                alpha=rng.uniform(.38,.94)
            else:
                cx=cy=0.
                sx,sy=(1.06*r,.38*r)if camp else (r,.88*r)
                alpha=.72 if camp else .93
            oval=np.hypot((u-cx)/sx,(v-cy)/sy)
            pigment=s(1.33,.56,oval)*alpha
            if 40<=k<48:
                # Trodden where people pass, colonised where they do not.
                # Keep the skew and scuffs of the original broken oval.
                if not b:
                    pigment*=1.-.86*s(.42,.92,oval)
                    np.maximum(pigment,court(k,u,v,gates),out=pigment)
                else:
                    pigment*=.36
            np.maximum(level,pigment,out=level)
    bias=noise(114,TEX)*.52+noise(381,TEX)*.32+noise(1513,TEX)*.18+noise(3007,TEX)*.11
    # Lift the brush off each worn end. The stroke narrows, one verge lets go
    # before the other, and the margins break up along their own grain.
    wear=[]
    for end,way,tip in ends:
        span=rng.uniform(46.,60.)
        lean=rng.choice((-.45,.45))
        (x0,y0),(x1,y1)=np.int32((np.array([end-tip-span,end+tip+span])+HALF)*px)
        x,y=axis[x0:x1]-end[0],axis[y0:y1,None]-end[1]
        fade=np.clip((tip+span-np.hypot(x,y))/span,0.,1.)
        patch=np.s_[y0:y1,x0:x1]
        dist[patch]+=fade*(6.2*np.sqrt(fade)+lean*(x*way[1]-y*way[0])+1.2*bias[patch])
        wear.append((patch,fade))
    path=s(4.74,1.64,dist+bias)
    thin=s(2.5,.02,foot+.68*bias)*np.clip(.59-.28*bias,.28,.84)
    # Lateral scuffs, worn turns and partial recolonisation on the shoulders.
    path=np.maximum(path,np.maximum(thin,np.clip(yard*(1.+bias*.3),0.,.97)))
    path*=np.clip(.995-bias*.08-.14*noise(655,TEX)*s(.94,.39,path),.64,1.)
    # Artist's brush traces follow local contours in different directions.
    # This is a unique layer crossing material borders without a tile period.
    brush=np.zeros((TEX,TEX),'f')
    slopes=np.gradient(soften(z,3.))
    for _ in range(201000):
        i,j=RNG.integers(3,N-3,2)
        if z[j,i]<.1:continue
        a=math.atan2(-slopes[1][j,i],slopes[0][j,i])+RNG.normal()*.36
        u,v=np.int32([i*4,j*4]+RNG.uniform(-2.,2.,2))
        r=RNG.uniform(1.,9.)**1.21
        minor=max(1,int(r*RNG.uniform(.1,.53)))
        cv2.ellipse(brush,(int(u),int(v)),(round(r),minor),math.degrees(a),0,360,RNG.normal()*.045,-1)
    brush=soften(brush,.89)
    fine=brush+.018*noise(986,TEX)+.012*noise(2631,TEX)+.005*noise(3881,TEX)
    # Regional pigment persists across paths, blending both edges.
    pathseed=rgb('ddac76')+w[...,1,None]*(rgb('af9ea4')-rgb('ddac76'))
    pathseed+=w[...,6,None]*(rgb('a6bec2')-rgb('ddac76'))+w[...,7,None]*(rgb('bd93a1')-rgb('ddac76'))
    pavement=full(pathseed)
    im+=(pavement-im)*path[...,None]*.91
    from foothills import ground
    ground(im,lots,path,HALF)
    rim=s(8.,3.6,dist+bias)*(1-path)
    for patch,fade in wear:rim[patch]*=np.clip(1.-2.2*fade,0.,1.)
    light=1.+fine-.047*rim-.075*s(.36,.05,full(z))
    r=np.clip(im*light[...,None],.013,1)
    # Linear source texture. Unreal imports with SRGB off.
    lut=np.clip(((r+.055)/1.055)**2.4,0.,1.)
    return np.dstack([np.rint(lut*255).astype(np.uint8),np.rint(path*255).astype(np.uint8)])


def write_map(target,z,road,w,low,lots,clearance):
    # 18 bytes per point, no ABI-dependent floats in the sampled height map.
    rec=np.zeros((N,N),dtype=[('z','<i2'),('road','<u2'),('clear','<i2'),
                              ('climate','u1',8),('tint','u1',4)])
    rec['z']=np.clip(np.rint(z*100),-32767,32767)
    rec['road']=np.clip(np.rint(road*100),0,65535)
    rec['clear']=np.clip(np.rint(clearance*100),-32767,32767)
    rec['climate']=np.rint(255*w).astype(np.uint8)
    rec['tint'][...,:3]=np.rint(np.clip(low,0,1)*255).astype(np.uint8)
    rec['tint'][...,3]=255
    with target.open('wb')as file:
        file.write(struct.pack('<4sIII',b'PNI2',N,rec.dtype.itemsize,len(lots)))
        for p in lots:
            file.write(struct.pack('<5fii',p['x']*100,p['y']*100,p['height']*100,p['radius']*100,
                                       p['yaw'],p['kind'],p['edition']))
        rec.tofile(file)


def save(name,image):
    name.parent.mkdir(exist_ok=True,parents=True)
    if not cv2.imwrite(str(name),image):raise RuntimeError(name)


def main():
    p=argparse.ArgumentParser()
    p.add_argument('--dest',type=Path,default=ROOT/'Saved/Reach')
    p.add_argument('--publish',action='store_true')
    p.add_argument('--draft',action='store_true')
    d=p.parse_args()
    d.dest.mkdir(parents=True,exist_ok=True)
    shore=coast()
    w=biomes()
    lines,road=roads()
    z=terrain(shore,w,road)
    lots,clearance=sites(z,road,w,shore,lines)
    earthworks(z,lots)
    links=footpaths(lots,lines,road)
    import headlands
    headlands.relief(z,road,w,shore,lots,clearance,(X,Y,CELL,uv,s))
    low=ground(z,w)
    wet=z<=0
    grad=np.hypot(*np.gradient(z,CELL))
    print('Height m',z.min(),z.max(),'slope',np.percentile(grad[~wet],[50,90,99,100]))
    from shoreline import speeds
    run,sprint=speeds()
    for axis in (z[MID,:],z[:,MID]):
        coords=np.flatnonzero(axis>.35)
        crossing=(coords[-1]-coords[0])*CELL
        print('Width',crossing,'run / sprint',round(crossing/run,1),round(crossing/sprint,1))
    save(d.dest/'relief.png',np.clip(z*1.4+18.,0,255).astype('u1'))
    view=low.copy()
    view+=(rgb('ddad79')-view)*s(8.,.5,road)[...,None]
    view[wet]=rgb('297398')+(rgb('4edcca')-rgb('297398'))*s(-8.,.1,z[wet])[...,None]
    view=np.rint(np.clip(view,0.,1.)*255).astype('u1')
    for lot in lots:
        small=20<=lot['kind']<28
        color=(82,41,18)if small else (255,158,93)if lot['kind']>=60 else (255,192,36)if lot['kind']>=30 else (246,248,250)
        cv2.circle(view,uv((lot['x'],lot['y'])),2 if small else 5,color,-1,lineType=cv2.LINE_AA)
    save(d.dest/'survey.jpg',view[:,:,::-1])
    from camps import arrange,write_reports
    arrange(lots)
    write_reports(lots,d.dest)
    (d.dest/'plots.json').write_text(json.dumps(lots,indent=1))
    if d.draft:return
    canvas=paint(low,z,lines,w,lots,links)
    from woodland import plant
    write_map(d.dest/'Lantern.pni',z,road,w,low,lots,clearance)
    plant(d.dest/'Lantern.pni',d.dest,canvas)
    save(d.dest/'Palette.png',canvas[:,:,[2,1,0,3]])
    if d.publish:
        import shutil
        (ROOT/'Content/Archipelago').mkdir(parents=True,exist_ok=True)
        shutil.copyfile(d.dest/'Lantern.pni',ROOT/'Content/Archipelago/Lantern.pni')
        for k in ('Copse.pnf','Briar.pnf'):
            shutil.copyfile(d.dest/k,ROOT/'Content/Archipelago'/k)
        shutil.copyfile(d.dest/'Palette.png',ROOT/'Art/Islands/Palette.png')


if __name__=='__main__':main()
