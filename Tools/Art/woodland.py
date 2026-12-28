"""Author persistent forests from the exact same climate, slope and path masks as the painted ground.

Coordinates are fixed in the delivered island. A server and clients with different
math libraries must never choose different indices for a breakable trunk.
"""
import argparse
from collections import defaultdict, Counter
import math
from pathlib import Path
import shutil
import struct
import zlib
import cv2
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
DENSITY=np.array([.79,1.12,1.17,1.02,.43,.59,.46,.97])
SHADOW=[.86,.9,.84,.85,.95,.92,.94,.89]
VARIETY=[
    [55,28,17], [52,26,22], [32,22,32,14], [41,32,27],
    [26,48,26], [47,20,33], [24,33,43], [33,18,18,31]
]


def smooth(t):
    a=np.clip(t,0.,1.)
    return a*a*(3-2*a)


def hedgerows(destination,checksum,mix,dz,trails,space,grade,cover,sites):
    """Scatter soft-edged groups independent of all persistent obstacle IDs."""
    rng=np.random.default_rng(0x44b18c5)
    n=len(dz)
    # Curving runs, gaps between them, seedlings apart from a parent clump.
    # Some species favour a break in the forest, some the lee of boulders.
    def drift(s):
        return cv2.resize(rng.standard_normal((s,s)).astype('f'),(n,n),interpolation=cv2.INTER_CUBIC)
    wet=.56*drift(43)+.36*drift(106)+.28*drift(295)
    stream=drift(88)+drift(172)*.34
    bend=1.72*drift(49)+.58*drift(113)
    # A planted verge belongs to the field. Avoid a uniform fence down a path.
    verge=smooth((23-trails)/16.)*smooth((trails-3.)/3.)*smooth(.53+stream)
    density=mix@np.array([1.07,.82,1.2,1.16,.57,1.03,.62,1.05])
    density*=.081+.43*smooth(wet+.43)+.24*smooth(4.*cover)+1.73*verge
    def at(field,points):
        p=(points.astype('f')/3.75+512.).reshape(-1,2)
        # OpenCV stores source coordinates as shorts. No implicit 32k
        # restriction on the number of samples.
        return np.concatenate([cv2.remap(field.astype('f',copy=False),b[:,None,:],None,
                                         cv2.INTER_LINEAR)[:,0] for b in np.array_split(p,1+len(p)//30000)])
    q=rng.uniform(-1906.,1906.,(28000,2))
    cond=(at(dz,q)>0)&(at(space,q)>3)&(rng.random(len(q))<at(density,q))
    q=q[cond]
    # Broken groups of low brush nestle against weathered rock and root.
    scatter=np.array([[x,y]for x,y,*_ in sites])
    idx=rng.choice(len(sites),1660,replace=False)
    turn=rng.uniform(-math.pi,math.pi,len(idx))
    q=np.vstack([q,scatter[idx]+np.c_[np.cos(turn),np.sin(turn)]*rng.uniform(2.6,6.1,(len(idx),1))])
    numbers=rng.choice([1,2,3,4,6,9],len(q),p=[.27,.27,.20,.14,.08,.04])
    family=np.repeat(np.arange(len(q)),numbers)
    starts=np.cumsum(numbers)-numbers
    u=at(bend,q)[family]+rng.normal(0,.18,len(family))
    pitch=np.c_[np.cos(u),np.sin(u)]
    length=rng.normal(0.,1.,len(u))*rng.uniform(1.24,4.74,len(q))[family]
    across=rng.normal(0.,1.39,len(u))
    length[starts]=across[starts]=0.
    p=q[family]+pitch*length[:,None]+np.c_[-pitch[:,1],pitch[:,0]]*across[:,None]
    altitude=at(dz,p)
    road=at(trails,p)
    g=at(grade,p)
    ok=(altitude>.43)&(at(space,p)>3.9)&(road>4.83)&(g<.32)
    m=len(p)
    local=at(mix,p)
    # A few siblings share the regional draw. Others cross-pollinate at
    # the seam, using the ground under the individual seedling.
    roll=np.where(rng.random(m)<.47,rng.random(len(q))[family],rng.random(m))
    palette=(np.cumsum(local,axis=1)<roll[:,None]).sum(axis=1).clip(0,7)
    form=(rng.random(m)>.44).astype(int)
    form[(rng.random(m)<.12) & (abs(length)<.3)]=2
    h=np.clip(rng.normal(1.,.23,m)*np.exp(-.044*abs(length)),.54,1.48)
    h*=1.-.17*smooth((g-.08)/.21)
    w=rng.uniform(.75,1.38,m)
    angle=u+rng.uniform(-2.2,2.2,m)
    radius=np.where(form==1,.5,.72)*h*w
    points=[]
    grid=defaultdict(list)
    def cell(x,y):
        return math.floor(x/6),math.floor(y/6)
    for x,y,_,z,b,r,v,stone in sites:
        grid[cell(x,y)].append((x,y,z*(1.26 if stone else .48)))
    tally=Counter()
    biome=Counter()
    for i in np.flatnonzero(ok):
        x,y=p[i]
        a,b=cell(x,y)
        if any((x-j)**2+(y-k)**2<(radius[i]+s)**2
               for dx in (-1,0,1) for dy in (-1,0,1)
               for j,k,s in grid.get((a+dx,b+dy),())):continue
        grid[a,b].append((x,y,radius[i]))
        points.append((x*100.,y*100.,angle[i],h[i],w[i],palette[i],form[i]))
        biome[int(palette[i])]+=1
        if road[i]<12:tally['verge']+=1
        if local[i].max()<=.90:
            tally['blend']+=1
            if local[i].argmax()!=palette[i]:tally['secondary']+=1
    points.sort(key=lambda z:(math.floor(z[1]/8400),math.floor(z[0]/8400)))
    assert 4000<len(points)<28500 and min(biome.values())>100 and len(biome)==8
    print(len(points),'shrubs',dict(biome),dict(tally))
    with (destination/'Briar.pnf').open('wb')as file:
        file.write(struct.pack('<4sII',b'SRB1',checksum,len(points)))
        for point in points:file.write(struct.pack('<5fBBxx',*point))


def plant(source,dest,paint=None):
    raw=source.read_bytes()
    key,n,stride,total=struct.unpack_from('<4I',raw)
    assert key==0x32494e50 and stride==18 and n==1025
    table=np.frombuffer(raw,offset=16+28*total,dtype=[
        ('z','<i2'),('road','<u2'),('space','<i2'),('mix','u1',8),('paint','u1',4)]).reshape(n,n)
    dz=table['z']/100.
    trails=table['road']/100.
    room=table['space']/100.
    slope=np.hypot(*np.gradient(dz,3.75))
    rng=np.random.default_rng(0x655E5874)
    mix=table['mix'].astype('f')
    mix/=np.maximum(mix.sum(axis=2,keepdims=True),1)
    def noisefield(grid):
        x=rng.standard_normal((grid,grid)).astype('f')
        return cv2.resize(x,(n,n),interpolation=cv2.INTER_CUBIC)
    # Woodlands follow long folds and little pockets without tracing a
    # contour of constant altitude. Small families recur within one grove.
    drifts=.63*noisefield(21)+.59*noisefield(53)+.39*noisefield(128)+.21*noisefield(331)
    clusters=noisefield(134)*.54+noisefield(367)*.38
    seed=noisefield(84)*.65+noisefield(254)*.42
    storm=smooth((drifts+.36)*.75)
    rocky=smooth((slope-.08)/.32)
    forest=(mix@DENSITY)*(.012+.408*storm+.047*smooth(clusters))
    forest*=1.-smooth((slope-.27)/.37)*.68
    forest*=.19+.81*smooth((dz-.3)/5.)
    stone=.005+.021*rocky+.051*smooth(-(clusters+.47)/.92)+.017*smooth((3.-dz)/3.)
    # Scatter uniformly, then use non-overlapping, variable crown radii.
    # A spatial index is for rejection only. No lattice drives placement.
    m=413000
    points=rng.uniform(-1908.,1908.,(m,2)).astype('f')
    px,py=(points/3.75+512.).T
    def at(x):
        return cv2.remap(x.astype('f'),px.reshape(-1,1000),py.reshape(-1,1000),cv2.INTER_LINEAR).reshape((m,)+x.shape[2:])
    r=at(trails)
    space=at(room)
    elevation=at(dz)
    incline=at(slope)
    h=at(forest)
    rubble=at(stone)
    toss=rng.random(m)
    rock=toss<rubble
    keep=(elevation>np.where(rock,.16,.77)) & (toss<rubble+h) & (incline<np.where(rock,.7,.57))
    keep&=(r>np.where(rock,6.9,5.45)) & (space>np.where(rock,6.4,5.65))
    weights=at(mix)
    choices=rng.random((m,1))
    region=np.minimum(7,(np.cumsum(weights,axis=1)<choices).sum(axis=1))
    # Lateral gusts of one species. Climate is sampled independently so a
    # birch and a maple can stand side by side on a snow-covered saddle.
    roll=rng.random(m)
    blots=.5+.5*np.tanh(at(seed)*1.8)
    roll=np.where(rng.random(m)<.38,blots,roll)
    variants=np.empty(m,dtype=int)
    for j,weights0 in enumerate(VARIETY):
        subset=region==j
        variants[subset]=np.searchsorted(np.cumsum(weights0),roll[subset]*100.)
    variants[rock]=(rng.random(rock.sum())<.46).astype(int)
    size=np.clip(rng.lognormal(-.013,.216,m)*(.96+.18*at(storm)),.74,1.62)
    size[rock]=rng.uniform(.69,1.67,rock.sum())
    span=rng.uniform(.76,1.32,m)
    radius=np.where(rock,1.65*size*span+1.1,size*rng.uniform(1.92,3.47,m))
    angle=rng.uniform(-math.pi,math.pi,m)
    grid=defaultdict(list)
    points_out=[]
    for i in np.flatnonzero(keep):
        x,y=map(float,points[i])
        rad=float(radius[i])
        cell=(math.floor(x/12.),math.floor(y/12.))
        if any((x-a)**2+(y-b)**2<(rad+g)**2
               for j in range(cell[0]-1,cell[0]+2) for k in range(cell[1]-1,cell[1]+2)
               for a,b,g in grid.get((j,k),())):continue
        grid[cell].append((x,y,rad))
        points_out.append((x,y,angle[i],size[i],span[i],int(region[i]),int(variants[i]),int(rock[i])))
    # Adjacent bodies stay together, including when rendering from a glider.
    points_out.sort(key=lambda x:(math.floor(x[1]/96.),math.floor(x[0]/96.)))
    dest.mkdir(parents=True,exist_ok=True)
    assert 4000<len(points_out)<38000
    with (dest/'Copse.pnf').open('wb') as f:
        f.write(struct.pack('<4sII',b'GRO1',zlib.crc32(raw),len(points_out)))
        for x,y,a,z,w,r,v,k in points_out:
            f.write(struct.pack('<5fBBBx',x*100.,y*100.,a,z,w,r,v,k))
    hedgerows(dest,zlib.crc32(raw),mix,dz,trails,room,slope,forest,points_out)
    thumb=cv2.resize(table['paint'][:,:,:3],(2048,2048))
    thumb=cv2.flip(cv2.cvtColor(thumb,cv2.COLOR_RGB2BGR),0)
    thumb=np.clip(thumb*.69,0,255).astype('u1')
    count=Counter()
    colors=['315d3a','84a9d2','ff97b9','dd622e','ad773c','61783b','88ebe8','c98be7']
    tint=[tuple(bytes.fromhex(c))[::-1] for c in colors]
    seam=[0,0]
    for x,y,a,z,w,r,v,k in points_out:
        p=round((x+1920)/3840*2047),round((1920-y)/3840*2047)
        cv2.circle(thumb,p,1 if k else round(1.8*z),(107,102,107) if k else tint[r],-1,cv2.LINE_AA)
        count['rock' if k else r]+=1
        wet=mix[round(y/3.75+512),round(x/3.75+512)]
        if np.sort(wet)[-2]>.15 and not k:
            seam[0]+=1
            if wet.argmax()!=r:seam[1]+=1
    cv2.imwrite(str(dest/'forest.jpg'),cv2.resize(thumb,(1024,1024),interpolation=cv2.INTER_AREA))
    print(len(points_out),'cover objects',count,'seam trees, including secondary biome',seam)
    if paint is not None:
        # Past the last shadow cascade this glaze is all that seats a trunk. A
        # pool is deep around the root and fades half way down the throw of the
        # key light in NightScenery. Up close the real shadow does the rest.
        t=paint.shape[0]
        texel=t/3840.
        brush=np.random.default_rng(0x2c8f61d)
        # Crown radius and leaf height in metres, then density of shade, for
        # each species in NightWildwood.
        crowns=np.zeros((8,4,3))
        for j,kinds in enumerate((
                ((3.5,6.3,1.),(3.9,6.8,.95),(4.3,6.6,1.1)),
                ((2.6,6.2,1.1),(2.9,6.2,.9),(2.4,6.6,.7)),
                ((4.,5.9,1.),(3.4,6.1,.95),(2.5,8.,.8),(3.3,6.4,.8)),
                ((3.9,6.,1.1),(2.7,6.8,1.15),(2.5,6.4,.9)),
                ((3.9,6.6,.95),(1.4,4.6,.7),(2.1,6.,.8)),
                ((1.7,7.,1.1),(3.5,7.9,1.05),(3.2,7.2,1.)),
                ((2.6,5.4,.65),(2.4,5.8,.8),(2.9,6.4,.6)),
                ((3.3,7.,1.1),(1.6,5.8,.85),(1.8,6.2,.6),(2.7,6.2,.9)))):
            crowns[j,:len(kinds)]=kinds
        # Pull of shade on red, green and blue, then how ragged a crown is.
        soil=np.array([[1.14,.94,.90,1.],[1.22,.98,.62,.7],[1.02,1.04,.80,1.1],[.96,1.12,.92,1.],
                       [1.,1.08,.84,1.],[1.10,.98,.86,.8],[1.20,.98,.66,1.2],[1.10,1.08,.74,.5]])
        x,y,_,z,w,region,v,k=np.array(points_out,dtype=float).T
        crag=k>0
        here=mix[np.rint(y/3.75+512).astype(int),np.rint(x/3.75+512).astype(int)]
        # NightEcology recasts species by share where climates meet. Paint the
        # crown to be expected there. Away from a border it is the actual tree.
        family=region.astype(int)
        expected=np.array([np.average(crowns[j,:len(ratios)],axis=0,weights=ratios)
                           for j,ratios in enumerate(VARIETY)])
        home=here[np.arange(len(x)),family]
        form=here@expected+home[:,None]*(crowns[family,v.astype(int)]-expected[family])
        form[crag]=1.6,.9,1.15
        girth=form[:,0]*np.where(crag,z,z*w)
        cast=.53/math.tan(math.radians(35.))*form[:,1]*np.where(crag,z*w,z)
        lee=math.cos(math.radians(141.)),math.sin(math.radians(141.))
        def lay(u,v,load,side):
            # Additive and finer than a texel. Neither order nor grid shows.
            u,v=np.clip([u,v],0.,side-1.01)
            i,j=u.astype(int),v.astype(int)
            u,v,cell=u-i,v-j,j*side+i
            share=np.concatenate([(1-u)*(1-v),u*(1-v),(1-u)*v,u*v])*np.tile(load,4)
            cell=np.concatenate([cell,cell+1,cell+side,cell+side+1])
            return np.bincount(cell,share,side*side).reshape(side,side).astype('f')
        # Loose dabs fill a lobed outline of its own for every plant, widening
        # and thinning as they slide away from the sun.
        dabs=(12+girth*(girth+cast)).astype(int)
        own=np.repeat(np.arange(len(x)),dabs)
        step=np.arange(len(own))-np.repeat(np.cumsum(dabs)-dabs,dabs)
        phase=brush.uniform(0.,math.tau,(5,len(x)))[:,own]
        turn=2.399963*step+phase[0]
        slide=(step>0)*((.754878*step+phase[1])%1.)
        ragged=np.where(crag,.6,here@soil[:,3])*brush.uniform(.6,1.4,len(x))
        hem=1.+ragged[own]*(.2*np.cos(2*turn+phase[2])+.17*np.cos(3*turn+phase[3])+.11*np.cos(5*turn+phase[4]))
        arm=girth[own]*(.55+.45*slide)*hem*np.sqrt((step+.5)/dabs[own])
        stray=brush.standard_normal((2,len(own)))*.1*girth[own]
        load=1.26*(1.-.55*slide)*((girth**2+1.)/dabs)[own]+.7*(step==0)
        leaf=lay((x[own]+arm*np.cos(turn)+stray[0]+cast[own]*slide*lee[0]+1920.)*texel-.5,
                 (y[own]+arm*np.sin(turn)+stray[1]+cast[own]*slide*lee[1]+1920.)*texel-.5,
                 load*form[own,2]*texel**2,t)
        leaf=.62*cv2.GaussianBlur(leaf,(0,0),.95)+.38*cv2.GaussianBlur(leaf,(0,0),2.4)
        # Where crowns gather, their shade bleeds into one broad wash. A lone
        # tree stays under the threshold, so it dries to nothing in the open.
        bulk=np.where(crag,0.,form[:,2]*np.minimum(math.pi*girth**2,64.))/3.75**2
        grove=lay((x+.5*cast*lee[0])/3.75+512.,(y+.5*cast*lee[1])/3.75+512.,bulk,n)
        grove=.62*cv2.GaussianBlur(grove,(0,0),3.1)+.38*cv2.GaussianBlur(grove,(0,0),7.2)
        bloom=np.ones((n,n),'f')
        for cells,gain in ((47,.3),(131,.24),(330,.13)):
            bloom+=gain*cv2.resize(brush.standard_normal((cells,cells),dtype=np.float32),(n,n),
                                   interpolation=cv2.INTER_CUBIC)
        wash=smooth((grove*np.clip(bloom,.25,1.9)-.055)/.24)*smooth((dz-.3)/2.4)
        glaze=np.dstack([mix@soil[:,:3],1.25*(mix@(1.-np.array(SHADOW)))*wash]).astype('f')
        # Thin coats multiply and level off well short of black. Trails keep
        # more of their light. Grain breaks up the rounding steps that would
        # ring a slow fade on dark soil, and leaves unshaded texels exact.
        across=(np.arange(t,dtype='f')+.5)*((n-1)/t)
        for top in range(0,t,256):
            band=paint[top:top+256]
            tone=cv2.remap(glaze,*np.meshgrid(across,across[top:top+256]),cv2.INTER_LINEAR)
            shade=(leaf[top:top+256]+tone[:,:,3])*(1.-band[:,:,3].astype('f')*(.4/255.))
            shade=.6*np.tanh(shade/.6)
            coat=band[:,:,:3]*np.exp(-shade[:,:,None]*tone[:,:,:3])
            coat+=.98*brush.random(shade.shape+(1,),dtype=np.float32)-.49
            band[:,:,:3]=np.rint(coat).astype('u1')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('dest',type=Path)
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    root=ROOT/'Content/Archipelago'
    plant(root/'Lantern.pni',args.dest)
    if args.publish:
        for k in ('Copse.pnf','Briar.pnf'):shutil.copyfile(args.dest/k,root/k)
