"""Fit independent bind poses to reconstruction geometry. Coordinates in Unreal cm.
The graph is also the contract with the pose sampler, two-view reader, and game.
"""
from pathlib import Path
import json,sys
import numpy as np
import scipy.sparse as sp
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter1d
import cv2
import studio

SIDES=(('R',1),('L',-1))
def centre(pts,q=.04):
    if not len(pts):raise ValueError('Empty cross-section during landmark fit')
    return np.quantile(pts,[q,1-q],axis=0).mean(axis=0)
def unit(d):
    return d/max(1.e-9,np.linalg.norm(d))
def mix(a,b,t):
    return np.asarray(a)*(1-t)+np.asarray(b)*t

def orient(m,spec,concept=None):
    v=m['v'].astype(float)
    kind=spec['rig']
    v-=(v.max(0)+v.min(0))*.5
    # Turn the long axis of the feet toward the camera, or align the wings.
    ang=np.radians(spec.get('yaw',0))
    centerline=0.
    tail_center=None
    if kind=='biped' and 'yaw' not in spec:
        import compact_fit
        tail_center=compact_fit.low_tail(v,spec)
    if 'yaw' not in spec and tail_center is None:
        if kind=='serpent':
            import serpent
            ang=serpent.heading(v)
        elif kind=='crawler':
            import carapace
            ang,centerline=carapace.heading(v)
        elif kind=='quadruped':
            lo,hi=v[:,2].min(),v[:,2].max()
            paws=v[v[:,2]<lo+.140*(hi-lo),:2]
            axis=np.linalg.eigh(np.cov(paws.T))[1][:,-1]
            nose=v[v[:,2]>hi-.26*(hi-lo),:2].mean(0)
            if (nose-paws.mean(0))@axis < 0:axis=-axis
            ang=-np.arctan2(axis[1],axis[0])
        elif kind in ('biped','ray'):
            half=np.ptp(v[:,1])*.5
            tips=v[np.abs(v[:,1])>.8*half]
            if len(tips)>12 and np.any(tips[:,1]>0) and np.any(tips[:,1]<0):
                axis=centre(tips[tips[:,1]>0])-centre(tips[tips[:,1]<0])
                ang=np.arctan2(axis[0],axis[1])
    transform=np.array([[np.cos(ang),-np.sin(ang),0],[np.sin(ang),np.cos(ang),0],[0,0,1]])
    v=v@transform.T
    wing=None
    if kind=='ray' and spec.get('winged'):
        import wing_frame
        wing=wing_frame.recover(m,v,spec,concept)
        if wing:
            turn,record=wing
            transform=turn@transform
            v=v@turn.T
    bottom=v[:,2].min()
    v[:,2]-=bottom
    if kind=='radial':
        # Use the mantle to infer the bearing if the reconstruction faces sideways.
        hi=v[:,2].max()
        eye=centre(v[(v[:,2]>.35*hi)&(v[:,2]<.53*hi)],.018)
        neck=centre(v[(v[:,2]>.735*hi)],.025)
        d=eye-neck
        if 'yaw' not in spec and np.linalg.norm(d[:2])>.14*hi:
            a=-np.arctan2(d[1],d[0])
            rot=np.array([[np.cos(a),-np.sin(a),0],[np.sin(a),np.cos(a),0],[0,0,1]])
            v=v@rot.T
            transform=rot@transform
    if kind=='hover':scale=min(spec['height']/v[:,2].max(),195./np.ptp(v,axis=0).max())
    elif kind=='serpent':scale=min(spec['height']/v[:,2].max(),254./np.ptp(v[:,0]))
    elif kind=='ray':scale=spec.get('span',224)/np.ptp(v[:,1])
    elif kind in ('radial','crawler'):scale=min(spec['height']/v[:,2].max(),spec.get('span',260)/np.ptp(v[:,1]))
    else:scale=spec['height']/v[:,2].max()
    v*=scale
    h=v[:,2].max()
    mid=(v.max(0)+v.min(0))*.5
    if tail_center is not None:
        mid[:2]=tail_center*scale
    elif kind=='biped':
        ankles=v[(v[:,2]>.09*h)&(v[:,2]<.14*h)]
        mid=centre(ankles,.08)
        mid[1]=np.mean([v[:,1].min(),v[:,1].max()])*.22+mid[1]*.78
    elif kind=='crawler':
        mid[1]=centerline*scale
    elif kind=='quadruped':
        mid=centre(v[v[:,2]<.055*h],.05)
    elif kind=='radial':
        mid=centre(v[v[:,2]<.24*h],.026)*.66+centre(v[(v[:,2]>.27*h)&(v[:,2]<.37*h)])*.34
    elif kind=='ray':
        mid[0]=np.median(v[:,0])
        mid[2]=v[:,2].max()*.33
    v[:,:2]-=mid[:2]
    m['v']=v
    m['n']=m['n']@transform.T
    result=dict(scale=float(scale),rotation=transform.tolist(),offset_xy=mid[:2].tolist())
    if wing:
        result['wing_frame']=record
        # Pitch changes the floor translation as well as the basis.
        # Keep dense pigment and eye registration exactly reversible.
        result['lift_cm']=float(-bottom*scale)
    if tail_center is not None:result['low_tail']=True
    return result

class Rig:
    def __init__(self,spec,m,concept=None):
        self.spec=spec
        import standing
        # On a second crawler fit use the original double surface, before
        # stripping just one side of a projected contact patch.
        sheet=None
        if spec['rig']=='crawler' and spec.get('mirror_legs') and not Path('reference.jpg').exists():
            import pad_sheet
            sheet=pad_sheet.recover(m,spec)
        removed=standing.strip_stage(m)
        import facing
        direction=facing.choose(spec,m,concept)
        if direction and direction['turn']:spec=dict(spec,yaw=180.)
        self.conversion=orient(m,spec,concept)
        if direction:self.conversion['facing']=direction
        if removed:self.conversion['detached_stage']=removed
        if sheet:self.conversion['footprint']=sheet
        if spec['rig']=='biped':
            import groundprint,small_body
            curl=small_body.curl(m,np.ptp(m['v'][:,2]),spec)
            if curl:self.conversion['curl']=curl
            printout=groundprint.separate(m)
            if printout:self.conversion['shared_floor']=printout
        if spec['rig']=='quadruped' and spec.get('seat_pads',False):
            standing.four(m,self.conversion)
        if spec['rig']=='serpent':
            # The centreline follows the main connected volume. A missing
            # span otherwise leaves a smoothly animated but floating tail.
            if standing.separated(m['v'],m['f']):
                raise ValueError('Disconnected serpent body. Try the next sculpt.')
            import hood
            hood.align(m,self.conversion)
        if spec['rig']=='crawler':
            import carapace,chela
            if chela.requested(spec):carapace.loose_pair(m,self.conversion,spec)
        if spec['rig']=='crawler' and spec.get('mirror_legs',False):
            import carapace
            import chela
            count=int(spec.get('pairs',3))+int(chela.requested(spec))
            carapace.recover(m,count,self.conversion,chela.requested(spec))
        self.layout(m)

    def layout(self,m,*,sleeves=None):
        """Fit an already oriented mesh. A retry must not transform it twice."""
        spec=self.spec
        self.sleeves=sleeves
        self.surface=m
        self.v=m['v']
        self.size=np.ptp(self.v,0)
        self.names=[]
        self.parent=[]
        self.p={}
        self.segments={}
        self.aux={}
        self.zones={}
        self.tint={}
        self.manual=spec.get('landmarks',{})
        self.arm_plan=None
        getattr(self,spec['rig'])()
        if spec['rig']=='biped':
            import wing_arms
            self.arm_plan=wing_arms.install(self)
        self.bind=np.stack([self.p[n] for n in self.names])
        assert np.isfinite(self.bind).all() and len(self.names)<128

    def add(self,name,xyz,parent=None,zone=None,tint=None,link=True):
        if name in self.p:raise ValueError(name)
        index=len(self.names)
        self.parent.append(self.names.index(parent) if parent else -1)
        self.names.append(name)
        self.p[name]=np.array(self.manual.get(name,xyz),float)
        if zone:self.zones[name]=zone
        if tint:self.tint[name]=tint
        if link and parent and parent not in self.segments:self.segments[parent]=self.p[name]
        return self.p[name]
    def tip(self,name,xyz):
        self.segments[name]=np.array(xyz,float)

    def hover(self):
        import floatrig
        floatrig.install(self)

    def serpent(self):
        import serpent
        serpent.install(self)

    def crawler(self):
        import carapace
        carapace.install(self)
    def biped(self):
        v=self.v
        h=self.size[2]
        faces=self.surface['f']
        if self.conversion.get('low_tail'):
            import compact_fit
            v,faces=compact_fit.landmark_view(self.surface,h)
            self.aux['low_tail']=True
        x,y,z=v.T/h
        # Detect the inner seam, the arm opening and shoulder height independently
        # of total height. Mantles, helmets and hair make a fixed proportion unreliable.
        lateral=np.abs(y)
        outer=lateral.max()
        handZ=np.median(z[lateral>.9*outer])
        def band(lo,hi):return (z>lo)&(z<hi)
        widths=[]
        for a in np.arange(.18,.59,.005):
            pts=lateral[band(a-.012,a+.012)]
            if len(pts):widths.append((a,np.quantile(pts,.015)))
        crotch=next((a for a,w in widths if w<.011 and a>.26),.425)
        waist=x[band(crotch+.01,crotch+.06)&(lateral<.085)]
        outerArm=(lateral>.46*outer)&(lateral<.86*outer)&band(crotch-.035,.89)
        zy=np.polyfit(lateral[outerArm],z[outerArm],1) if outerArm.sum()>30 else [-.7,.815]
        sy=np.clip(outer*.315,.082,.14)
        shoulderZ=np.clip(np.polyval(zy,sy)+.004,max(crotch+.185,handZ+.088),.788)
        spineX=np.quantile(waist,.60) if len(waist) else 0
        # The neck rests under the head, forward of any backpack.
        hipZ=crotch+.048
        import torso,drape
        shape=torso.outline(v,h,hipZ,shoulderZ)
        sleeves=None if self.manual else drape.long_sleeves(self.spec,y,z,crotch,handZ,sy,shape,h)
        if sleeves:
            shape=None
        elif shape is None:
            import shortwing
            shape=shortwing.raised(self.spec,v,h,hipZ) or shortwing.shelf(self.spec,v,h,hipZ)
        collar=None if shape or sleeves else torso.collar(v,h,hipZ,shoulderZ)
        if shape is None and collar is None and not sleeves:
            collar=torso.oversized(v,faces,h,hipZ,shoulderZ,self.spec)
            if collar and 'stalk' in collar:
                crotch=collar['stalk']['opening']/h
                hipZ=collar['stalk']['hip']/h
        if shape is None and collar is None:
            cloth=sleeves or drape.measure(self.spec,y,z,crotch,handZ,sy)
            if cloth:
                self.aux['drape']=cloth
                shoulderZ,hipZ=cloth['shoulder'],cloth['hip']
                outerArm&=z>handZ-.112
        ceiling=.89
        if collar:
            self.aux['collar']=collar
            shoulderZ=collar['shoulder']/h
            sy=collar['socket']/h
            headline=collar['base']/h
            ceiling=headline-.017
            outerArm&=z<ceiling
        elif shape:
            if 'wing_mount' not in shape:
                import armour,shortwing
                armour.hinges(self.surface,self.spec,shape,h)
                torso.cabinet(self.spec,v,h,shape)
                shortwing.outline(self.spec,v,h,hipZ,shape)
                if not self.manual:
                    import small_body
                    shape=small_body.hanging(v,h,hipZ,shape) or shape
            if self.sleeves is not None:shape=self.sleeves
            self.aux['torso']=shape
            shoulderZ=shape['shoulder']/h
            sy=shape['socket']/h
            # Measure the joint of the dome even on a body without a visible neck.
            headline=shape['collar']/h
        else:headline=shoulderZ+.069
        face=v[(z>headline)&(z<min(.946,headline+.125))]
        headX=centre(face,.06)[0]/h
        xArm=np.median(x[outerArm]) if outerArm.any() else 0
        if shape and 'hanging' in shape:
            # A stray piece behind a cheek is not part of the face centre.
            midface=face[np.abs(face[:,0])<.35*h]
            headX=float(np.clip(centre(midface,.06)[0]/h,-.037,.037)) if len(midface)>64 else 0.
        central=bool(shape and 'rear_center' in shape)
        if central:xArm=0.
        if shape and 'hinges' in shape:xArm=shape['hinges']['front']/h
        if shape and 'wing_mount' in shape:xArm=.305*shape['wing_mount']/h
        spineX=np.clip(spineX,-.019,.018)
        p=self.add('pelvis',[spineX*h,0,hipZ*h])
        self.add('waist',mix(p,[xArm*h,0,shoulderZ*h],.41),'pelvis')
        self.add('chest',mix(p,[xArm*h,0,shoulderZ*h],.81),'waist')
        neckZ=(max(shoulderZ+.009,headline-.021) if collar else headline-.023 if shape else shoulderZ+.026)
        neck=self.add('neck',[(.48*xArm+.52*headX)*h,0,neckZ*h],'chest')
        head=self.add('head',[headX*h,0,headline*h],'neck')
        self.tip('head',head+[0,0,h*.125])
        self.aux.update(shoulderZ=shoulderZ*h,crotch=crotch*h,hipZ=hipZ*h,headZ=headline*h,grip=[])
        for side,s in SIDES:
            yy=y*s
            at=yy[z<ceiling].max() if collar and collar.get('area_fit') else yy.max()
            zone='arm'+side
            fore=(yy>at*.47)&(yy<at*.89)&band(crotch-.035,ceiling)
            armLine=np.polyfit(yy[fore],z[fore],1)
            if 'drape' in self.aux or 'breast' in self.aux.get('torso',{}):
                armLine=np.polyfit([sy,at*.938],[shoulderZ,handZ],1)
            # Locate each joint in the middle of the sliced glove/sleeve.
            def arm(t):
                pts=v[(np.abs(yy-t)<.014)&(np.abs(z-np.polyval(armLine,t))<.082)&((z<ceiling) if collar else True)]
                c=centre(pts,.09) if len(pts)>8 else np.array([xArm,s*t,np.polyval(armLine,t)])*h
                c[1]=t*s*h
                return c
            scap=self.add('clavicle'+side,[xArm*h,s*.038*h,(shoulderZ+.004)*h],'chest',link=False)
            armX=shape['sleeve_front']-.052*h if central else xArm*h
            sh=self.add('shoulder'+side,[armX,s*sy*h,shoulderZ*h],'clavicle'+side,zone,'F'+side)
            palm=arm(at-.026)
            wrist=arm(at-.056)
            elbow=arm((at-.056+sy)*.5)
            elbow[0]-=.011*h
            if shape and 'hanging' in shape:
                elbow,wrist,palm=np.array(shape['hanging'][side])
            self.add('elbow'+side,elbow,'shoulder'+side,zone,'F'+side)
            self.add('wrist'+side,wrist,'elbow'+side,zone,'F'+side)
            self.add('palm'+side,palm,'wrist'+side,zone,'F'+side)
            self.tip('palm'+side,palm+unit(palm-wrist)*.024*h)
            self.aux['grip'].append(float(np.linalg.norm(wrist-palm)))
            zone='leg'+side
            def leg(zz):
                if central and zz<hipZ*.63:
                    boot=(x>-.098)&(yy>.038)&(yy<.22)&band(zz-.014,zz+.014)
                    if boot.sum()<24:raise ValueError('Missing boot section')
                    return centre(v[boot],.075)
                return centre(v[(yy>.006)&(yy<.195)&band(zz-.014,zz+.014)],.065)
            thigh=leg(crotch-.042)
            hip=self.add('hip'+side,[spineX*h,thigh[1]*.93,hipZ*h],'pelvis',zone,'H'+side,False)
            knee=leg(hipZ*.545)
            knee[0]=max(knee[0],(.011 if central else spineX+.008)*h)
            self.add('knee'+side,knee,'hip'+side,zone,'H'+side)
            ankle=leg(.083)
            ankle[2]=.059*h
            self.add('ankle'+side,ankle,'knee'+side,zone,'H'+side)
            foot=v[(yy>.001)&band(-.01,.052)]
            toe=centre(foot[foot[:,0]>np.quantile(foot[:,0],.69)],.065)
            toe[2]=.023*h
            self.add('toe'+side,mix(ankle,toe,.84)-[0,0,.007*h],'ankle'+side,zone,'H'+side)
            self.tip('toe'+side,toe+[.02*h,0,0])
        self.aux['stature']=h
        if shape:
            import compact_fit
            compact_fit.shoulder_reach(self)

    def quadruped(self):
        v=self.v
        x,y,z=v.T
        h=self.size[2]
        # Cluster the pads in the horizontal plane. The forefeet and rear feet
        # need not be under the shoulders or symmetrical about the model origin.
        pad=v[z<.063*h]
        centers=np.stack([centre(pad[(pad[:,0]*end>0)&(pad[:,1]*s>0)]) for end in (-1,1) for _,s in SIDES])
        for _ in range(5):
            labels=((pad[:,:2,None]-centers[:,:2].T)**2).sum(1).argmin(1)
            centers=np.stack([centre(pad[labels==i]) for i in range(4)])
        back,front=centers[:2].mean(0),centers[2:].mean(0)
        trunk=v[(np.abs(x)<.19*h)&(z>.08*h)]
        chestZ=centre(trunk,.035)[2]
        spineZ=chestZ+.025*h
        pelvis=self.add('pelvis',[back[0]+.021*h,0,spineZ])
        waist=self.add('waist',[(front[0]+back[0])*.5,0,spineZ+.016*h],'pelvis')
        chest=self.add('chest',[front[0]-.064*h,0,spineZ],'waist')
        import longneck
        tall=longneck.measure(self.spec,v,h,front[0],spineZ+.095*h)
        if tall:self.aux['long_neck']=tall
        else:
            import centaur
            tall=centaur.measure(self.spec,v,h,front[0],spineZ+.095*h,self.surface['f'])
            if tall:self.aux['centaur']=tall
        neck=self.add('neck',tall['neck'] if tall else [front[0]+.016*h,0,spineZ+.095*h],'chest')
        face=v[(x>front[0]-.14*h)&(z>h*.61)&(z<.845*h)]
        head=self.add('head',tall['head'] if tall else centre(face,.06)*[1,0,0]+[0,0,.668*h],'neck')
        import pinna
        ears=None if tall else pinna.measure(v,h,head)
        if ears:self.aux['pinna']=ears
        if tall:self.tip('head',head+tall['nose'])
        else:self.tip('head',head+np.r_[np.array(ears['direction'] if ears else [1,0])*.19*h,.076*h])
        for i,(side,s) in enumerate(SIDES):
            if ears or tall:
                data=(tall or ears)['ear'+side]
                self.add('ear'+side,data['base'],'head','ear'+side,link=False)
                self.tip('ear'+side,data['tip'])
                continue
            base=centre(v[(z>.811*h)&(s*y>0)],.04)
            ear=self.add('ear'+side,[base[0],s*.116*h,.816*h],'head','ear'+side,link=False)
            self.tip('ear'+side,base+[0,0,.077*h])
        # A short curled tail gets its own tangent even for a bobtail.
        tailBase=back[0]-.107*h
        tip=v[(x<tailBase)&(z>spineZ-.05*h)]
        end=centre(tip[tip[:,0]<np.quantile(tip[:,0],.22)]) if len(tip) else np.array([tailBase-.09*h,0,spineZ])
        t0=self.add('tail0',[tailBase,0,spineZ+.054*h],'pelvis','tail',link=False)
        t1=self.add('tail1',mix(t0,end,.66)-[0,0,.022*h],'tail0','tail')
        self.add('tail2',end,'tail1','tail')
        self.tip('tail2',end+[0,0,.055*h])
        for i,(side,s) in enumerate(SIDES):
            for fore in [True,False]:
                tag='F' if fore else 'H'
                zone=tag+side
                paw=centers[i+(2 if fore else 0)].copy()
                leg=(np.abs(x-paw[0])<.105*h)&(s*y>.052*h)
                low=centre(v[leg&(z>.085*h)&(z<.152*h)])
                padZ=.047*h
                paw[0]-=.032*h
                paw[2]=padZ
                if fore:
                    shoulder=self.add('shoulder'+side,[paw[0]+.005*h,s*.116*h,spineZ+.005*h],'chest',zone,zone,False)
                    elbow=self.add('elbow'+side,[low[0]-.052*h,low[1],.258*h],'shoulder'+side,zone,zone)
                    self.add('carpal'+side,[low[0]+.009*h,low[1],.124*h],'elbow'+side,zone,zone)
                    name='front'+side
                    self.add(name,paw,'carpal'+side,zone,zone)
                else:
                    hip=self.add('hip'+side,[paw[0]+.04*h,s*.108*h,spineZ],'pelvis',zone,zone,False)
                    self.add('knee'+side,[low[0]+.095*h,low[1],.265*h],'hip'+side,zone,zone)
                    self.add('hock'+side,[low[0]-.018*h,low[1],.129*h],'knee'+side,zone,zone)
                    name='back'+side
                    self.add(name,paw,'hock'+side,zone,zone)
                self.tip(name,paw+[.099*h,0,-.012*h])
        self.aux.update(stature=h,neckZ=float(neck[2]),shoulderZ=spineZ,backZ=np.quantile(trunk[:,2],.97))

    def radial(self):
        v=self.v
        x,y,z=v.T
        h=self.size[2]
        r=np.hypot(x,y)
        reach=np.quantile(r,.999)
        # Split the outer annulus into radial branches then follow each
        # centreline through the upturn of its tip.
        phi=np.arctan2(y,x)
        phiRing=phi[(r>.45*reach)&(r<.82*reach)&(z<h*.39)]
        # Count components crossing the annulus. A spurious rear arm is
        # invisible from the front. Never merge it into the next limb.
        hist,edges=np.histogram(phiRing,bins=180,range=(-np.pi,np.pi))
        density=gaussian_filter1d(hist.astype(float),1.40,mode='wrap')
        smooth=density>max(.4,np.percentile(density,80)*.14)
        starts=np.where(smooth&~np.roll(smooth,1))[0]
        centers=[]
        for k in starts:
            length=0
            while length<len(smooth) and smooth[(k+length)%len(smooth)]:length+=1
            if length>=3:centers.append(edges[k]+np.pi*length/len(smooth))
        count=self.spec.get('arms',8)
        self.aux['detectedArms']=len(centers)
        if count==8 and len(centers) in (6,7) and self.spec.get('graft_rear',False) and 'repair' not in self.aux:
            import webbing
            webbing.process(self,centers)
            return self.radial()
        if len(centers)==count+1 and self.spec.get('repair_rear',False) and 'repair' not in self.aux:
            # A single-view reconstruction occasionally grows an unseen branch at
            # the rear. Tuck ONLY that branch into the web. Recheck the contour,
            # leave all visible limbs and texels untouched, or reject the asset.
            rear=min(centers,key=lambda k:abs(np.angle(np.exp(1j*(k-np.pi)))))
            if abs(np.cos(rear)+1)<.023 and h<1.25*reach:
                u=np.array([np.cos(rear),np.sin(rear),0.])
                w=np.array([-np.sin(rear),np.cos(rear),0.])
                import rearweb
                faces=self.surface['f']
                inside,root=rearweb.retract(v,faces,u,w,h)
                roundback=rearweb.dome(v,faces,h)
                rearweb.normals(v,faces,self.surface['n'],inside|roundback)
                self.aux['repair']=dict(type='rear_web',vertices=int(inside.sum()),rawBranches=len(centers),
                                        root=float(root),rounded=int(roundback.sum()))
                self.size=np.ptp(v,0)
                return self.radial()
        if len(centers)!=count:
            raise ValueError(f"Expected {count} free arms, found {len(centers)}, try a different seed")
        pitch=2*np.pi/count
        base=np.angle(np.mean(np.exp(1j*count*phiRing)))/count
        if base<0:base+=pitch
        angles=np.sort(np.mod(centers,2*np.pi))
        angles=np.angle(np.exp(1j*angles))
        def dist(a,b):return np.abs(np.angle(np.exp(1j*(a-b))))
        for i,angle in enumerate(angles):
            p=phiRing[dist(phiRing,angle)<.44*pitch]
            if len(p)>8:angles[i]=np.angle(np.mean(np.exp(1j*p)))
        labels=dist(phi[:,None],angles[None]).argmin(1)
        headcentre=centre(v[z>.63*h])
        waist=centre(v[(z>.30*h)&(z<.41*h)])
        body=self.add('pelvis',[0,0,.185*h])
        self.add('waist',waist,'pelvis')
        skull=self.add('head',mix(waist,headcentre,.42),'waist')
        self.tip('head',headcentre+[0,0,.116*h])
        self.aux['angles']=angles.tolist()
        self.aux['armCount']=count
        self.aux['reach']=float(reach)
        self.aux['stature']=h
        self.aux['shoulderZ']=float(skull[2])
        self.aux['gripArms']=[int(i) for i in np.argsort(np.abs(angles))[:2]]
        self.aux['gripArms'].sort(key=lambda i:-angles[i])
        for i,a in enumerate(angles):
            along=np.array([np.cos(a),np.sin(a),0])
            across=np.array([-np.sin(a),np.cos(a),0])
            s=f't{i}_'
            zone=f'arm{i}'
            tint=['FR','HR','OR','BR','BL','OL','HL','FL'][i%8]
            part=(labels==i)&(z<.47*h)&(r>reach*.218)
            if part.sum()<70:raise ValueError(f'Arm {i} is fused or missing')
            ax=v[part]@along
            samples=v[part]
            far=np.quantile(ax,.998)
            tipRegion=samples[ax>far*.695]
            tip=centre(tipRegion[tipRegion[:,2]>np.quantile(tipRegion[:,2],.956)],.04)
            curve=[]
            for f in [.135,.258,.399,.554,.702,.829,.924,.974]:
                ring=samples[(np.abs(ax-f*far)<far*.046)]
                if len(ring)<5:
                    p=along*(f*far)+[0,0,(.21-.24*f)*h]
                else:
                    if f<.95 and f>.69:
                        ring=ring[ring[:,2]<=min(np.quantile(ring[:,2],.79),.148*h)]
                    p=centre(ring,.078) if len(ring) else along*(f*far)+[0,0,.051*h]
                    p+=along*(far*f-p@along)
                    if f<.32:p[2]=min(p[2],h*(.205-f*.25))
                curve.append(p)
            # A tip that curls over itself must not be mistaken for a branch.
            if tip[2]>curve[-1][2]+.055*h:
                curve+= [mix(curve[-1],tip,.48)+along*.04*far,tip]
            else:
                curve[-2:]=[mix(curve[-3],curve[-1],.37),mix(curve[-3],curve[-1],.72),
                            curve[-1],curve[-1]+along*.025*far]
            # Ignore mantle islands behind the tentacles when cutting a section.
            for j in range(1,6):
                curve[j][2]=min(curve[j][2],(.177-.021*j)*h)
            for j,p in enumerate(curve):
                self.add(s+str(j),p,s+str(j-1) if j else 'pelvis',zone,tint,j>0)
            self.tip(s+'9',curve[-1]+unit(curve[-1]-curve[-2])*.032*h)

    def ray(self):
        if self.spec.get('winged'):
            import feathers
            return feathers.install(self)
        v=self.v
        x,y,z=v.T
        span=self.size[1]
        h=self.size[2]
        wingBase=span*.112
        core=centre(v[(np.abs(y)<wingBase)&(x>np.quantile(x,.19))],.12)
        core[1]=0
        self.add('pelvis',core)
        head=self.add('head',core+[.101*span,0,.008*span],'pelvis')
        self.tip('head',[x.max(),0,head[2]])
        self.aux.update(stature=h,span=span,shoulderZ=head[2])
        for side,s in SIDES:
            for i,t in enumerate([.088,.152,.226,.301,.372,.429,.467,.491]):
                band=v[np.abs(s*y-span*t)<span*.020]
                if len(band):
                    # Thin tail can cross a fin in the frontal projection.
                    if t<.28:
                        band=band[band[:,0]>core[0]-.205*span]
                    p=centre(band,.06) if len(band) else core.copy()
                    p[1]=s*t*span
                else:p=core+[0,s*t*span,0]
                key='fin'+side
                self.add(key+str(i),p,key+str(i-1) if i else 'pelvis',key,'F'+side,i>0)
            self.tip(key+'7',p+[0,s*.008*span,.053*span])
        # The thin region beyond the posterior disc is free to trail behind.
        rear=np.quantile(x,.002)
        start=max(rear+.025*span,core[0]-span*.118)
        for i,t in enumerate(np.linspace(start,rear,8)):
            pts=v[(np.abs(x-t)<span*.013)&(np.abs(y)<.27*span)]
            p=centre(pts,.12) if len(pts) else self.p['tail'+str(i-1)].copy() if i else core.copy()
            if i<2:p[1]=0
            p[0]=t
            self.add('tail'+str(i),p,'tail'+str(i-1) if i else 'pelvis','tail','HR',i>0)
        self.tip('tail7',p+[-.015*span,0,0])

    def weights(self,m):
        """Bone distance constrained by anatomical zones, diffusion on welded adjacency.
        This keeps touching surfaces and UV splits from pulling opposite ways."""
        v=self.v
        x,y,z=v.T
        kind=self.spec['rig']
        h=self.size[2]
        pos,inv=np.unique(np.round(v,3),axis=0,return_inverse=True)
        inv=inv.ravel()
        x,y,z=pos.T
        radial=np.hypot(x,y)
        scores=[]
        for name in self.names:
            start=self.p[name]
            end=self.segments.get(name,start)
            d=end-start
            rel=pos-start
            t=np.clip((rel@d)/max(.00001,d@d),0,1)
            r2=np.sum((rel-t[:,None]*d)**2,axis=1)
            zone=self.zones.get(name,'')
            if kind=='biped':
                # Hard boundaries at the hand, hip and armpit, soft through
                # the elbow. A shoulder shell rotates about the shoulder.
                side=1 if name.endswith('R') else -1
                sh=self.aux['shoulderZ']
                hp=self.aux['hipZ']
                if zone.startswith('arm'):
                    across=side*y
                    upper=self.p['shoulder'+name[-1]]
                    plane=abs(upper[1])*.80+np.clip((sh-z)*.76,0,.078*h)
                    r2+=np.maximum(0,plane-across)**2*5
                    r2+=np.maximum(0,z-(sh+.071*h))**2*3
                    r2-=np.minimum(np.maximum(0,across-.094*h),.04*h)*h*.032
                if zone.startswith('leg'):
                    r2+=np.maximum(0,-side*y+.018*h)**2*12
                    r2+=np.maximum(0,z-hp-.022*h)**2*2
                    r2+=np.maximum(0,np.abs(y)-.141*h)**2*3
                if name.startswith('clavicle'):
                    r2+=np.maximum(0,z-sh-.028*h)**2*4
                    r2+=(h*.025)**2
                if name=='head':
                    r2*=.67
                    r2+=np.maximum(0,self.aux['headZ']-.012*h-z)**2*7
                elif name=='neck':
                    r2+=(.027*h)**2
                elif name in ('pelvis','waist','chest'):
                    r2*=.84
                    r2+=np.maximum(0,np.abs(y)-h*.117)**2*2.7
                    if name=='pelvis':
                        r2+=np.maximum(0,hp-.01*h-z)**2*1.8
                # Keep any backpack behind the shoulder line pinned to the chest.
                if zone.startswith('arm'):
                    r2+=np.maximum(0,-x-.050*h)**2*7.0
                width=.018*h
            elif kind=='quadruped':
                if zone.startswith(('F','H')):
                    side=1 if name.endswith('R') else -1
                    s=1 if zone.startswith('F') else -1
                    r2+=np.maximum(0,.055*h-y*side)**2*12
                    r2+=np.maximum(0,z-.33*h)**2*2.9
                    r2+=np.maximum(0,.20*h-x*s)**2*3
                    r2+=np.maximum(0,.087*h-y*side)**2*13
                    r2+=np.maximum(0,.256*h-x*s)**2*6
                elif zone=='tail':
                    r2+=np.maximum(0,x-self.p['tail0'][0]+.011*h)**2*12
                    r2+=np.maximum(0,z*-1+self.p['tail0'][2]-.027*h)**2*6
                elif zone.startswith('ear'):
                    r2+=np.maximum(0,.818*h-z)**2*9
                elif name=='head':
                    r2*=.68
                    r2+=np.maximum(0,.552*h-z)**2*4
                elif name in ('pelvis','waist','chest'):
                    r2*=.75
                    r2+=np.maximum(0,.223*h-z)**2*3
                width=.026*h
            elif kind=='radial':
                if zone:
                    r2+=np.maximum(0,z-h*.223)**2*5
                    r2+=np.maximum(0,.128*h-radial)**2*8
                else:
                    r2+=np.maximum(0,.144*h-z)**2*7
                if name=='head':r2*=.63
                width=.031*h
            elif kind=='crawler':
                import carapace
                r2=carapace.scores(self,name,pos,r2)
                width=.029*h
            elif kind in ('hover','serpent'):
                width=.036*h
            elif kind=='ray':
                wing=np.abs(y)
                if zone.startswith('fin'):
                    r2+=np.maximum(0,.087*self.size[1]-wing)**2*15
                    if name.startswith(('finR0','finL0')):r2*=.89
                elif zone=='tail':
                    r2+=np.maximum(0,x-self.p['tail0'][0]+self.size[1]*.034)**2*3
                    r2+=np.maximum(0,wing-.083*self.size[1])**2*14
                else:
                    r2*=.68
                    r2+=np.maximum(0,wing-.08*self.size[1])**2*14
                width=.028*self.size[1]
            scores.append(r2)
        scores=np.stack(scores,axis=1).astype(np.float32)
        scores-=scores.min(1,keepdims=True)
        soft=np.exp(-scores/(width**2*.91))
        soft/=soft.sum(1,keepdims=True)
        f=inv[m['f']]
        edges=np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[0,2]]])
        dist=np.linalg.norm(pos[edges[:,0]]-pos[edges[:,1]],axis=1)/width
        val=1/(.2+dist)
        nr=len(pos)
        A=sp.coo_matrix((val.astype(np.float32),(edges[:,0],edges[:,1])),shape=(nr,nr)).tocsr()
        A=A+A.T
        A=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1.e-8))@A
        smooth=soft.copy()
        for n in range(12):
            smooth=.11*soft+.89*(A@smooth)
        if kind in ('hover','serpent'):
            import floatrig,serpent
            module=floatrig if kind=='hover' else serpent
            field=module.weights(self,pos)
            smooth=field.copy()
            for j in range(10 if kind=='serpent' else 5):
                smooth=.32*field+.68*(A@smooth)
        if kind=='quadruped' and 'pinna' in self.aux:
            import pinna
            smooth=pinna.blend(self.aux['pinna'],pos,self.names,h,smooth)
        if kind=='radial' and self.spec.get('curl_weights',self.spec.get('graft_rear',False)):
            import webbing
            smooth=webbing.layers(self,pos,smooth,A,f)
        if kind=='crawler':
            import carapace
            smooth=carapace.weight(self,pos,smooth,A)
        if kind=='ray':
            # Assign by chord station, not the nearest bone. A swept fin's
            # trailing edge can be closer to the tail than to its leading ray.
            span=self.size[1]
            def ease(t):
                u=np.clip(t,0.,1.)
                return u*u*(3.-2.*u)
            def channel(stem,u,stations):
                # Smooth, positive, partition-of-unity B-spline weights
                # with the same phase all the way across a fin cross-section.
                bins=np.zeros_like(smooth)
                index=np.interp(u,stations,np.arange(len(stations)))
                for j in range(-1,len(stations)+1):
                    radius=np.abs(index-j)
                    value=np.where(radius<1,(4.-6.*radius**2+3.*radius**3)/6.,np.maximum(2.-radius,0.)**3/6.)
                    bins[:,self.names.index(stem+str(np.clip(j,0,len(stations)-1)))]+=value
                return bins
            middle=np.zeros_like(smooth)
            fin=np.zeros_like(smooth)
            face=ease((x-self.p['head'][0]+span*.081)/(.103*span))
            middle[:,0]=1.-face
            middle[:,1]=face
            for side,sign in SIDES:
                stem='fin'+side
                levels=[sign*self.p[stem+str(i)][1] for i in range(8)]
                fin+=channel(stem,y*sign,levels)*(y*sign>0.)[:,None]
            tail=channel('tail',-x,[-self.p['tail'+str(i)][0] for i in range(8)])
            rear=ease((self.p['tail0'][0]+span*.052-x)/(.105*span))
            middle=mix(middle,tail,rear[:,None])
            wing=ease((np.abs(y)/span-.049)/.121)
            wing*=1.-ease((self.p['tail4'][0]+.019*span-x)/(.066*span))
            intent=mix(middle,fin,wing[:,None])
            smooth=intent
            for _ in range(10):smooth=.17*intent+.83*(A@smooth)
            if 'wing' in self.aux:
                import feathers
                smooth=feathers.weights(self,pos,A,channel,smooth)
        if kind=='quadruped':
            # A bounding box cuts right through the belly on short-legged
            # animals. Instead, start at the four isolated pads and walk
            # up the welded surface. A vertex under the belly is reachable
            # only after going up a leg and back down the abdominal wall.
            def ramp(t):
                u=np.clip(t,0.,1.)
                return u*u*(3.-2.*u)
            ea,eb=A.nonzero()
            dz=z[eb]-z[ea]
            arc=np.linalg.norm(pos[ea]-pos[eb],axis=1)
            graph=sp.coo_matrix(((arc+np.maximum(0.,-dz)*1.86).astype(float),(ea,eb)),shape=A.shape).tocsr()
            legs=[]
            basis=[]
            for fore in (True,False):
                for side,sign in SIDES:
                    links=['shoulder','elbow','carpal','front'] if fore else ['hip','knee','hock','back']
                    s0,s1,s2,pad=[name+side for name in links]
                    leg=[self.names.index(name) for name in (s0,s1,s2,pad)]
                    legs+=leg
                    p0,p1,p2,p3=[self.p[k] for k in [s0,s1,s2,pad]]
                    low=(z<.086*h)&(np.linalg.norm((pos-p3)[:,:2],axis=1)<.111*h)
                    if not np.any(low):low[np.argmin(np.linalg.norm(pos-p3,axis=1))]=True
                    d=sp.csgraph.dijkstra(graph,indices=np.where(low)[0],min_only=True)
                    lateral=(pos-p3)[:,:2]
                    radius=np.hypot(lateral[:,0],lateral[:,1])
                    # Upper thigh and shoulder are deliberately allowed to
                    # blend into the flank; no rigid cut across the silhouette.
                    d=np.where(np.isfinite(d),d,np.maximum(0.,z-.073*h)+radius)
                    diff=d-np.maximum(0.,z-.071*h)
                    on_side=ramp((y*sign+.027*h)/(.122*h))
                    lateral_fit=ramp((.216*h+.26*z-radius)/(.147*h))
                    connected=1.-ramp((diff-.018*h-.21*z)/(.145*h))
                    belongs=mix(lateral_fit*on_side,connected,1-ramp((z-.126*h)/(.101*h)))
                    belongs*=1-ramp((z-p0[2]+.124*h)/(.173*h))
                    belongs*=1-ramp((radius-.098*h-.24*z)/(.138*h))
                    # Avoid snapping the elbow to the carpal when the leg
                    # touches the breast. Interpolate along the bone centres.
                    split23=ramp((z-p3[2]-.005*h)/(.051*h))
                    split12=ramp((z-p2[2]+.035*h)/(.086*h))
                    split01=ramp((z-p1[2]+.049*h)/(.094*h))
                    w=np.stack([split01,(1-split01)*split12,(1-split12)*split23,1-split23],1)
                    basis.append(w*belongs[:,None])
            paws=np.hstack(basis)
            body=np.zeros_like(smooth)
            back=1.-ramp((x-self.p['pelvis'][0]+.045*h)/(.38*h))
            front=ramp((x-self.p['waist'][0]+.10*h)/(.38*h))
            # The central line of the belly follows the spine. No bridge
            # between opposite limbs even if there is almost no daylight.
            body[:,self.names.index('pelvis')]=back*(1.-front)
            body[:,self.names.index('waist')]=(1.-back)*(1.-front)
            body[:,self.names.index('chest')]=front
            trunk=smooth.copy()
            trunk[:,legs]=0.
            bias=trunk.sum(1,keepdims=True)
            trunk=mix(body,trunk/np.maximum(.0001,bias),ramp(bias)*ramp((z[:,None]/h-.185)/.219))
            mass=np.maximum(1.,paws.sum(1,keepdims=True))
            smooth=trunk*np.maximum(0.,1.-paws.sum(1,keepdims=True))
            smooth[:,legs]=paws/mass
            if 'long_neck' in self.aux:
                import longneck
                smooth=longneck.blend(self.aux['long_neck'],pos,self.names,h,smooth)
            elif 'centaur' in self.aux:
                import centaur
                smooth=centaur.blend(self.aux['centaur'],pos,self.names,h,smooth)
            first=smooth.copy()
            for _ in range(9):smooth=.133*first+.867*(A@smooth)
        if kind=='biped':
            def ramp(v):
                t=np.clip(v,0.,1.)
                return t*t*(3-2*t)
            def anchor(factor,distribution):
                nonlocal smooth
                smooth*=1.-factor[:,None]
                for key,u in distribution.items():
                    smooth[:,self.names.index(key)]+=factor*u
            if 'torso' in self.aux:
                import torso
                smooth=torso.coat(self,pos,smooth,A)
                if 'sleeve_front' in self.aux['torso']:
                    import sleeve_fit
                    smooth=sleeve_fit.separate(self,pos,smooth)
                    if 'rear_center' in self.aux['torso']:
                        import rear_contact
                        smooth=rear_contact.seat(self,pos,smooth)
                if 'breast' in self.aux['torso']:
                    import shortwing
                    smooth=shortwing.belly(self,pos,smooth)
            if 'collar' in self.aux:
                import torso
                smooth=torso.cap_weights(self,pos,smooth,A)
            if 'drape' in self.aux:
                import drape
                smooth=drape.weights(self,pos,smooth)
            text=self.spec['prompt'].lower()
            shoulder=self.aux['shoulderZ']
            hip=self.aux['hipZ']
            if self.spec.get('backpack',any(s in text for s in ['backpack','book bag','rucksack','school bag'])):
                # Follow the torso with a single frame across the body of the pack.
                # Fade on the straps so that moving shoulders still pull on them.
                depth=ramp((-x/h-.035)/.045)
                band=ramp((z-hip+.015*h)/(.075*h))*ramp((shoulder+.091*h-z)/(.068*h))
                width=ramp((.152*h-abs(y))/(.037*h))
                anchor(depth*band*width,dict(waist=.18,chest=.82))
            if self.spec.get('plate',any(s in text for s in ['plate armor','plate armour','breastplate','cuirass'])):
                # Rigid centre, flexible underlayer between the shoulder bells and waist.
                band=ramp((z-hip-.035*h)/(.093*h))*ramp((shoulder+.06*h-z)/(.061*h))
                coverage=ramp((.123*h-abs(y))/(.041*h))*ramp((abs(x-self.p['chest'][0])/h-.014)/.051)
                anchor(.96*band*coverage,dict(waist=.09,chest=.91))
        if kind=='biped' and getattr(self,'arm_plan',None) is not None:
            import wing_arms
            smooth=wing_arms.bind(self,pos,smooth,A)
        # Four influences per render vertex including duplicated UV boundary points.
        smooth=np.maximum(smooth,1.e-10)
        ind=np.argsort(-smooth,axis=1)[:,:4]
        w=np.take_along_axis(smooth,ind,axis=1)
        if kind=='biped' and self.aux.get('torso',{}).get('wing_shelf'):
            w=shortwing.feather(smooth,w)
        w[w<.007]=0
        w/=w.sum(1,keepdims=True)
        m['joints']=ind[inv].astype(np.uint8)
        m['weights']=w[inv].astype(np.float32)
        if kind=='crawler':
            import mounts
            post=mounts.reinforce(m,self.spec)
            if post:
                self.aux['mount']=post
                self.v=v=m['v']
        # Tangents are derived from this exact atlas, including the UV seams.
        xyz=v[m['f']]
        uv=m['uv'][m['f']]
        da,db=xyz[:,1]-xyz[:,0],xyz[:,2]-xyz[:,0]
        du,dv=uv[:,1]-uv[:,0],uv[:,2]-uv[:,0]
        den=du[:,0]*dv[:,1]-du[:,1]*dv[:,0]
        sign=np.where(den>=0,1.,-1.)[:,None]
        s=studio.normalize((da*dv[:,1:]-db*du[:,1:])*sign)
        t=studio.normalize((db*du[:,0:1]-da*dv[:,0:1])*sign)
        ts=np.zeros_like(v)
        bt=ts.copy()
        for i in range(3):
            np.add.at(ts,m['f'][:,i],s)
            np.add.at(bt,m['f'][:,i],t)
        n=studio.normalize(m['n'])
        ts-=n*np.sum(ts*n,axis=1,keepdims=True)
        bad=np.linalg.norm(ts,axis=1)<1.e-4
        ts[bad]=np.cross(n[bad],np.eye(3)[np.abs(n[bad]).argmin(1)])
        ts=studio.normalize(ts)
        m['tan']=np.column_stack((ts,np.where((np.cross(n,ts)*bt).sum(1)<0,-1.,1.)))
        return m

    def info(self):
        return dict(spec=self.spec,names=self.names,parent=self.parent,rest=self.bind.tolist(),
                    tint=self.tint,aux=self.aux,size=self.size.tolist(),conversion=self.conversion)

def save(m,r,dest):
    dest.mkdir(exist_ok=True,parents=True)
    (dest/'anchors.npz').unlink(missing_ok=True)
    (dest/'body.bin').unlink(missing_ok=True)
    (dest/'rig.json').write_text(json.dumps(r.info(),indent=2))
    np.savez(dest/'surface.npz',**m)
    views=[(0,0),(90,0),(90,89)]
    out=[]
    for ang,el in views:
        cam=studio.camera(ang,el)
        size=550
        s=r.size.max()*1.10/size
        c=(m['v'].max(0)+m['v'].min(0))*.5
        img=studio.project(m,size,size,cam,s,size*.5,c)[0]
        img[img[:,:,3]==0,:3]=[38,46,63]
        img=img[:,:,:3].copy()
        xy=np.round((r.bind-c)@cam[:,:2]/s+size*.5).astype(int)
        for i,k in enumerate(r.parent):
            if k<0:continue
            cv2.line(img,xy[k],xy[i],(15,23,50),4,cv2.LINE_AA)
            cv2.line(img,xy[k],xy[i],(35,235,180),1,cv2.LINE_AA)
            cv2.circle(img,xy[i],4,(20,27,46),-1,cv2.LINE_AA)
            cv2.circle(img,xy[i],2,(255,236,89),-1,cv2.LINE_AA)
        out.append(img)
    cv2.imwrite(str(dest/'landmarks.jpg'),np.hstack(out)[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,95])
    print(dest,len(r.names),'bones',len(m['f']),'triangles',np.round(r.size,1),flush=True)

def fit_hands(rig,m,*,allow_mount):
    import handtree
    record=rig.info()
    if handtree.fit(record,m):
        rig.bind=np.asarray(record['rest'])
        rig.p.update(zip(rig.names,rig.bind))
        if rig.aux.get('low_tail'):
            # Palm fitting can shorten the usable span substantially.
            import compact_fit
            compact_fit.shoulder_reach(rig)
    if allow_mount:
        import rider_mount
        rider_mount.attach(rig)
    import crouch_space
    room=crouch_space.room(rig.names,rig.bind,rig.aux,rig.size[2],m)
    if room:rig.aux['crouch_space']=room


def prepare(spec,source,dest,screen=None,concept=None):
    m=studio.load(str(source))
    if screen is not None and spec['rig']=='biped':
        import mesh_review
        mesh_review.screen(m,source,screen)
    if spec['rig']=='crawler' and not Path('reference.jpg').exists():
        import crawler_layout
        sheet=crawler_layout.suspended_shadow(m,spec)
        if sheet:
            print('Suspended shadow',sheet,flush=True)
            raise ValueError('Flat shadow crosses the legs. Try the next sculpt.')
    rig=Rig(spec,m,concept)
    if 'centaur' in rig.aux and not Path('reference.jpg').exists():
        import centaur
        if centaur.wrong_head(spec,rig.aux['centaur'],rig.v,rig.size[2],rig.surface['f']):
            raise ValueError('An animal muzzle replaced the human face. Try the next sculpt.')
    if spec['rig']=='radial' and spec.get('curl_weights'):
        import lookout
        rig.aux['sightline']=lookout.sightline(m,rig.size[2])
    rig.weights(m)
    if spec.get('winged'):
        import flight_tail
        record=rig.info()
        if flight_tail.fit(record,m):
            rig.bind=np.asarray(record['rest'])
            rig.p.update(zip(rig.names,rig.bind))
    if spec['rig']=='biped':
        fit_hands(rig,m,allow_mount=not Path('reference.jpg').exists())
    save(m,rig,dest)

if __name__=='__main__':
    specs={i['id']:i for i in json.load(open('Art/Briefs/cast.json'))}
    import argparse
    ap=argparse.ArgumentParser()
    ap.add_argument('targets',nargs='+')
    ap.add_argument('--screen',type=Path)
    ap.add_argument('--concept',type=Path)
    args=ap.parse_args()
    if (args.screen or args.concept) and len(args.targets)!=1:ap.error('One review per candidate')
    for target in args.targets:
        backend,name=target.split('/')
        prepare(specs[name],Path('Art')/(target+'.glb'),Path('Binds')/target,args.screen,args.concept)
