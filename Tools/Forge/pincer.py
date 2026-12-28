"""Fit a two-handle cradle to the inward cutouts of a pair of real pincers.

Each gold end fits the gap between two opposing parts of the mesh. The
crossbar can telescope and each end turns with the filmed claw. With no
bilateral notch we keep the carapace mount and do not invent a grip.
"""
import struct
from functools import lru_cache
import numpy as np

SIDES=('R','L')


def embraces(tri):
    """Test a short tooth against the finite length of a normalized pin."""
    close=(np.abs(tri).min(1)<[1.65,1.55,1.55]).all(1)
    t=tri[close]
    if not len(t):return False
    # Check the whole contact patch, including the face interiors.
    grid=np.array([(i,j,6-i-j) for i in range(7) for j in range(7-i)])/6
    p=(grid@t).reshape(-1,3)
    p=p[np.abs(p[:,0])<=1.34]
    if not len(p):return False
    r=np.hypot(p[:,1],p[:,2])
    if r.min()<.895:return False
    return all(np.any((r<=1.08)&(p[:,2]*s>.51)) for s in (1,-1))


def pocket(a,hand,angle=0.):
    """Find two physical contacts, rolling the search around the pin axis."""
    import cv2
    sign=1. if hand=='R' else -1.
    k=a.index['claw'+hand]
    m=a.surface()
    v=m['v']
    w=(m['weights']*((m['joints']==k)|(m['joints']==k-1))).sum(1)
    local=(v-a.p[k])*[1.,sign,1.]
    if angle:
        c,s=np.cos(angle),np.sin(angle)
        rotation=np.array([[c,s],[-s,c]])
        local[:,1:]=local[:,1:]@rotation
    focus=(w>.26)&(np.abs(local[:,0])<a.h*.239)
    faces=np.asarray(m['f']).reshape(-1,3)
    chosen=faces[focus[faces].all(axis=1)]
    if len(chosen)<48:return
    # Rasterize the projected triangles, including their interiors.
    unit=a.h/384.
    mask=np.zeros((244,232),np.uint8)
    origin=np.array([142,100])
    yz=local[:,1:]/unit+origin
    project=np.rint(yz).astype(np.int32)
    for tri in project[chosen]:cv2.fillConvexPoly(mask,tri,1)
    clearance=cv2.distanceTransform(1-mask,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)
    occupied=mask.any(axis=1)
    lip=mask.argmax(1)
    lip[~occupied]=mask.shape[1]
    # Aperture to midline. A dent on the back of a wrist cannot be reached.
    entrance=np.minimum.accumulate(clearance,axis=1)
    best=shallow=None
    for z in range(34,len(mask)-38):
        for y in range(max(26,origin[0]-100),min(lip[z],origin[0]+11)):
            r=float(clearance[z,y])
            if not 7.3<=r<=25.8 or entrance[z,y]<.72*r:continue
            u=max(0,y-round(.12*r))
            lo=np.flatnonzero((lip[:z]<=u)&occupied[:z])
            hi=np.flatnonzero((lip[z:]<=u)&occupied[z:])
            if not len(lo) or not len(hi):continue
            if max(z-1-lo[-1],hi[0])>2.72*r:continue
            # Seek a round pin touching the two *opposing* sides. Avoid
            # large gaps between an elbow and a folded limb.
            sides=[]
            for d in (1,-1):
                line=np.arange(z,z+int(2.23*r)*d,d)
                line=line[(line>=0)&(line<len(mask))]
                side=line[(lip[line]<=y+int(.71*r))&occupied[line]]
                if not len(side):break
                sides.append(abs(int(side[0])-z))
            if len(sides)!=2 or min(sides)<.66*r or max(sides)>1.41*r:continue
            center=np.array([y,z])
            # Estimate insertion depth along the barrel from vertices near
            # both lips. A projection alone can line up unrelated surfaces.
            ring=focus&(np.linalg.norm(yz-center,axis=1)<1.86*r)
            bands=[local[ring&((yz[:,1]-z)*side>.5*r),0] for side in (1,-1)]
            if min(map(len,bands))<3:continue
            x1,x2=map(np.median,bands)
            if abs(x1-x2)>2.21*r*unit:continue
            # A shallow, asymmetric bite may meet the two ends of the
            # cylinder at different depths. Prefer a deep grip if one
            # exists. Otherwise require contact with actual skin on both
            # sides of the 3.05-radius pin, clear of the steel collars.
            deep=abs(x1-x2)<=1.71*r*unit
            if deep:
                limit=y-round(.51*r)
                depth=int(2.72*r)
                deep=(np.any(lip[max(0,z-depth-1):z]<=limit) and
                      np.any(lip[z:z+depth+1]<=limit))
            score=(r-.65*abs(sides[1]-sides[0])-.6*(max(sides)-r)
                   -.25*abs(x1-x2)/unit-.075*abs(y-origin[0]))
            yz_offset=center-origin
            if angle:yz_offset=yz_offset@rotation.T
            offset=np.r_[.5*(x1+x2),yz_offset*[sign,1.]*unit]
            radius=unit*(r+.76)
            if deep and not angle:
                if best is None or score>best[0]:best=(score,offset,radius)
            elif shallow is None or score>shallow[0]:
                point=(v[chosen]-a.p[k]-offset)/radius
                if angle:
                    point[:,:,1]*=sign
                    point[:,:,1:]=point[:,:,1:]@rotation
                if embraces(point):shallow=(score,offset,radius)
    if best is None:best=shallow
    if best is None:return
    return best[1:]


def grips(a):
    if a.kind!='crawler' or 'claws' not in a.aux:return
    if hasattr(a,'_grips'):return a._grips
    if 'sockets' in a.aux['claws']:
        a._grips=[(np.array(x[:3]),x[3]) for x in a.aux['claws']['sockets']]
        return a._grips
    a._grips=None
    pair=[pocket(a,s) for s in SIDES]
    if not all(pair):
        if not a.aux['claws'].get('raised'):return
        # A raised, cupped claw can open diagonally up toward the crossbar.
        # Both notches must suit the same approach. Keep the measured socket
        # in local space so the pin follows the original wrist rotation.
        for angle in np.radians(np.arange(10,76,5)):
            pair=[pocket(a,s,angle) for s in SIDES]
            if all(pair):break
        if not all(pair):return
    x=[a.at('claw'+s)+offset for (offset,r),s in zip(pair,SIDES)]
    if (x[0][1]<a.h*.096 or x[1][1]>-a.h*.096 or
        abs(x[0][2]-x[1][2])>.109*a.h or
        abs(x[0][0]-x[1][0])>.124*a.h or
        min(d[1] for d in pair)<.52*max(d[1] for d in pair)):return
    a._grips=pair
    return pair


def packet(a):
    fit=grips(a)
    if not fit:return b''
    return b'JAW1'+b''.join(struct.pack('<4f',*at,radius)for at,radius in fit)


def anchors(p):
    return np.array([p.at('claw'+s)+p.rot('claw'+s)@offset for s,(offset,r) in zip(SIDES,grips(p.a))])


def stamp(a):
    """Store both sockets once, before tension smoothing or camera training."""
    fit=grips(a)
    if not fit:return
    a.aux['claws']['sockets']=[[float(x) for x in (*at,r)] for at,r in fit]
    return a.aux['claws']['sockets']


def support(p,g=0):
    # The brass pivot extends far enough forward for the shoulder stock
    # to sit between the two hands. The whole yoke follows both arms.
    width=p.a.h
    base=anchors(p).mean(0)
    size=scale(p.a)
    extra=np.array([13.,19.,28.,30.,32.])[g]*size
    return base+p.r[0]@np.array([.091*width+extra,0.,.065*width])


def scale(a):
    return float(np.clip(min(a.size.max()/262.,a.h/119.),.69,1.02))


def lift(p,amount):
    """Raise the recorded wrists as a pair without changing the planted legs."""
    from pose import ry
    q=p.r[0]@ry(-amount)@p.r[0].T
    for s in SIDES:
        for name in ('clawBase','clawElbow'):
            key=name+s
            p.point(key,q@p.rot(key))
        p.point('claw'+s,p.rot('claw'+s))


def gimbal(p,g,turn,kick,offset):
    from clearance import adjust
    # Poses in the detection curriculum and the optical reference. The
    # gameplay arms come from the points measured on the resulting movie.
    correction=0.
    if p.a.aux['claws'].get('raised'):
        # Some sculpts arrive with the hands high over the eyes. Aim the
        # cradle in front of the face, relative to the actual bind pose.
        shoulder=np.mean([p.a.at('clawBase'+side) for side in SIDES],axis=0)
        wrist=np.mean([p.a.at('claw'+side) for side in SIDES],axis=0)
        reach=wrist-shoulder
        angle=np.arctan2(reach[2],reach[0])
        target=np.clip((p.a.aux['headZ']+.039*p.a.h-shoulder[2])/
                       max(.1,np.linalg.norm(reach[[0,2]])),.04,.49)
        correction=float(np.clip(.387+angle-np.arcsin(target),.24,.975))
    lift(p,.387-correction+.126*kick-.22*turn[0,2])
    s=scale(p.a)
    at=support(p,g)+offset-turn[:,0]*4.*kick*s
    p.mount(g,adjust(p,g,at,turn,s),turn,s)


@lru_cache(None)
def hardware():
    import arsenal
    pin=arsenal.Hull()
    pin.barrel((0,0,0),3.05,.992,arsenal.brass,sides=20)
    for sign in (-1,1):
        pin.barrel((1.41*sign,0,0),.21,1.11,arsenal.steel,sides=20)
        pin.barrel((1.54*sign,0,0),.103,.83,arsenal.strip,sides=20)
    end=pin.data()
    return [(arsenal.bracket(),'stem'),(arsenal.bracket(),'axle'),(end,'handleR'),(end,'handleL')]


def mounts(p):
    from pose import axis
    pts=anchors(p)
    center=pts.mean(0)
    end=p.weapon+p.weaponR@np.array([-.68,0.,.2])*p.weaponS
    bits=hardware()
    def rod(j,u,v,r):
        direction=v-u
        return (bits[j][0],.5*(u+v),axis(np.array([1.,0.,0.]),direction),
                np.array([np.linalg.norm(direction)+1.25,r,r]))
    pair=grips(p.a)
    rods=[rod(0,center,end,p.weaponS),rod(1,pts[0],pts[1],.78*p.weaponS)]
    for i,s in enumerate(SIDES):
        rods.append((bits[i+2][0],pts[i],p.rot('claw'+s),np.full(3,pair[i][1])))
    return rods


def references(a):
    import pose,arsenal,mallet
    for g in range(5):
        p=pose.sample(a,.03,g=g,aim=.73)
        yield p,arsenal.equip(p)
    p=mallet.setup(a)
    yield p,mallet.equipment(p)


def layout(a):
    if hasattr(a,'_camera_extent'):return a._camera_extent
    # Calibration stays centered at the pelvis axis. Budget both directions
    # for the longest sightline as well as a full forward hammer swing.
    extent=np.max(np.abs(a.surface()['v']),axis=0)
    for p,equipment in references(a):
        for part in equipment:extent=np.maximum(extent,np.max(np.abs(part['v']),axis=0))
    extent[0]=max(extent[0],p.weapon[0]+p.weaponS*85)
    extent[2]=max(extent[2],p.weapon[2]+p.weaponS*85)
    spare=84.
    ratio=max(2.*(extent[0]+extent[1])/(1280-2*spare),extent[2]/416.)
    width=int(np.clip(5*round((2.*extent[1]/ratio+spare)/5.),435,735))
    ratio=max(ratio,2.*extent[1]/(width-spare),2.*extent[0]/(1280-width-spare))
    ground=int(np.clip(360+.63*a.h/ratio,467,550))
    a._camera_extent=(width,ground,float(ratio))
    return a._camera_extent


def check_layout(a):
    width,ground,ratio=layout(a)
    for p,parts in references(a):
        v=np.vstack([a.deform(p)['v']]+[o['v'] for o in parts])/ratio
        margin=min(width*.5-np.abs(v[:,1]).max(),(1280-width)*.5-np.abs(v[:,0]).max(),
                   ground-v[:,2].max(),720.-ground+v[:,2].min())
        if not np.isfinite(v).all() or margin<27.:
            raise ValueError('The equipped silhouette leaves the two-view stage')
