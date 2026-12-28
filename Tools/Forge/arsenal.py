"""The Tideworks set. Geometry shared by Sabin's capture stage and Unreal.
Dimensions are game centimetres. Decorative chambers use the same signal colour as pickups.
"""
from pathlib import Path
import functools,math,struct,sys
import numpy as np
from pose import rx,ry,rz,unit,I,WEAPONS,MUZZLES,SUPPORT
import studio

# RGB, roughness, metallic, emissive
black=(22,27,44,.37,.54,0)
dark=(40,48,70,.33,.69,0)
steel=(94,110,135,.26,.77,0)
rim=(166,186,199,.27,.63,0)
shell=(239,234,212,.29,.31,0)
brass=(242,170,54,.23,.72,0)
grip=(33,36,49,.82,.04,0)
strip=(157,251,255,.28,.03,1.55)
glass=(6,67,85,.12,.44,.5)
palette=[(238,83,63),(32,196,179),(253,168,40),(204,72,139),(114,93,223)]

class Hull:
    def __init__(self):
        self.v=[];self.n=[];self.f=[];self.c=[];self.solids=[]
        self.piece=0;self.parts=[];self.members=[]
    def face(self,points,colour,out):
        p=np.array(points)
        normal=unit(np.cross(p[1]-p[0],p[2]-p[0]))
        if normal@out<0:p=p[::-1];normal=-normal
        idx=len(self.v)
        for j in range(2,len(p)):
            # Unreal clockwise, in Unreal coordinates
            self.f.append([idx,idx+j,idx+j-1])
        self.parts.extend([self.piece]*len(p))
        self.v.extend(p);self.n.extend([normal]*len(p));self.c.extend([colour]*len(p))
    def ring(self,c,axis,slices,cols):
        p=np.asarray(c)
        orient=axis
        layers=[p+np.asarray(layer)@orient.T for layer in slices]
        self.solids.append(np.vstack(layers))
        self.members.append(self.piece)
        self.face(layers[0],cols[0],-orient[:,1])
        for j,(a,b) in enumerate(zip(layers,layers[1:])):
            cent=np.mean([a,b],axis=(0,1))
            for i in range(len(a)):
                pts=np.stack([a[i-1],a[i],b[i],b[i-1]])
                self.face(pts,cols[j+1],pts.mean(0)-cent)
        self.face(layers[-1],cols[-1],orient[:,1])
    def panel(self,c,size,col,cut=.11,bevel=.11,rot=I):
        x,y,z=np.array(size)/2
        l=min(x,z)*cut
        poly=np.array([[-x+l,-z],[x-l,-z],[x,-z+l],[x,z-l],[x-l,z],[-x+l,z],[-x,z-l],[-x,-z+l]])
        b=min(bevel,y*.42,min(x,z)*.23)
        layers=[]
        for depth,k in [(-y,b),(-y+b,0),(y-b,0),(y,b)]:
            layers.append([[a*(1-k/x),depth,c0*(1-k/z)] for a,c0 in poly])
        self.ring(c,rot,layers,[col]*5)
    def barrel(self,c,length,r,col,r2=None,rot=I,sides=14):
        if r2 is None:r2=r
        pts=np.arange(sides)*(2*np.pi/sides)+np.pi/sides
        shape=np.stack((np.cos(pts),np.sin(pts)),1)
        b=min(.22,length*.13,.11*min(r,r2))
        d=length/2
        layers=[]
        for depth,rad in [(-d,r-b),(-d+b,r),(d-b,r2),(d,r2-b)]:
            layers.append([[a*rad,depth,b0*rad] for a,b0 in shape])
        self.ring(c,rot@rz(-math.pi/2),layers,[col]*5)
    def data(self):
        cols=np.unique(np.array(self.c),axis=0)
        colours=np.array(self.c)
        tex=cols[None,:,:3].astype('uint8')
        uv=np.array([((np.where(np.all(cols==v,axis=1))[0][0]+.5)/len(cols),.50) for v in colours])
        return dict(v=np.array(self.v),n=np.array(self.n),f=np.array(self.f,np.int32),uv=uv,tex=tex,values=colours,parts=np.asarray(self.parts))

def make(k,volumes=False,part=None,model=0):
    b=Hull()
    x,y,z=MUZZLES[k]
    if model:
        import editions
    accent=(*(editions.PAINT[model-1][k] if model else palette[k]),.3,.31,0)
    panel=b.panel
    tube=b.barrel
    # Grip, palm ridges and bumper
    panel((-.9,0,-1),(5.8,4.7,15),grip,.25,.45,ry(.24))
    b.piece=int(k==0)
    panel((-2.6,0,-8.5),(6.05,5.35,2.6),dark,.21,.38,ry(.21))
    panel((-2.6,0,-9.48),(5.91,5.25,1.03),accent,.19,.16,ry(.21))
    if not k:
        for sign in (-1,1):panel((-2.48,2.672*sign,-8.47),(3.52,.085,.41),strip,rot=ry(.21))
    b.piece=0
    for side in [-1,1]:
        for i in range(3):
            panel((-.84-i*.65,2.34*side,-.2-2.4*i),(3.83,.24,.52),steel,rot=ry(.22))
    panel((5.3,0,1.36),(6.0,1.15,.91),dark)
    panel((8.15,0,3.33),(.95,1.15,4.67),dark,rot=ry(.28))
    panel((4.1,0,4.0),(1.,1.18,3.55),brass,rot=ry(-.27))
    if k==0:
        panel((3.4,0,6.18),(16.5,4.66,3.3),steel,.46,.24)
        tube((12.5,0,8),12.4,1.77,rim)
        b.piece=2
        panel((6.4,0,6.69),(23.2,5.7,4.8),dark,.48,.36)
        panel((6.5,0,9.47),(23.7,6.12,5.73),accent,.62,.59)
        panel((2.,0,9.53),(14.01,6.31,5.52),shell,.44,.53)
        b.piece=0
        tube((18.9,0,8),5.3,2.65,black)
        tube((20.62,0,8),1.8,2.86,steel)
        panel((14,0,5.39),(6.32,5.28,1.74),steel)
        b.piece=2
        panel((16,0,12.67),(1.25,1.45,1.14),strip)
        panel((-3,0,12.8),(2.64,4.85,1.39),black)
        for s in [-1,1]:
            for i in range(4):
                panel((-3.55+1.3*i,s*3.13,9.61),(.58,.2,3.04),dark,rot=ry(.32))
            panel((5.6,s*3.2,9.52),(4.8,.21,.68),glass)
    else:
        butt=[0,17,28,30,32][k]
        length=[0,22,27,28,29][k]
        # Split shoulder stock with a light alloy cheek rest
        panel((-butt*.6,0,7),(butt*.87,4,4.36),steel,.32,.52)
        panel((-butt+6,0,8.95),(13.35,6.9,5.5),dark,.48,.68)
        panel((-butt+2.2,0,5.5),(6.12,7.1,12.8),accent,.69,.75,ry(.15))
        panel((-butt-.58,0,5.2),(2.35,7.39,14.1),grip,.32,.51,ry(.08))
        if k!=1:
            panel((-butt+9.05,0,11.13),(16.9,6.5,2.7),shell,.65,.54)
            panel((-butt+10.86,0,3.05),(19.6,3.1,1.73),dark,.58,.23,ry(-.27))
        # Body, angular armour shroud, contrasting fasteners
        panel((4.6,0,8.6),(length,7.0,10.2),dark,.39,.6)
        panel((3.7,0,12.1),(length+1,7.53,6.3),accent,.48,.65)
        panel((1,0,10.03),(length*.58,7.74,6.6),shell,.61,.71)
        panel((1,0,15.54),(length-1.4,4.32,1.61),black,.45,.2)
        for s in [-1,1]:
            for i in range(3):
                panel((8.8+i*2.15,3.8*s,11.53),(.93,.18,3.51),black,.5,.08,ry(-.32))
            panel((1.,3.94*s,10.51),(7.5,.39,2.42),black,.52,.1)
            panel((.35,4.14*s,10.53),(4.51,.24,.86),strip,.57,.12)
            for px in [-4.2,6.2]:
                tube((px,s*3.88,8.34),.53,.64,brass,rot=rz(np.pi*.5),sides=8)
        if k!=3:
            # A luminous cartridge is visible inside the moving collar.
            panel((10.33,0,1.2),(5.14,3.86,10.25),steel,.18,.24,ry(-.26))
            for sign in [-1,1]:
                panel((10.32,1.947*sign,1.2),(3.34,.08,8.9),strip,.16,.04,ry(-.26))
            b.piece=1
            panel((11.,0,-.67),(6.9,4.63,14.7),black,.39,.47,ry(-.26))
            panel((12.4,0,-6.95),(7.47,5.13,4.6),accent,.43,.55,ry(-.26))
            for j in [-1,1]:panel((11.,j*2.41,-1.),(3.89,.28,7.5),steel,.39,.17,ry(-.26))
            for sign in [-1,1]:
                for j in range(3):
                    panel((11.3+j*.91,sign*2.59,-7.75+j*.245),(.55,.08,.92),strip,rot=ry(-.26))
        else:
            # A short under-barrel spring and sliding shell gate.
            tube((11.25,0,2.31),9.3,1.41,black)
            b.piece=1
            tube((15.07,0,2.32),5.6,1.86,brass)
            tube((17.46,0,2.32),.77,1.93,strip)
        b.piece=0
        reach=SUPPORT[k,0]
        tube(((x+11)/2,0,z),x-12,2.1 if k!=3 else 3.24,steel)
        panel((reach,0,9.36),(x*.36,7.28,8.04),shell,.65,.78)
        panel((reach+1.5,0,12.92),(x*.33,6.73,2.91),accent,.61,.56)
        panel((reach,0,5.14),(x*.31,6.83,4.36),dark,.40,.56)
        if k==1:
            panel((reach+.59,0,1.36),(4.48,4.56,8.38),grip,.49,.47,ry(.13))
        if k==3:
            tube((32,0,4.8),37.8,2.51,dark)
            panel((reach,0,4.58),(21.3,7.69,6.48),accent,.56,.51)
        for s in [-1,1]:
            for j in range(3 if k==1 else 5):
                panel((reach+j*2.11-3.23,3.66*s,9.18),(.87,.19,2.21),dark,rot=ry(-.31))
            if k in (2,3,4):
                for j in range(6):
                    panel((reach+j*2.64-7.28,s*(3.44 if k!=3 else 3.88),4.53),(.84,.29,2.86),grip)
        tube((x-5.,0,z),8.75,3.45 if k!=3 else 4.39,black)
        tube((x-8.86,0,z),2.62,3.85 if k!=3 else 4.53,accent)
        tube((x-2.,0,z),1.1,3.54 if k!=3 else 4.50,rim)
        if k==4:
            # Scope with an anodised bell, twin clamps, illuminated lens
            for kx in (-5,7):
                panel((kx,0,18.4),(3.,5.8,5.5),black)
            tube((.6,0,21.42),29.,3.55,dark)
            for kx in (-5,7):
                tube((kx,0,21.42),2.7,4.04,rim)
            tube((16,0,21.42),7.3,3.96,accent,5.6)
            tube((19.3,0,21.42),2.2,5.72,black)
            tube((20.56,0,21.42),.31,4.94,glass)
            tube((-15.,0,21.42),4.31,4.67,black)
            tube((-17.5,0,21.42),.77,3.99,glass)
            tube((1,0,25.36),3.6,2.55,brass,rot=ry(math.pi/2))
        else:
            for s in [-1,1]:
                panel((0,s*2.74,18.),(4.5,.92,5.32),dark,.5,.18)
            panel((0,0,20.22),(4.5,6.02,1.05),dark)
            panel((0.,0,17.9),(.27,4.58,3.87),glass)
            panel((reach+3.,0,15.28),(1.76,1.47,1.82),strip)
        # Recessed breech and a sliding bolt. The static muzzle remains
        # the firing socket during cycling, including a suppressed shot.
        for sign in [-1,1]:
            panel((-4.6,sign*3.91,10.03),(13.82,.24,3.19),dark,.33,.11)
            panel((-4.56,sign*4.06,10.04),(12.84,.12,1.91),brass,.36,.05)
            panel((-4.55,sign*4.15,10.03),(12.25,.11,1.29),glass,.34,.04)
            b.piece=2
            panel((-1.76,sign*4.34,10.03),(6.88,.47,2.41),steel,.37,.2)
            panel((-1.67,sign*4.61,10.07),(3.22,.12,.54),strip,.26,.045)
            for px in (-4.,.57):
                tube((px,sign*4.65,10.06),.25,.42,rim,rot=rz(np.pi*.5),sides=8)
                tube((px,sign*4.8,10.06),.12,.18,black,rot=rz(np.pi*.5),sides=6)
            b.piece=0
    b.piece=0
    tube((x-.40,0,z),.86,2.53 if k!=3 else 3.81,black)
    tube((x+.055,0,z),.3,1.55 if k!=3 else 2.76,strip)
    if model:editions.finish(b,k,model,x,z)
    if volumes and part is not None:
        return [s for p,s in zip(b.members,b.solids) if p==part]
    return b.solids if volumes else b.data()

@functools.lru_cache(None)
def weapon(g,model=0):
    return make(g,model=model)

def transform(m,origin,r,scale):
    return dict(m,v=m['v']@r.T*scale+origin,n=m['n']@r.T)

@functools.lru_cache(None)
def bracket():
    b=Hull()
    b.barrel((0,0,0),1,2.83,steel)
    b.barrel((.29,0,0),.23,3.46,brass)
    b.barrel((-.33,0,0),.34,4.40,dark)
    b.barrel((.42,0,0),.14,3.3,black)
    b.barrel((-.23,0,0),.08,4.58,strip)
    return b.data()

def mounts(p):
    if p.weapon is None:return []
    if p.a.kind=='quadruped':
        base=p.at('chest')+p.rot('chest')@np.array([.025,.157,.081])*p.a.h
        end=p.weapon+p.weaponR@np.array([-.6,-.5,.2])*p.weaponS
    elif p.a.kind in ('hover','serpent'):
        snake=p.a.kind=='serpent'
        i=p.a.index['neck'] if snake else 0
        base=p.p[i]+p.r[i]@np.array([0.,.083*p.a.h if snake else .14*p.a.size[1],0.])
        end=p.weapon+p.weaponR@np.array([-.6,-.5,.2])*p.weaponS
    elif p.a.kind=='crawler':
        if 'sockets' in p.a.aux.get('claws',{}):
            import pincer
            return pincer.mounts(p)
        from skitter import dorsal
        base=dorsal(p)-p.r[0][:,2]*4.4
        end=p.weapon+p.weaponR@np.array([-1.,0.,.2])*p.weaponS
    elif p.a.kind=='ray':
        import cradle
        return cradle.mounts(p)
    else:return []
    from pose import axis
    return [(bracket(),(base+end)*.5,axis(np.array([1,0,0]),end-base),np.array([np.linalg.norm(end-base)+1.7,p.weaponS,p.weaponS]))]

def equip(p):
    if p.weapon is None:return []
    return [transform(weapon(p.weaponId),p.weapon,p.weaponR,p.weaponS)]+[dict(m,v=(m["v"]*s)@r.T+c,n=m["n"]@r.T) for m,c,r,s in mounts(p)]

def moving_part(g,slot,model=0):
    m=weapon(g,model)
    group=m['parts']==slot
    indices=np.cumsum(group)-1
    triangles=group[m['f']]
    assert np.all(triangles.all(1)==triangles.any(1))
    p={k:v[group] for k,v in m.items() if k in ('v','n','values','uv')}
    p['f']=indices[m['f'][triangles.all(1)]].astype('i')
    p['tex']=m['tex']
    return p

def export(model=0):
    folder=Path('Content/Wardrobe')
    folder.mkdir(exist_ok=True,parents=True)
    with (folder/('Arsenal'+('','B','C')[model]+'.pnw')).open('wb') as f:
        from scipy.spatial import ConvexHull
        from mechanism import TRAVEL
        f.write(b'PNW3')
        for k in range(21):
            if k<6:
                m=weapon(k,model) if k<5 else bracket()
                travel=MUZZLES[k] if k<5 else [0,0,0]
            else:
                piece,g=divmod(k-6,5)
                m=moving_part(g,piece,model)
                travel=TRAVEL[g,piece-1] if piece else [0,0,0]
            f.write(struct.pack('<II',len(m['v']),m['f'].size))
            f.write(np.array(travel,'<f4').tobytes())
            f.write(np.column_stack((m['v'],m['n'],m['values'])).astype('<f4').tobytes())
            f.write(m['f'].astype('<u4').tobytes())
            hull=m['v'][ConvexHull(m['v']).vertices]
            f.write(struct.pack('<I',len(hull)))
            f.write(hull.astype('<f4').tobytes())
if __name__=='__main__':
    import cv2
    if '--editions' in sys.argv:
        for model in (1,2): export(model)
        sys.exit(0)
    export()
    views=[]
    for k in range(5):
        m=weapon(k)
        c=(m['v'].max(0)+m['v'].min(0))*.5
        im=studio.project(m,720,218,studio.camera(80,11),.205,116,c)[0]
        im[im[:,:,3]==0,:3]=[40,54,80]
        views.append(im)
    cv2.imwrite('arsenal.jpg',np.vstack(views)[:,:,:3][:,:,::-1])
