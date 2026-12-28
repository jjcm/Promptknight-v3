"""Editable eye performance from the same Sabin capture as the game.

Model lid shapes on the curved 3D sockets. A glTF weights channel per
surface preserves the action clock as well as playback when shuttling
through a clip in a DCC. Lids keep their own coloured and shaded lashes.
"""
from pathlib import Path
import numpy as np
import json
from gltf_tracks import basis
import eyeview,studio

def smooth(v):
    t=np.clip(v,0.,1.)
    return t*t*(3.-2.*t)
def linear(rgb):
    c=np.clip(rgb/255.,0.,1.)
    return np.where(c<.04045,c/12.92,((c+.055)/1.055)**2.40)

def patch_faces(columns,rows):
    q=np.arange(columns*rows).reshape(columns,rows)
    face=np.stack([q[:-1,:-1],q[:-1,1:],q[1:,:-1],q[1:,1:]],axis=2).reshape(-1,4)
    return face[:,[0,1,2,2,1,3]].ravel()

def patch(data,k,head,arc=.134):
    pts=data['pts'+k].astype('d')
    X,Y=pts.shape[:2]
    s,t=np.mgrid[0.:1.:complex(X),0.:1.:complex(Y)]
    u=.5-.5*np.cos(np.pi*s)
    right=np.gradient(pts,axis=0)
    right[0]=right[1];right[-1]=right[-2]
    down=np.gradient(pts,axis=1)
    down[0]=down[1];down[-1]=down[-2]
    norm=studio.normalize(studio.normalize(np.cross(right,down))+.065*data['forward'+k])
    center=np.array(data['tb'+k])
    alpha=4.*u*(1.-u)
    mid=.5*((1-u)*center[0].sum()+u*center[-1].sum())
    gap=np.maximum(.001,center[:,1:]-center[:,:1])
    bow=(mid+arc*alpha-center[:,:1])/gap
    seam=.63+.077*alpha
    seam+=np.minimum(2.*alpha,.8)*(np.clip(bow,.39,.812)-seam)
    return pts+head,norm,u,t,center,seam[:,0],data['forward'+k]

def sample2(field,x,y):
    cols,rows=field.shape[:2]
    i=np.floor(x).astype('i').clip(0,cols-2)
    j=np.floor(y).astype('i').clip(0,rows-2)
    u=(x-i)[...,None]
    v=(y-j)[...,None]
    a=field[i,j]*(1.-u)+field[i+1,j]*u
    b=field[i,j+1]*(1.-u)+field[i+1,j+1]*u
    return a*(1.-v)+b*v

def cornea(state,aim=(0.,0.)):
    p,n,u,t,edges,_,_=state
    # The UV bitmap is immutable in glTF. Move the internal rings of the
    # actual socket across its surface, fading displacement at the limbus.
    c,r=p.shape[:2]
    lower,upper=edges[:,0:1],edges[:,1:2]
    height=np.maximum(.001,upper-lower)
    y=lower+t*height
    dx=aim[0]*4.*u*(1.-u)
    tx=np.clip(u+dx,0.,1.)
    ix=np.arccos(1.-2.*tx)/np.pi*(c-1)
    a=np.interp(tx,u[:,0],lower[:,0])
    b=np.interp(tx,u[:,0],upper[:,0])
    h=np.maximum(.001,b-a)
    fade=4.*t*(1.-t)
    ty=np.clip(t+fade*((y-a)/h-t+aim[1]/np.maximum(.45,h)),0.,1.)
    iy=ty*(r-1)
    return sample2(p,ix,iy),studio.normalize(sample2(n,ix,iy))

def fold(state,top,width,shut):
    p,n,u,t,edges,seam,front=state
    H=u[:,0:1]
    c,r=p.shape[:2]
    # At rest both edges are tucked under the rim. Give the basis a thin
    # finite width to avoid degenerate faces in modelling applications.
    amount=max(.0003,shut)
    stop=amount*(seam[:,None]+.008) if top else 1.-amount*(1.-seam[:,None]+.008)
    F=np.linspace(0.,1.,17)[None,:]
    tv=stop*F if top else stop+(1.-stop)*F
    i=np.arange(c)[:,None]+np.zeros_like(tv)
    q=tv*(r-1)
    pos=sample2(p,i,q)
    normal=studio.normalize(sample2(n,i,q))
    bulge=(.011+.009*np.sin(F*np.pi)+(.003 if top else 0.))*np.sqrt(4.*H*(1.-H))
    return_edge=smooth((F if top else 1.-F)/.184)
    offset=bulge*return_edge+.006*(1.-return_edge) if shut else np.full_like(bulge,-.014)
    pos+=width*(.72*front+.28*normal)*offset[:,:,None]
    return pos,normal

def weighting(a,data,key,rows):
    idx=data['idx'+key].astype('i')
    w=data['w'+key].astype('d')
    take=np.rint(np.linspace(0,idx.shape[1]-1,rows)).astype('i')
    idx=idx[:,take].ravel()
    w=w[:,take].ravel()
    head=a.index['head']
    w=np.where(idx!=head,w,0.)
    joints=np.zeros((len(w),4),'u1')
    joints[:,0]=head
    joints[:,1]=np.where(w>0,idx,0)
    weight=np.zeros((len(w),4),'f')
    weight[:,0]=1.-w;weight[:,1]=w
    return joints,weight

DEPTH=np.array([0.,.12,.25,.40,.56,.72,.88,1.])
DIRECTIONS=np.array([[-.159,0],[.159,0],[0,-.159],[0,.159]])
def add_mesh(a,doc,acc,add,encode,home,lid):
    name='Eyelids' if lid else 'Corneas'
    names=['Close%03d'%round(d*100) for d in DEPTH[1:]] if lid else ['Left','Right','Up','Down']
    # One independently editable node for each material type. Use the same
    # joint order as the body so that the file imports with a single armature.
    obj=dict(name=name,primitives=[],weights=[0.]*len(names),extras=dict(targetNames=names))
    n=len(doc['nodes'])
    doc['nodes'].append(dict(mesh=len(doc['meshes']),skin=0,name=name))
    doc['scenes'][0]['nodes'].append(n)
    doc['meshes'].append(obj)
    report=json.loads((home/'socket.json').read_text())
    data=dict(np.load(home/'sockets.npz',allow_pickle=False))
    for side in range(2):
        k=str(side)
        smile='cheekR' in a.index
        state=patch(data,k,a.at('head'),.042 if smile else .134)
        width=report['eyes'][side]['width']
        color=None
        tex=None
        material=len(doc['materials'])
        if lid:
            doc['materials'].append(dict(name='Lids_'+k,pbrMetallicRoughness=dict(metallicFactor=0.,roughnessFactor=.65)))
        else:
            view=eyeview.surface(a,data,side)
            tex=view['uv']
            image=len(doc['images'])
            doc['images'].append(dict(bufferView=add(encode(view['tex'],'png')),mimeType='image/png'))
            texture=len(doc['textures'])
            doc['textures'].append(dict(source=image))
            doc['materials'].append(dict(name='Cornea_'+k,pbrMetallicRoughness=dict(
                  baseColorTexture=dict(index=texture),metallicFactor=0.,roughnessFactor=.272)))
            import led
            if led.panel(a):
                doc['materials'][-1].update(emissiveTexture=dict(index=texture),emissiveFactor=[1.,1.,1.])
        for upper in ([True,False] if lid else [None]):
            if lid:
                samples=[fold(state,upper,width,w) for w in DEPTH]
                shade=data['tone'+k][:,int(not upper)].astype(float)
                linear_edge=linear(shade)
                depth=np.linspace(0.,1.,17)
                power=depth if upper else 1.-depth
                edge=np.array([1.,.894,.102]) if upper else np.array([1.,.975,.28])
                if smile and upper:edge=np.array([.763,.891,.045])
                hue=np.interp(power,[0.,.865 if smile else .91,1.],edge)
                color=linear_edge[:,None,:]*hue[None,:,None]
            else:
                samples=[cornea(state,d) for d in np.vstack([[[0.,0.]],DIRECTIONS])]
            position,normal=samples[0]
            X,Y=position.shape[:2]
            j,w=weighting(a,data,k,Y)
            def vertex(p,extent=False):
                return acc(basis(p.reshape(-1,3))*.01,'VEC3',bounds=extent)
            def unit(p):
                return acc(basis(p.reshape(-1,3)),'VEC3')
            attributes=dict(POSITION=vertex(position,True),NORMAL=unit(normal),
                            JOINTS_0=acc(j,'VEC4',5121),WEIGHTS_0=acc(w,'VEC4'))
            if color is not None:attributes.update(COLOR_0=acc(color.reshape(-1,3),'VEC3'))
            if tex is not None:attributes.update(TEXCOORD_0=acc(tex,'VEC2'))
            target=[dict(POSITION=vertex(p-position,True),NORMAL=unit(t-normal)) for p,t in samples[1:]]
            obj['primitives'].append(dict(attributes=attributes,material=material,targets=target,
                    indices=acc(patch_faces(X,Y),'SCALAR',5125)))
            for delta in target:
                for use in delta.values():
                    doc['bufferViews'][doc['accessors'][use]['bufferView']]['target']=34962
    return n

def performance(name,track,film,actions):
    loop=int(track['loop'])
    count=len(track['poses'])
    duration=track['length']
    t=np.arange(count)*duration/(count-1+loop)
    values=np.zeros((count,3))
    if len(film):
        s=t*60.
        i=np.floor(s).astype('i')
        r=(s-i)[:,None]
        values=(1.-r)*film[i%len(film)]+r*film[(i+1)%len(film)]
        if loop:values*=smooth(np.minimum(t,duration-t)/.113)[:,None]
    if name in actions:values[:,0]=actions[name]
    if loop:values=np.vstack([values,values[0]])
    amount=np.clip(values[:,0],0.,1.)
    # Preserve neutral as the all-zero shape.
    j=np.arange(len(values))
    idx=np.clip(np.searchsorted(DEPTH,amount)-1,0,len(DEPTH)-2)
    f=(amount-DEPTH[idx])/(DEPTH[idx+1]-DEPTH[idx])
    close=np.zeros((len(j),len(DEPTH)))
    close[j,idx]=1.-f
    close[j,idx+1]=f
    aim=np.clip(values[:,1:]@DIRECTIONS.T/.159**2,0.,1.)
    return close[:,1:],aim

def export(a,doc,acc,add,encode,home,clips):
    if not (home/'sockets.npz').is_file():return
    capture=home/'performance.npy'
    actions=home/'shutter.npz'
    if not (capture.is_file() or actions.is_file()):return
    import ocular
    measured=ocular.performance(home)
    layers=dict(np.load(actions,allow_pickle=False)) if actions.is_file() else {}
    import expression_bake
    expression_bake.lids(a,layers,clips)
    lids=add_mesh(a,doc,acc,add,encode,home,True)
    pupil=add_mesh(a,doc,acc,add,encode,home,False)
    for animation in doc['animations']:
        name=animation['name']
        curves=performance(name,clips[name],measured,layers)
        for target,values in zip((lids,pupil),curves):
            sampler=len(animation['samplers'])
            points=acc(values.flatten(),'SCALAR')
            animation['channels'].append(dict(sampler=sampler,target=dict(node=target,path='weights')))
            animation['samplers'].append(dict(input=animation['samplers'][0]['input'],output=points,interpolation='LINEAR'))
        animation['extras']['eyeCapture']=dict(synchronized=name in layers,closeCamera=len(measured)>0)
