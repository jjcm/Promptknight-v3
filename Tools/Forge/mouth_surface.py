"""Open the photographed lip crease on a continuous, weighted muzzle.

Operate on a private copy of the post-stitch surface. Split along the
actual texture line by interpolating the original triangles in 3D. Retain
both sides of UV seams and cut only a single connected front sheet.
"""
import numpy as np
import cv2
from scipy import ndimage as ndi
from scipy.spatial.transform import Rotation
import mouth_read
from muscles import smooth

ATTRS=('v','n','tan','uv','joints','weights','bind_vital')


class Unavailable(ValueError):
    pass


def need(ok,reason):
    if not ok:raise Unavailable(reason)


class Mouth:
    def __init__(self,a,photo):
        self.actor=a
        self.view=photo
        self.mesh={k:v.copy() for k,v in a.surface().items() if k!='tex'}
        f=next(f for f in photo.features if f['name']=='mandible')
        self.W=f['box'][2]-f['box'][0]
        arc=mouth_read.line(photo.image,f['box'])
        need(arc is not None,'No reliable rest crease')
        w=self.W
        self.X=arc[:,0].mean()
        # Re-centre on the nasal groove if its two sides agree. Small
        # detector offsets otherwise leave one tooth under a cheek.
        s=np.linspace(.037,.379,38)*w
        def cost(x):
            a,b=[np.interp(x+t*s,arc[:,0],arc[:,1]) for t in (-1.,1.)]
            return np.median(abs(a-b))+.087*abs(x-self.X)
        self.X=min(self.X+w*np.linspace(-.091,.091,61),key=cost)
        self.Y=np.median(arc[:,1])
        self.seam=arc
        m=self.mesh
        xy=photo.project(m['v'])
        u=(xy[:,0]-self.X)/w
        delta=(xy[:,1]-np.interp(xy[:,0],arc[:,0],arc[:,1]))/w
        surface=(abs(u)<.375)&(abs(delta)<.144)&(m['bind_vital']>230)
        need(surface.sum()>=14,'Sparse front sheet')
        self.Z=np.quantile(xy[surface,2],.833)
        self.human=photo.tag=='human'
        self.bared=False
        if self.human:
            import human_read
            self.bared=human_read.Stage(photo,f,arc).bared
        if self.human:
            import studio
            width,height=map(int,photo.dim)
            self.depth=studio.project(a.surface(),width,height,photo.axes,photo.step,height*.5,photo.mid,flat=True)[1]/photo.step
            strip=arc[abs(arc[:,0]-self.X)<.18*w]
            at=ndi.map_coordinates(self.depth,strip[:,::-1].T,order=1)
            need(np.isfinite(at).all(),'Unobservable human lip')
            self.Z=float(np.median(at))-.054*w
        self.origin=np.array([self.X,self.Y,self.Z])
        self.profile=(arc-self.origin[:2])/self.W
        self.front=xy
        self.head=a.index['head']
        self.jaw=a.index['mandible']
        self.upper=len(a.names)
        self.tongue=self.upper+1
        self.children=['upperLip','tongue']
        if self.human:self.children.extend(['cheekR','cheekL'])
        need(self.upper+len(self.children)<=128,'Facial capacity')
        need(not set(self.children).intersection(a.names),'Lip joint already exists')
        self.old=len(m['v'])
        self.jaw_position=np.array([0.,-.129,-.811])
        self.lift_position=np.array([0.,.154,-.718])
        self.lingual_position=self.jaw_position.copy() if self.human else np.array([0.,.089,-.62])
        self.pivots=[self.lift_position,self.lingual_position]
        if self.human:
            self.pivots.extend([[side*.382,-.134,-1.095] for side in [-1.,1.]])
        self.split()

    def world(self,relative):
        return self.view.unproject(self.origin+self.W*np.asarray(relative))

    def local(self,world):
        return (self.view.project(world)-self.origin)/self.W

    def difference(self,points):
        x,y,z=points.T
        profile=self.profile
        return y-np.interp(x,profile[:,0],profile[:,1])


    def field(self,q):
        # Transport the signed image distance along the surface itself.
        # A line through a photographed mouth can cross the same lip
        # three times. Solve a harmonic strip between the muzzle and chin.
        from scipy.sparse import coo_matrix,diags
        from scipy.sparse.linalg import spsolve
        m=self.mesh
        v=m['v']
        x,y,z=q.T
        front=(abs(x)<.974)&(abs(y)<.511)&(z>-.738)&(z<.639)
        tri=m['f']
        faces=tri[front[tri].all(1)]
        ids=np.unique(faces)
        need(len(ids)>21,'Sparse jaw')
        coord,first,indices=np.unique(v[ids].round(4),axis=0,return_index=True,return_inverse=True)
        item=np.zeros(len(v),int);item[ids]=indices.ravel()
        t=item[faces]
        i,j=np.unique(np.sort(np.column_stack([t.ravel(),np.roll(t,-1,axis=1).ravel()])),axis=0).T
        length=np.maximum(.011,np.linalg.norm(q[ids[first[i]]]-q[ids[first[j]]],axis=1))
        weight=1./length**1.47
        graph=coo_matrix((weight,(i,j)),shape=(len(first),)*2).tocsr()
        graph=graph+graph.T
        degree=graph.sum(1).A1
        yy=self.difference(q)
        delta=yy[ids[first]]
        confidence=.022+smooth((abs(delta)-.104)/.063)*3.77
        # At an exposed tooth edge the photograph is a stronger landmark
        # than harmonic interpolation across the surrounding cheek.
        if self.bared:confidence+=1.431*smooth((.511-abs(x[ids[first]]))/.102)
        A=diags(degree*(1.+confidence))-graph
        phi=spsolve(A,degree*delta*confidence)
        yy[ids]=phi[indices.ravel()]
        return yy

    def walk(self,q):
        # Trace intersections in the welded 3D topology, while keeping
        # original indices in the render topology until interpolation.
        m=self.mesh
        x,y,z=q.T
        s=self.field(q)
        s[abs(s)<.00031]=.00031
        f=m['f']
        mask=(s[f].min(1)<0.)&(s[f].max(1)>0.)
        test=(abs(x)<.711)&(abs(y)<.313)&(z>-.472)&(z<.321)&(m['bind_vital']>=251)
        which=np.flatnonzero(mask&test[f].all(1))
        need(len(which)>5,'Insufficient front triangles')
        # Projected distances are computed from 3D endpoints. The two UV
        # islands of one cut edge must produce the same interpolated point.
        ids=np.unique(f[which])
        _,unique=np.unique(np.round(m['v'][ids],4),axis=0,return_inverse=True)
        code=dict(zip(ids,unique.ravel()))
        graph={};position={};cuts={};links={}
        for j in which:
            t=f[j]
            row={}
            for A,B in zip(t,np.roll(t,-1)):
                if s[A]*s[B]>=0.:continue
                key=tuple(sorted((code[A],code[B])))
                fraction=s[A]/(s[A]-s[B])
                pos=q[A]+fraction*(q[B]-q[A])
                position[key]=pos
                row[key]=(A,B,fraction)
            if len(row)!=2:continue
            u,v=row
            links[tuple(sorted((u,v)))]=j
            graph.setdefault(u,set()).add(v)
            graph.setdefault(v,set()).add(u)
            cuts[j]=row
        need(len(graph)>7,'No continuous edge sequence')
        start=min(graph,key=lambda k:abs(position[k][0])-.2*position[k][2])
        group={start};todo=[start]
        while todo:
            i=todo.pop()
            for j in graph[i]-group:group.add(j);todo.append(j)
        ends=[k for k in group if len(graph[k])==1]
        need(len(ends)==2 and max(len(graph[k]) for k in group)==2,'Branched crease')
        chain=[min(ends,key=lambda k:position[k][0])]
        while True:
            nodes=graph[chain[-1]]-set(chain[-2:])
            if not nodes:break
            chain.append(nodes.pop())
        line=np.array([position[k] for k in chain])
        need(line[0,0]<-.515 and line[-1,0]>.515,'Interrupted lip')
        need(len(line)>=13 and np.min(np.diff(line[:,0]))>-.036,'Insufficient lip resolution')
        need(np.percentile(abs(line[:,2]),95)<.413,'Change of depth')
        need(np.min(line[:,2])>-.425,'Hidden crease')
        rows=[(links[tuple(sorted((a,b)))],a,b) for a,b in zip(chain,chain[1:])]
        return line,chain,rows,cuts,s

    def split(self):
        m=self.mesh
        q=self.local(m['v'])
        line,chain,rows,cuts,s=self.walk(q)
        old=len(m['v'])
        fs=m['f']
        valid=np.ones(len(fs),bool)
        append=[]
        new=[];stored={};seam={}
        def add(j,key,lower):
            A,B,t=cuts[j][key]
            idx=(min(A,B),max(A,B),lower)
            if idx in stored:return stored[idx]
            z=len(new)+old
            stored[idx]=z
            seam[key,lower]=z
            new.append((A,B,t,lower))
            return z
        for j,ka,kb in rows:
            tri=fs[j]
            valid[j]=False
            for lower in (False,True):
                poly=[]
                for A in tri:
                    if (s[A]>0.)==lower:poly.append(A)
                    for key in (ka,kb):
                        if cuts[j][key][0]==A:poly.append(add(j,key,lower))
                need(len(poly) in [3,4],'Unexpected cross section')
                for k in range(1,len(poly)-1):append.append((poly[0],poly[k],poly[k+1]))
        m['f']=np.vstack([fs[valid],np.array(append,fs.dtype)])
        A,B,t,below=zip(*new)
        A=np.array(A);B=np.array(B);t=np.array(t)
        for field in ATTRS:
            src=m[field]
            out=src[A].copy()
            if field in ('v','n','tan','uv'):
                out=(1.-t[:,None])*src[A]+t[:,None]*src[B]
                if field in ('n','tan'):
                    out[:,:3]/=np.maximum(.00001,np.linalg.norm(out[:,:3],axis=1,keepdims=True))
                    if field=='tan':out[:,3]=np.where(out[:,3]<0,-1.,1.)
            elif field=='bind_vital':
                out=np.rint((1.-t)*src[A]+t*src[B])
            m[field]=np.concatenate([src,out.astype(src.dtype)])
        self.lips=np.array([[seam[k,False],seam[k,True]] for k in chain])
        self.trace=line
        self.indices=np.arange(old,len(m['v']))
        # Explicit side tags avoid accidental recrossing when the reference
        # line is curved within the edge of a triangle.
        self.side=np.r_[s>0.,below]
        self.split_faces=len(rows)

# Facial surface generation.

    def bind(self):
        m=self.mesh
        q=self.local(m['v'])
        x,y,z=q.T
        # Fade toward the corners and beneath the chin, and preserve the
        # socket rim under both eyes. Every active vertex remains critical.
        pure=m['bind_vital']==255
        power=smooth((z+.721)/.424)*smooth((y+.574)/.327)*smooth((.714-y)/.353)
        region=smooth((.719-abs(x))/.292)*power*strong_skull(m,self.head,self.jaw)
        upper=smooth((.505-abs(x))/.30)*smooth((y+.522)/.445)
        lower=smooth((.505-abs(x))/.28)*smooth((.69-y)/.355)
        # Free border of the lip, then a jaw-wide blend along its underside.
        base=smooth((abs(self.difference(q))-.011)/.28)
        lower=lower*(1.-.586*base)+.586*base
        upper=upper*(1.-.452*base)+.212*base
        old=((m['joints']==self.jaw)*m['weights']).sum(1)
        if self.human:
            # Hold the eyeball rim still. The soft part of the cheek
            # lifts and travels laterally from the nasolabial fold.
            cheek=.933*smooth((abs(x)-.14)/.321)*smooth((1.073-abs(x))/.486)
            cheek*=smooth((y+.724)/.461)*smooth((.451-y)/.352)
            cheek*=smooth((z+.741)/.359)*strong_skull(m,self.head,self.jaw)
            if self.bared:
                lift=smooth((abs(x)-.247)/.241)
                cheek*=.148+.852*lift
        else:cheek=np.zeros_like(x)
        active=pure&((region>.0001)|(old>.0001)|(cheek>.0001))
        active[self.indices]=True
        need(pure[self.indices].all(),'Lip meets a non-critical surface')
        # A cut ends with one immovable cranium vertex on either side.
        # Keep the two interpolants coincident at both stitch points.
        seal=smooth((.511-abs(x))/.09)
        if self.human:
            # The lower lip stretches with the teeth on each side.
            # Delay the loss of mandible influence toward the sides.
            lower=.36*lower+.64*smooth((.537-abs(x))/.177)*smooth((.601-y)/.295)
            if self.bared:
                base=smooth((self.difference(q)-.052)/.256)
                lower=base*.68+(1.-base)*smooth((.525-abs(x))/.168)
                upper=upper*.82+.18*smooth((.482-abs(x))/.238)*smooth((y+.31)/.195)
        power=np.where(self.side,lower,upper)*region
        power[self.indices]*=seal[self.indices]
        power[self.lips[[0,-1]].ravel()]=0.
        self.upper_weight=np.where(self.side,0.,power)
        self.lower_weight=np.where(self.side,power,0.)
        a=power[active]
        child=np.where(self.side,self.jaw,self.upper)[active]
        bones=np.column_stack([np.full(len(a),self.head),child,np.zeros((len(a),2))])
        weights=np.column_stack([1.-a,a,np.zeros((len(a),2))])
        if self.human:
            c=cheek[active]
            weights[:,:2]*=1.-c[:,None]
            weights[:,2]=c
            bones[:,2]=self.tongue+1+(x[active]>0)
        order=np.argsort(-weights,axis=1)
        m['weights'][active]=np.take_along_axis(weights,order,1)
        m['joints'][active]=np.take_along_axis(bones,order,1)

    def rig(self):
        a=self.actor
        head=a.index['head']
        a.names=list(a.names)+self.children
        a.index={name:i for i,name in enumerate(a.names)}
        a.parent=np.r_[a.parent,np.full(len(self.children),head)]
        a.p[self.jaw]=self.world(self.jaw_position)
        a.p=np.vstack([a.p,self.world(self.pivots)])
        a.rel=a.p-a.p[a.parent]
        a.rel[0]=a.p[0]

    def set_pose(self,p,aperture,tongue=0.,breath=0.,rise=0.,stretch=0.):
        a=self.actor
        axis=-self.view.axes[:,0]
        x=float(aperture)
        amp=float(np.clip(.806*x+breath*(1.-smooth(x/.149)),-.005,.448))
        lift=-min(.157,.315*x)
        rest=np.clip(amp*1.016-.122*tongue,-.002,.43)
        if self.human:
            amp=float(np.clip(.802*x+breath*(1.-smooth(x/.114)),0.,.428))
            lift=-min(.152,.442*x)
            rest=np.clip(amp*.977-.036*tongue,0.,.411)
            if self.bared:
                amp*=.91
                lift=-min(.149,.316*x)
                stretch*=.711
                rise*=.437
                rest=np.clip(amp-.047*tongue,0.,.411)
        if len(p.p)==self.upper:
            n=len(self.children)
            p.p=np.vstack([p.p,np.zeros((n,3))])
            p.r=np.concatenate([p.r,np.zeros((n,3,3))])
        for j,angle in ((self.jaw,amp),(self.upper,lift),(self.tongue,rest)):
            p.p[j]=p.p[self.head]+p.r[self.head]@a.rel[j]
            p.r[j]=p.r[self.head]@Rotation.from_rotvec(axis*angle).as_matrix()
        if self.human:
            for j,side in enumerate((-1.,1.),self.tongue+1):
                turn=self.view.axes@np.array([min(.237,rise*.879),side*min(.227,stretch*.857),0.])
                p.p[j]=p.p[self.head]+p.r[self.head]@a.rel[j]
                p.r[j]=p.r[self.head]@Rotation.from_rotvec(turn).as_matrix()
        p.idx=a.index;p.a=a
        return amp,lift

def strong_skull(m,head,jaw):
    total=(np.isin(m['joints'],[head,jaw])*m['weights']).sum(1)
    return smooth((total-.914)/.074)

class Lining:
    """The palate, tongue and teeth live inside the muzzle in 3D. They
    share the atlas, depth buffer and bone weights of the rest of the skin.
    """
    def __init__(self,mouth,rgb,material):
        self.lip=mouth
        self.m=m=mouth.mesh
        h,w=rgb.shape[:2]
        rows=min(64,(h//15//8)*8)
        self.band=rows
        need(rows>=16,'Atlas too small')
        left=np.array([[29,7,16],[130,40,54],[151,111,96],[94,32,37]])
        right=np.array([[57,21,26],[250,132,128],[255,248,228],[155,77,63]])
        i=np.arange(w)
        which=np.minimum(3,i*4//w)
        phase=np.clip((i*4./w-which-.082)/.836,0.,1.)[:,None]
        colors=np.rint(left[which]*(1.-phase)+right[which]*phase).astype('u1')
        relief=np.array([[128,128,217,0],[128,128,135,0],[128,128,116,0],[128,128,151,0]],dtype='u1')
        def strip(image,paint):
            region=cv2.resize(image,(w,h-2*rows),interpolation=cv2.INTER_AREA)
            return np.vstack([region,np.tile(paint,(2*rows,1,1))])
        m['uv'][:,1]*=1.-2*rows/h
        m['tex']=strip(rgb,colors)
        self.maps=(m['tex'],strip(material,relief[which]))
        self.height=1.-.5*rows/h
        self.start=len(m['v'])



    def views(self):
        """Orthographic depth maps in units of mouth width, at rest."""
        if hasattr(self,'coverage'):return self.coverage
        import studio
        l=self.lip;m=self.m
        points=l.local(m['v'])
        keep=(np.abs(points)<[1.51,1.5,1.53]).all(1)
        near=dict(m,v=points,f=m['f'][keep[m['f']].all(1)])
        self.coverage=[]
        for pitch in (-27.,0.,24.):
            for yaw in (-58.,-27.,0.,27.,58.):
                cam=Rotation.from_euler('yx',(yaw,pitch),degrees=True).as_matrix()
                D=studio.project(near,416,416,cam,1./261.,208,flat=True)[1]
                D[~np.isfinite(D)]=-6.
                self.coverage.append((cam,D))
        return self.coverage

    def clearance(self,points):
        shape=points.shape[:-1]
        p=points.reshape(-1,3)
        size=np.full(len(p),np.inf)
        for cam,depth in self.views():
            cx,cy,z=(p@cam).T
            u=(cx*261.+208.).astype('f')
            v=(cy*261.+208.).astype('f')
            y=ndi.map_coordinates(depth,[v,u],order=1,mode='constant',cval=-5.)
            size=np.minimum(size,y-z)
        return size.reshape(shape)

    def recess(self):
        """Re-light the inside of the lip, using closed-mouth visibility
        at 15 views. Preserve the colour and shape of the visible fur."""
        l=self.lip
        m=self.m
        q=l.local(m['v'])
        t=m['f']
        x,y,z=q.T
        rim=(abs(x)<.554)&(abs(y)<.228)&(z>-.392)&(z<.09)
        close=abs(l.difference(q))
        marked=(close<.109)|(np.arange(len(x))>=l.old)
        ids=np.flatnonzero((rim&marked)[t].all(1)&(z[t].min(1)<-.019))
        if len(ids)==0:return
        face=t[ids]
        sample=q[face]
        gap=np.maximum(self.clearance(sample).max(1),self.clearance(sample.mean(1)))
        ids=ids[gap>.012]
        face=m['f'][ids]
        if not len(ids):return
        h,w=m['tex'].shape[:2]
        tile=min(48,self.band,w//len(ids))
        need(tile>=16,'Insufficient atlas for crease')
        yy,xx=np.mgrid[:tile,:tile]
        px=(xx-3.)/(tile-7.);py=(yy-3.)/(tile-7.)
        value=np.maximum(0.,np.stack([1.-px-py,px,py],-1).reshape(-1,3))
        value/=value.sum(1,keepdims=True)
        coord=value@q[face]
        gap=self.clearance(coord)
        # The crease is closed at rest. A soft 0.5 mm margin preserves
        # grazing views without leaving a band across the open mouth.
        inside=smooth((gap-.004)/.047)
        alpha=inside[...,None]
        uv=value@m['uv'][face]
        us=np.clip((uv[:,:,0]*w).astype(int),0,w-1)
        vs=np.clip((uv[:,:,1]*h).astype(int),0,h-1)
        original,relief=self.maps
        tint=np.array([40.,12.,21.])+np.maximum(.0,1.-4.*gap)[...,None]*[28.,13.,8.]
        baked=original[vs,us]*(1.-alpha)+tint*alpha
        matte=relief[vs,us]*(1.-alpha)+[128.,128.,224.,0.]*alpha
        top=h-2*self.band
        patches=[]
        for index,key in enumerate(ids):
            a=tile*index
            original[top:top+tile,a:a+tile]=baked[index].reshape(tile,tile,3)
            relief[top:top+tile,a:a+tile]=matte[index].reshape(tile,tile,4)
            patches.append([[a+3.5,top+3.5],[a+tile-3.5,top+3.5],[a+3.5,top+tile-3.5]])
        # Split UVs only. Positions and all skinning data remain identical
        # to the existing lip at every edge, including the closing seam.
        copy=face.ravel()
        marks=len(m['v'])+np.arange(len(copy))
        m['f'][ids]=marks.reshape(-1,3)
        for k in ATTRS:m[k]=np.concatenate([m[k],m[k][copy]])
        m['uv'][marks]=np.asarray(patches).reshape(-1,2)/[w,h]
        self.start=len(m['v'])
        self.restored=len(ids)

    def add(self,points,faces,slot,value,joints,weights,normals):
        # UE source triangles are clockwise. Supply explicit normals at
        # the inside rim, where the front and back meet in the rest pose.
        m=self.m
        n=len(points)
        v=self.lip.world(points)
        needs=np.asarray(normals)@self.lip.view.axes.T
        u=np.asarray(value)*.836+.082
        uv=np.column_stack([np.broadcast_to((slot+u)/4.,(n,)),np.full(n,self.height)])
        tangent=np.eye(3)[np.argmin(abs(needs),axis=1)]
        tangent=studio_normalize(np.cross(tangent,needs))
        attrs=dict(v=v,uv=uv,n=needs,tan=np.column_stack([tangent,np.ones(n)]),
                   weights=weights,joints=joints,bind_vital=np.full(n,255))
        idx=np.array(faces,int)
        winding=np.cross(v[idx[:,1]]-v[idx[:,0]],v[idx[:,2]]-v[idx[:,0]])
        wrong=(winding*needs[idx].mean(1)).sum(1)>0
        idx[wrong]=idx[wrong,::-1]
        idx=idx[np.linalg.norm(winding,axis=1)>1.e-8]
        m['f']=np.vstack([m['f'],(idx+len(m['v'])).astype(m['f'].dtype)])
        for field,arr in attrs.items():m[field]=np.concatenate([m[field],arr.astype(m[field].dtype)])

    def bag(self):
        l=self.lip
        rim=np.r_[l.lips[:,0],l.lips[-2:0:-1,1]]
        m=self.m
        n=len(rim)
        # Equal angular spacing on the deeper rings. Sorting by horizontal
        # coordinate alone can swap two nearby corners of a UV island.
        q=l.local(m['v'][rim])
        dx=np.linalg.norm(np.diff(l.trace,axis=0),axis=1)
        t=np.r_[0.,np.cumsum(dx)/dx.sum()]
        u=np.r_[t,2.-t[-2:0:-1]]*np.pi
        inner=np.column_stack([-.296*np.cos(u),-.129*np.sin(u),np.full(n,-.391)])
        color=[];points=[];normal=[];faces=[];bones=[];weights=[]
        # Keep the contact ring welded, down to matching byte weights.
        js=m['joints'][rim];w=m['weights'][rim]
        for j,step in enumerate([0.,.286,.765,1.]):
            row=q*(1.-step)+inner*step
            row[:,2]-=.014*np.sin(np.pi*step)
            points.extend(row);color.extend([.928*(1.-step)]*n)
            normal.extend(studio_normalize(np.column_stack([np.cos(u),np.sin(u),np.full(n,.27+step)])))
            bones.extend(js);weights.extend(w)
            if j:
                for i in range(n):
                    a=(j-1)*n+i;b=(j-1)*n+(i+1)%n
                    faces.extend([[a,b,b+n],[b+n,a+n,a]])
        pivot=len(points)
        points.append([-.01,-.002,-.406]);normal.append([0.,0.,1.])
        color.append(.0);bones.append([l.head,l.jaw,0,0]);weights.append([.52,.48,0.,0.])
        faces.extend([[3*n+i,3*n+(i+1)%n,pivot] for i in range(n)])
        self.add(np.array(points),faces,0,np.array(color),np.array(bones),np.array(weights),np.array(normal))

    def solid(self,cage,slices,steps,bone,slot):
        xyz=[];shade=[];faces=[]
        for j in range(steps+1):
            t=j/steps
            for i in range(1 if j in (0,steps) else slices):
                angle=i*2.*np.pi/slices
                v,value=cage(t,np.cos(angle),np.sin(angle))
                xyz.append(v);shade.append(value)
            if j:
                for i in range(slices):
                    a=1+(j-2)*slices+i;b=1+(j-2)*slices+(i+1)%slices
                    if j==1:faces.append([0,b+slices,a+slices])
                    elif j==steps:faces.append([a,b,len(xyz)-1])
                    else:faces.extend([[a,b,a+slices],[b,b+slices,a+slices]])
        mesh=np.array(xyz)
        faces=np.array(faces)
        f=mesh[faces]
        face=np.cross(f[:,1]-f[:,0],f[:,2]-f[:,0])
        normals=np.zeros_like(mesh)
        for col in faces.T:np.add.at(normals,col,face)
        if (normals*(mesh-mesh.mean(0))).sum()<0.:normals*=-1.
        normals=studio_normalize(normals)
        n=len(mesh)
        js=np.zeros((n,4));weights=np.zeros_like(js)
        js[:,0]=bone;weights[:,0]=1.
        self.add(mesh,faces,slot,np.clip(shade,0.,1.),js,weights,normals)

    def dentition(self,teeth):
        """Arc the enamel behind the observed curvature of this face."""
        if teeth.get('visible',0)<6 or teeth.get('present',False):return
        l=self.lip
        # Each incisor is a gently rounded superellipsoid. Overlap the
        # roots slightly so only the lower edge has a fine dividing line.
        for top,joint in [(True,l.head)]:
            start=0.
            for i,width in enumerate([.099,.087,.072,.059]):
                if not top:width*=.863
                yedge=(-.012-.0021*i*i) if top else (.061+.01*i)
                for side in [-1.,1.]:
                    center=side*(start+width*.5)
                    def cage(t,x,z):
                        # Keep the contact face flatter than the root.
                        r=np.sin(np.pi*t)**.153
                        u=center+np.sign(x)*abs(x)**.566*r*(.555-.054*t**7)*width
                        arc=np.interp(u,l.trace[:,0],l.trace[:,2])
                        d=arc-(.142 if top else .175)+np.sign(z)*abs(z)**.7*.046*r
                        y=yedge+(-1. if top else 1.)*(.097 if top else .081)*(1.-t)
                        return [u,y,d],(.395 if top else .277)+.429*t-.124*i-.152*abs(x)**5
                    self.solid(cage,16,10,joint,2)
                start+=width

    def enamel(self,teeth):
        l=self.lip
        if l.human:return self.dentition(teeth)
        for k,joint in [('upper',l.upper),('lower',l.jaw)]:
            if k not in teeth:continue
            entry=teeth[k]
            size=np.clip(entry['width']*.632,.026,.055)
            h=np.clip(entry['height']*1.11,.073,.128)
            s=1. if k=='upper' else -1.
            for side in (-1.,1.):
                centre=side*np.clip(entry['position']*.871,.127,.267)
                y=np.interp(centre,l.profile[:,0],l.profile[:,1])*.43
                def cap(t,x,z):
                    a=np.sin(t*np.pi)**.55*(1.19-.767*t)
                    return [centre+x*size*a-t*t*side*.016,
                            y+s*(h*t-.023),(-.181 if s>0 else -.105)+z*size*a-.009*t*t],.679+.321*t
                self.solid(cap,13,9,joint,2)

    def tongue(self):
        if self.lip.human:
            def dorsum(t,x,y):
                r=np.sin(t*np.pi)**.557
                line=np.exp(-x*x*67.)*.009*r*max(0.,-y)
                if self.lip.bared:
                    # Let the underside disappear into the floor of the
                    # mouth through the entire jaw arc. The upper surface
                    # fades into shadow near its outer edge.
                    color=-.202+.674*t-.269*y-.253*line/.009-.286*x*x
                    rim=np.sin(t*np.pi)**.433
                    low=.137+.038*t+(.205 if y<0. else .222)*y*rim
                    return [x*rim*(.281-.062*t),low+line,
                            -.399+.338*t-.097*x*x*rim],color
                color=-.391+.681*t-.12*y-.168*line/.009
                return [x*r*(.254-.038*t),.092+.123*y*r+line+.026*t,
                        -.398+.249*t-.061*x*x*r],color
            self.solid(dorsum,34,16,self.lip.tongue,1)
            return
        def surface(t,x,z):
            r=np.sin(t*np.pi)**.616
            gap=.018*np.exp(-x*x*82.)*max(0.,z)
            shade=-.072+.834*t+.086*z-.327*gap/.018
            return [(1.-.331*t)*x*.226*r,-.257+.444*t,
                        -.391+.197*smooth((t-.164)/.641)+.07*(z*r)-gap],shade
        self.solid(surface,36,19,self.lip.tongue,1)


def studio_normalize(v):
    return v/np.maximum(1.e-13,np.linalg.norm(v,axis=1,keepdims=True))

def install(a,clips,source,report):
    if not hasattr(a,'_smiles'):return
    view,takes=a._smiles
    readings={k:record['projection']['smile'] for k,record in report.get('closeups',{}).items()
        if 'smile' in record.get('projection',{})}
    if not readings:return
    usable=[x for x in readings.values() if x['wide']>=8 and
            x['peak_aperture']>(.15 if x.get('kind')=='human' else .31)]
    if not usable:return
    best=max(usable,key=lambda x:x['wide'])
    from pack import textures
    try:
        mouth=Mouth(a,view)
        mouth.bind()
        lining=Lining(mouth,*textures(a,source))
        lining.recess()
        lining.bag()
        mark=len(mouth.mesh['v'])
        lining.enamel(best['teeth'])
        lining.tongue()
        points=mouth.local(mouth.mesh['v'][mark:])
        gap=lining.clearance(points)
        need(np.min(gap)>.003,'Closed mouth would show interior')
        need(np.isfinite(gap).all(),'Invalid mouth depth')
    except Unavailable as ex:
        return dict(enabled=False,reason=str(ex))
    # All changes up to here were made in the private surface copy.
    m=a.m=mouth.mesh
    a._ornament=lining.maps
    a._reconciled=False
    mouth.rig()
    summary={}
    for key,track in clips.items():
        poses=track['poses']
        motions=takes.get(key,{}).get('smile',np.zeros((len(poses),2)))
        samples=[]
        for p,signal in zip(poses,motions):
            opened,tongue=signal[:2]
            rise,stretch=signal[2:4] if len(signal)==6 else (0.,0.)
            jaw=p.r[mouth.head].T@p.r[mouth.jaw]
            axis=-view.axes[:,0]
            angle=Rotation.from_matrix(jaw).as_rotvec()@axis
            samples.append(mouth.set_pose(p,opened,tongue,angle*.59,rise,stretch))
        value=np.array(samples)
        summary[key]=dict(lower=round(float(np.max(np.degrees(value[:,0]))),3),
                          lift=round(float(-np.min(np.degrees(value[:,1]))),3),
                          aperture_peak=round(float(motions[:,0].max()),5))
    # Re-lighting can leave source seam vertices without a face. Compact
    # only this final delivery copy, never the fitted camera mesh.
    ids,inv=np.unique(m['f'],return_inverse=True)
    m['f']=inv.reshape(m['f'].shape).astype(m['f'].dtype)
    for k in ATTRS:m[k]=m[k][ids]
    return dict(enabled=True,split_faces=mouth.split_faces,inside_faces=getattr(lining,'restored',0),
                views=len(lining.coverage),joints=['mandible']+mouth.children,teeth=best['teeth'],
                smallest_depth_cm=round(float(gap.min()*mouth.W*view.step),5),tracks=summary)
