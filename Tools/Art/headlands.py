"""Survey ground for the second ring of settlements and sculpt the back country.

The island is one height surface. Place the buildings, lock their walkable
doorways and the survey lines, then build shoulders and ridges in free land.
Do not seed terrain from decoration order.
"""
import math
import cv2
import numpy as np
from scipy.spatial import cKDTree


def extend(z,road,w,shore,lines,lots,pad,grid):
    x,y,cell,uv,_=grid
    rng=np.random.default_rng(19055104)
    rack=np.vstack(lines)
    trails=cKDTree(rack)
    grade=np.hypot(*np.gradient(z,cell))
    used=np.array([(q['x'],q['y']) for q in lots])
    radial=np.array([q['radius'] for q in lots])
    districts=np.array([(q['x'],q['y']) for q in lots[:10]])
    base=len(lots)
    # Protect the first edition's approach lanes as well as its buildings.
    mask=np.ones_like(z,np.uint8)
    for p in used[10:]:
        _,i=trails.query(p)
        if np.linalg.norm(p-rack[i])<100:cv2.line(mask,uv(p),uv(rack[i]),0,2)
    distance=cv2.distanceTransform(mask,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*cell
    new=[]
    def build(region,kind,edition,flat,min_gap):
        nonlocal used,radial
        rock=kind>=50
        fort=40<=kind<48
        lo=flat+4.
        hi=132. if rock else 94. if fort else 61.
        candidates=(road>=lo)&(road<hi)&(shore>flat+43)&(z>4.25)&(w[...,region]>.64)&(grade<.32)&(distance>flat+2.)
        b,a=np.where(candidates)
        if not len(a):raise ValueError(('No approach in',region))
        i=rng.choice(len(a),min(4200,len(a)),replace=False)
        a,b=a[i],b[i]
        pts=np.column_stack((x[b,a],y[b,a]))+rng.uniform(-1.5,1.5,(len(i),2))
        nearest=trails.query(pts)
        garden=rack[nearest[1]]
        around=cKDTree(used).query(pts,k=6)
        clearance=(around[0]-radial[around[1]]).min(axis=1)-flat
        street=cKDTree(districts).query(pts)[0]
        apart=cKDTree(new).query(pts)[0] if new else np.full(len(a),700.)
        score=(np.minimum(apart,655)*.078+np.minimum(street,535)*.08+
               np.minimum(clearance,155)*.16-grade[b,a]*53-abs(nearest[0]-(lo+14.))*.37+
               19.*w[b,a,region]+rng.uniform(0.,10.,len(a)))
        if fort:score+=np.minimum(z[b,a],75)*.32
        if rock and region in (6,7):score-=np.minimum(shore[b,a],327)*.12
        # Some valleys have a narrower dry shelf. Reduce only approach
        # spacing, never the flat dimensions agreed with the building kits.
        for sep in (1.,.69,.43,.24):
            ok=(apart>min_gap*sep)&(street>(217 if fort else 140 if rock else 80)*sep)&(clearance>=13.)
            for n in np.argsort(-score):
                if not ok[n]:continue
                p,end=pts[n],garden[n]
                delta=end-p
                reach=np.linalg.norm(delta)
                along=np.clip((used-p)@delta/(delta@delta),0,1)
                if np.any(np.linalg.norm(used-p-along[:,None]*delta,axis=1)<radial+6.):continue
                r=int(math.ceil(flat/cell))
                v,u=b[n],a[n]
                if min(v,u,z.shape[0]-v,z.shape[1]-u)<r+9:continue
                window=z[v-r:v+r+1,u-r:u+r+1]
                level=float(np.median(window))
                if np.max(abs(window-level))>(13. if flat>35 else 7.7) or window.min()<1.1:continue
                lane=np.linspace(p,end,42)
                ix,iy=uv(lane).T
                route=z[iy,ix]
                if route.min()<1.8 or np.max(abs(route-level))>1.4+(reach-flat)*.25:continue
                if abs(route[-1]-level)>1.15+(reach-flat)*.21:continue
                yaw=math.atan2(delta[1],delta[0])+rng.uniform(-.079,.079)
                xx,yy=np.round(p,2)
                pad(xx,yy,kind,level,yaw,edition,flat)
                new.append((xx,yy))
                used=np.vstack((used,[xx,yy]))
                radial=np.append(radial,flat-5.)
                cv2.line(mask,uv(p),uv(end),0,2)
                return
        raise ValueError(('No safe bay',region,kind,edition,len(a)))
    for row in range(9):
        for region in (7,6,0,1,3,4,5,2):
            if row==0:build(region,40+region,0,43.,425.)
            elif row==1:build(region,50+region,0,43.,324.)
            elif row==2:build(region,50+region,1,28.,260.)
            else:
                build(region,region,int(rng.integers(1,999991)),20.,138.)
                # Preserve the lot draw order when upgrading the last three
                # residences per district to street-front businesses.
                if row>=6:lots[-1].update(kind=60+region,edition=row-6)
        distance=cv2.distanceTransform(mask,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)*cell
    print('Headlands',len(lots)-base,'new sites, 8 keeps, 16 landmarks and 48 houses')
    for q in lots[base:base+24]:
        print('  ',q['kind'],q['edition'],round(q['x']),round(q['y']),q['height'])


def relief(z,road,w,shore,lots,clearance,grid):
    x,y,cell,uv,s=grid
    rng=np.random.default_rng(27341209)
    def variation(n):
        return cv2.resize(rng.standard_normal((n,n),dtype='f'),z.shape[::-1],interpolation=cv2.INTER_CUBIC)
    # Ridge lines curve away from the cutbanks. A shallow back slope
    # gives every bluff a second way up, across the grain of the strata.
    warp=variation(32)*11.+variation(115)*2.8+variation(293)*1.05
    edges=variation(61)*1.28+variation(213)*.58
    strata=variation(19)*1.5+variation(106)*.64
    space=np.minimum.reduce((clearance-7.,road+1.,shore*.71,z*8.))
    lift=np.zeros_like(z)
    river=np.zeros_like(z)
    def face(center,angle,reach,width,high,shape):
        cx,cy=center
        r=int(math.ceil((reach+width+94)/cell))
        u,v=uv(center)
        a=np.s_[max(v-r,0):v+r+1,max(u-r,0):u+r+1]
        dx,dy=x[a]-cx,y[a]-cy
        # Local X points out from the crest. Leave the route in its lee.
        along=-math.sin(angle)*dx+math.cos(angle)*dy
        cross=math.cos(angle)*dx+math.sin(angle)*dy
        t=(along+warp[a]*.7)/reach
        bow=(.23*t*t-.11)*width
        k=(cross+warp[a]*.54+bow+width*.109*np.sin(4.2*t+shape))/width
        base=s(1.13,.52,np.sqrt(t*t+np.minimum(0.,k+.29)**2))
        toe=s(-1.72,-.165,k)*s(.94,.19,k)
        if shape==1: # linked blue cirques with a broken rock cap
            toe*=.78+.21*np.abs(np.cos(t*4.4+strata[a]*.17))
            toe+=.32*s(-.72,-.26,k)*s(.11,-.02,k)
        elif shape in (3,4): # eroded benches, broad traversable lip
            k+=.045*edges[a]
            toe=.57*toe+.51*s(-1.25,-.22,k)*s(.39,.12,k)+.2*s(-.94,-.37,k)*s(-.15,-.27,k)
        elif shape in (6,7): # lower, separated tidal ridges
            toe*=.76+.24*np.sin(5.3*t+.8*strata[a])
        else:
            toe+=s(-.53,-.18,k)*s(.27,.064,k)*.32
        line=base*toe*np.maximum(high+strata[a]*1.01+edges[a]*1.43,0.)
        lift[a]=np.maximum(lift[a],line)
        if shape in (0,1,2,4):
            river[a]=np.maximum(river[a],base*s(.32,.63,k)*s(1.21,.72,k)*np.minimum(high*.16,4.1))
    heights=[24,46,28,24,34,28,15,14]
    for lot in lots:
        if not 40<=lot['kind']<58:continue
        zone=lot['kind']%10
        angle=lot['yaw']+rng.uniform(-.34,.34)
        scale=.78 if lot['edition'] else 1. if lot['kind']>=50 else .64
        width=scale*rng.uniform(70.,122.)
        gap=lot['radius']+scale*rng.uniform(61.,123.)
        face((lot['x']-math.cos(angle)*gap,lot['y']-math.sin(angle)*gap),
             angle,width*rng.uniform(1.42,2.54),width,heights[zone]*scale,zone)
    # The forms between landmarks are deliberately offset from the roads
    # and reservations. No discontinuity at a biome boundary.
    for region in range(8):
        yy,xx=np.where((space>72.)&(w[...,region]>.61)&(lift<1.))
        spaced=[]
        for i in rng.permutation(len(xx)):
            p=np.array([x[yy[i],xx[i]],y[yy[i],xx[i]]])
            if any(np.linalg.norm(a-p)<271. for a in spaced):continue
            spaced.append(p)
            face(p,rng.uniform(0,2*math.pi),rng.uniform(98,194),rng.uniform(64,145),
                heights[region]*rng.uniform(.47,.88),region)
            if len(spaced)>=7:break
    # Impose a safe, smooth approach envelope on the added terrain. The
    # original paths, building sites, beaches and lakes retain their grade.
    h=(lift-river)*s(14.,112.,space)*s(1.5,7.5,z)
    for _ in range(5):
        grade=np.hypot(*np.gradient(z+h,cell))
        blend=.46*s(.67,1.6,cv2.GaussianBlur(grade,(0,0),1.05))
        h+=(cv2.GaussianBlur(h,(0,0),1.34)-h)*blend
    h*=s(4.,14.,space)
    print('New relief m',round(float(h.min()),2),round(float(h.max()),2),'area > 7m',round((h>7).sum()*cell*cell*.000001,3),'km²')
    z+=h
