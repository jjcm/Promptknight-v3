"""Rebuild the occluded surfaces of a verified, transparent round helmet.

The game has opaque, double-sided skins. Keep an actual opening through
the front of the visor. Loft the head cross sections and bill from their
measured outlines, at the depth of the buried facial features. All pieces
share the existing head bone, texture size and material channels.
"""
import cv2
import numpy as np

Z = np.eye(3)
FRONT = Z[[1, 2, 0]]
SIDE = Z[[2, 0, 1]]


def unit(p):
    return p/np.maximum(1.e-9,np.linalg.norm(p,axis=-1,keepdims=True))


def mix(x):
    t=np.clip(x,0.,1.)
    return t*t*(3.-2.*t)


class Assembly:
    """Append closed sections and their tangent frames to a skinned mesh."""
    def __init__(self, mesh, rgb, surface, head, floor):
        self.head=head
        self.side=len(rgb)
        rows=self.side//8
        self.base=self.side-rows
        self.next=0
        self.shapes=[]
        self.material=[]
        for data in (rgb,surface):
            new=np.zeros_like(data)
            new[:self.base]=cv2.resize(data,(self.side,self.base),interpolation=cv2.INTER_AREA)
            self.material.append(new)
        # Keep the original suit and shoulders, including their normals,
        # stitching and all four bone influences, up to the pressure ring.
        f=mesh['f']
        valid=(mesh['v'][f,2]<=floor).all(1)
        keep,ids=np.unique(f[valid],return_inverse=True)
        m={name:mesh[name][keep].copy() for name in ('v','n','tan','joints','weights','uv')}
        m['uv'][:,1]*=self.base/self.side
        m['f']=ids.reshape(-1,3)
        self.shapes.append(m)
        self.count=len(keep)

    def patch(self, color, gloss, width, height):
        # One atlas strip with padded boundaries. Reserve channels R/G
        # for tangent-space normals and B/A for roughness and metalness.
        x=self.next
        self.next+=width
        if self.next>self.side:
            raise ValueError('Visor atlas full')
        w,h=width-12,height-12
        for layer,tile in zip(self.material,(color,gloss)):
            block=np.empty((h,w,layer.shape[2]),dtype='u1')
            if np.ndim(tile)==1:
                block[:]=tile
            else:
                block[:]=cv2.resize(tile,(w,h),interpolation=cv2.INTER_AREA)
            layer[self.base:self.base+height,x:x+width]=cv2.copyMakeBorder(
                block,6,6,6,6,cv2.BORDER_REPLICATE)
        return (x+6.5,self.base+6.5,w-1,h-1)

    def paint(self, rgb, rough=176, metal=0):
        return self.patch(rgb,(128,128,rough,metal),24,24)

    def grid(self, points, coat):
        h,w,_=points.shape
        i=np.arange(w*h).reshape(h,w)
        a=i[:-1,:-1].ravel()
        faces=np.stack([a,a+w,a+1,a+1,a+w,a+w+1],1).reshape(-1,3)
        du=np.gradient(points,axis=1)
        du[:,0]=du[:,-1]=(points[:,1]-points[:,-2])*.5
        dv=np.gradient(points,axis=0)
        normal=unit(np.cross(du,dv))
        tangent=np.concatenate([unit(du),np.ones((h,w,1))],2)
        u,v,dx,dy=coat
        uv=np.stack(np.meshgrid(np.linspace(u,u+dx,w),np.linspace(v,v+dy,h)),axis=2)
        joint=np.zeros((w*h,4),dtype=np.uint8)
        joint[:,0]=self.head
        weight=np.zeros((w*h,4),dtype='f')
        weight[:,0]=1.
        self.shapes.append(dict(v=points.reshape(-1,3),n=normal.reshape(-1,3),
                                tan=tangent.reshape(-1,4),uv=uv.reshape(-1,2)/self.side,
                                f=faces+self.count,joints=joint,weights=weight))
        self.count+=h*w

    def turn(self, center, basis, profile, paint, steps=80, aspect=1.):
        ring=np.linspace(-np.pi,np.pi,steps+1)[None,:]
        r,z=np.asarray(profile).T
        xyz=np.stack([r[:,None]*np.cos(ring),r[:,None]*np.sin(ring)*aspect,
                      z[:,None]+np.zeros_like(ring)],2)
        self.grid(center+xyz@basis,paint)

    def finish(self):
        result={k:np.vstack([m[k] for m in self.shapes]) for k in self.shapes[0]}
        result['tex'],pbr=self.material
        return result,pbr


def section(d, pixel):
    widths=d.widths
    return np.interp(pixel-d.crown,np.arange(len(widths)),widths)


def head(d, shell, base, model):
    # Preserve the photograph's height, interocular distance, swept brow
    # and feather colours. The side silhouette rolls away into the helmet.
    u,v,w,h=d.bill
    eye_row=d.eyes[:,1].mean()
    zmax=(d.floor-d.crown)*d.pitch
    scale=d.pitch
    mid=shell.center[1]
    radius=section(d,eye_row)
    side=np.ptp(d.eyes[:,0])*.5
    front=np.sqrt(max(radius**2-side**2,1.))*scale
    depth=shell.sockets[:,0].mean()+.106*shell.radius-front
    # Use a smooth cap parameter near the crown so horizontal slices
    # crowd together as the radius approaches zero.
    def samples(columns,rows):
        theta=np.linspace(-np.pi,np.pi,columns)[None,:]
        phase=np.linspace(0.,np.pi*.499,rows)[:,None]
        z=base+(zmax-base)*np.sin(phase)
        py=d.floor-z/scale
        r=section(d,py)
        r*=1.-.115*mix((py-(v+.67*h))/(1.1*h))
        y=r*np.sin(theta)
        x=depth+r*np.cos(theta)*scale
        px=d.cx-y
        region=mix((np.cos(theta)-.03)/.53)
        pupil=np.zeros_like(x)
        for ex,ey,ew,eh in d.eyes:
            t=((px-ex)/(.55*ew))**2+((py-ey)/(.59*eh))**2
            # A convex cornea rolls into the brow and the lower lid.
            od=region*np.exp(-.95*t)
            x+=.195*scale*eh*(od-.32*region*np.exp(-.66*t))
            pupil=np.maximum(pupil,od)
        # Roll the nape under the rim. A straight extrusion from the eye
        # line can otherwise show an arc of plumage through the back of
        # a spherical helmet. Use the same curve for drawing and mesh.
        dy=y*scale
        dx=x-shell.center[0]
        radial=np.hypot(dx,dy)
        limit=np.sqrt(np.maximum(1.,(.93*shell.radius)**2-(z-shell.center[2])**2))
        bend=np.maximum(radial-.922*limit,0.)/(.078*limit)
        inside=np.minimum(radial,.922*limit)+.078*limit*np.tanh(bend)
        taper=inside/np.maximum(radial,.00001)
        points=np.stack([shell.center[0]+dx*taper,mid+dy*taper,np.broadcast_to(z,x.shape)],2)
        return points,px,py,region,pupil

    point,*_=samples(129,64)
    _,px,py,region,pupil=samples(1024,384)
    # Transfer the face only from the selected design. Explicitly mask
    # the bill (a separate loft), boundary highlights and the collar.
    clean=d.rgb.copy()
    # Preserve fine cheek markings right up to the outline. Only the
    # underlying orange pixels must be hidden by the new curved bill.
    patch=clean[v-4:v+h+18,u-7:u+w+7]
    warm=patch[:,:,0].astype(float)-patch[:,:,2]
    take=mix((warm-9.)/19.)
    take=cv2.GaussianBlur(cv2.dilate(take,np.ones((3,3),'u1')),(5,5),.76)[:,:,None]
    feathers=np.median(clean[v+h:v+h+10,u-15:u-5],axis=(0,1))
    patch[:]=patch+(feathers-patch)*take
    src=cv2.remap(clean,px.astype('f'),np.broadcast_to(py,px.shape).astype('f'),cv2.INTER_LINEAR)
    side_tone=np.median(clean[round(eye_row)-3:round(eye_row)+3,round(d.cx)-5:round(d.cx)+5],axis=(0,1))
    good=region*mix((py-d.crown-2)/9)*mix((v+h*1.81-py)/(.72*h))
    tone=side_tone[None,None,:]*(.82+.47*mix((v-py)/w))[:,:,None]
    face=tone+(src-tone)*good[:,:,None]
    # Dark feathers receive some skylight. Keep catchlights and eye
    # gradients distinct from the surrounding low-reflectance feathers.
    local=mix((pupil-.18)/.54)[:,:,None]
    face=face*(1.23-.23*local)+(1-local)*np.array([2.,4.,10.])
    face+=local*np.clip((face-25.)*.63,0,78)
    gloss=np.empty((*px.shape,4),'u1')
    gloss[:]=[128,128,196,1]
    gloss[:,:,2]=196-130*local[:,:,0]
    coat=model.patch(np.clip(face,0,255).astype('u1'),gloss,model.side//2,model.side//8)
    model.grid(point,coat)
    return depth+section(d,v)*scale


def bill(d, shell, x, model):
    # Fit two curved half-bills around a recessed seam. The real profile
    # projects from the feather surface and reads in three-quarter view.
    _,v,w,h=d.bill
    color=d.bright
    # Dark paired nares and a pale ridge run across the arched upper bill.
    a=np.linspace(-np.pi,np.pi,180)[None,:]
    t=np.linspace(0.,1.,88)[:,None]
    edge=np.abs(np.cos(a))
    pit=np.exp(-((edge-.34)/.073)**2-((t-.58)/.094)**2)*mix(np.sin(a)*4.)
    light=1.+.14*np.exp(-(edge/.16)**2)+.08*t-.075*edge-.67*pit
    gold=model.patch(np.clip(light[:,:,None]*color,0,255).astype('u1'),(128,128,132,0),180,88)
    lower=model.paint(.81*color,147)
    split=model.paint(.23*color,176)
    length=min(.34*shell.radius,w*d.pitch*.46)
    half=w*d.pitch*.516
    high=h*d.pitch
    c=np.array([x-length*.41,shell.center[1],(d.floor-v-h*.68)*d.pitch])
    for place,coat in [(1.,gold),(-1.,lower),(0.,split)]:
        along=np.linspace(0.,1.,14)[:,None]
        angle=np.linspace(-np.pi,np.pi,45)[None,:]
        spread=(1.-along**1.75)**.71*.997+.003
        breadth=half*spread
        y=np.cos(angle)*breadth
        wave=np.sin(angle)
        if place:
            z=np.where(wave*place>0,wave,0.061*wave)*high*(.696 if place>0 else .429)
            z=(z+place*.073*high)*spread
            if place>0:
                z*=1.-.16*np.exp(-((np.abs(np.cos(angle))-.34)/.124)**2-((along-.58)/.12)**2)
        else:
            z=wave*high*.081*spread
            y=y*.96
        z+=.026*high*np.cos(angle)**2*spread-.21*high*along**3
        reach=length*(1.42 if place>0 else 1.35 if place<0 else 1.37)
        model.grid(c+np.stack([along*reach+np.zeros_like(y),y,z],2),coat)


def shell_parts(helmet, model, floor):
    c=helmet.center
    r=helmet.radius
    frost=model.paint((219,227,235),136,28)
    snow=model.paint((246,246,241),103,20)
    rim=model.paint((99,126,157),95,136)
    shadow=model.paint((38,50,67),179,54)
    steel=model.paint((49,73,104),100,141)
    blue=model.paint((82,189,224),82,93)
    glint=model.paint((205,254,255),53,45)

    def lathe(center,basis,profile,paint,n=80):
        model.turn(center,basis,np.asarray(profile)*r,paint,n)

    # The bezel sits on the existing collar and covers the cut boundary.
    foot=c.copy()
    foot[2]=floor
    foot[0]-=.088*r
    lathe(foot,Z,[(.001,-.097),(.91,-.097),(.962,-.072),(.996,-.027),(1.034,-.009),(1.033,.044),
                  (1.025,.053),(.863,.111),(.001,.111)],frost)
    lathe(foot,Z,[(.93,.051),(1.015,.051),(1.016,.073),(.979,.112),(.836,.131),(.001,.131)],steel)
    lathe(foot,Z,[(.84,.086),(.947,.108),(.992,.153),(.993,.198),(.972,.22),
                  (.946,.221),(.877,.204),(.84,.135),(.84,.086)],snow)
    lathe(foot,Z,[(.977,.125),(.998,.142),(.998,.157),(.983,.158),(.977,.125)],blue)
    lathe(foot,Z,[(.001,.123),(.91,.117),(.89,.175),(.77,.202),(.001,.204)],shadow)
    # A solid rear hemisphere, with a hollow opening instead of an opaque
    # black disk over the eyes. The inner cap is dark to frame the subject.
    angle=np.linspace(-np.pi*.4996,.124,28)
    rear=np.column_stack([np.cos(angle),np.sin(angle)])
    lathe(c,FRONT,rear,frost)
    lathe(c,FRONT,rear[::-1]*.941,shadow)
    lathe(c,FRONT,[(.934,.068),(.991,.062),(.999,.105),(.998,.137),
                   (.974,.163),(.943,.157),(.919,.141),(.918,.105),(.934,.068)],rim)
    lathe(c,FRONT,[(.951,.152),(.986,.137),(.987,.16),(.967,.188),
                   (.938,.181),(.921,.157),(.936,.153),(.951,.152)],snow)
    lathe(c,FRONT,[(.915,.143),(.938,.167),(.937,.186),(.923,.195),
                   (.907,.179),(.904,.156),(.915,.143)],blue)
    # A narrow bowed strip over the brow outlines the clear opening from
    # the side, while the face remains fully visible through the front.
    for low,high,offset,thick,coat in ((.155,.46,.004,.012,blue),(.421,.53,.008,.007,glint)):
        angle=np.linspace(low,high,14)
        pts=np.stack([np.cos(angle),np.sin(angle)],1)
        path=np.vstack((pts*(1.+offset),pts[::-1]*(1.+offset-thick),pts[:1]*(1.+offset)))
        lathe(c,FRONT,path,coat)
    # Two flush hinge covers, each mirrored about the measured centre.
    for sign in (-1.,1.):
        axis=SIDE*np.array([sign,sign,1.])
        hinge=c+r*np.array([-.005,0.,-.088])
        def lug(z,rad,depth,color):
            lathe(hinge,axis,[(.001,z),(rad*.83,z),(rad,z+.012),(rad,z+depth*.75),
                              (rad*.91,z+depth),(.001,z+depth)],color,32)
        lug(.953,.2,.063,steel)
        lug(1.003,.17,.044,frost)
        lug(1.036,.115,.027,rim)
        lug(1.054,.078,.021,blue)
        lug(1.064,.041,.02,glint)


def build(drawing, shell, actor, rgb, pbr):
    m=actor.surface()
    floor=shell.center[2]-.866*shell.radius
    model=Assembly(m,rgb,pbr,actor.index["head"],floor)
    depth=head(drawing,shell,floor,model)
    bill(drawing,shell,depth,model)
    shell_parts(shell,model,floor)
    return model.finish()
