"""Editable glTF tracks. Shares the runtime's local quaternions, root translation,
contact phase and mounting geometry. Nothing is resampled at export.
"""
import numpy as np
from scipy.spatial.transform import Rotation
import arsenal
from pose import WEAPONS,MUZZLES

B=np.array([[0.,-1.,0.],[0.,0.,1.],[1.,0.,0.]])

def basis(x):
    return x@B.T

def rotations(x):
    r=Rotation.from_matrix(B@x@B.T).as_quat()
    flips=np.r_[1.,np.where((r[:-1]*r[1:]).sum(1)<0,-1.,1.)].cumprod()
    return flips[:,None]*r

def props(doc,acc,slots,fixtures):
    # All movable parts inherit the same gun local coordinates in the game
    # and in Blender. Hidden props remain zero scale in the bind pose.
    import mechanism
    def component(model,label):
        rgb=model['values'][:,:3]/255.
        color=np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)
        attr=dict(POSITION=acc(basis(model['v'])*.01,"VEC3",bounds=True),
                  NORMAL=acc(basis(model['n']),"VEC3"),
                  COLOR_0=acc(color,'VEC3'))
        geo=dict(attributes=attr,indices=acc(model['f'].ravel(),'SCALAR',5125),material=1)
        out=len(doc['meshes'])
        doc['meshes'].append(dict(name=label,primitives=[geo]))
        return out
    indices={}
    nodes=doc['nodes']
    for k in sorted(slots | set(range(5,5+len(fixtures)))):
        model,label=(arsenal.moving_part(k,0),WEAPONS[k]) if k<5 else fixtures[k-5]
        node=dict(name='Gear_'+label,mesh=component(model,label),scale=[0,0,0])
        indices[k]=len(nodes)
        doc['scenes'][0]['nodes'].append(indices[k])
        nodes.append(node)
        if k<5:
            node['children']=[len(nodes)]
            nodes.append(dict(name='Muzzle_'+label,translation=(.01*basis(MUZZLES[k])).tolist(),
                            extras=dict(socket="muzzle",forwardAxis="+Z")))
            for j,part in enumerate(['Cell','Slide']):
                name=part+'_'+label
                indices[k,j]=len(nodes)
                node['children'].append(len(nodes))
                mesh=component(arsenal.moving_part(k,j+1),name)
                nodes.append(dict(name=name,mesh=mesh,translation=[0.,0.,0.],
                             extras=dict(rail=(.01*basis(mechanism.TRAVEL[k,j])).tolist())))
    if indices:doc['materials'].append(dict(name="Enamel",pbrMetallicRoughness=dict(metallicFactor=.29,roughnessFactor=.42)))
    return indices

def animate(a,doc,acc,clips):
    slots={c['weapon'] for c in clips.values() if c.get('weapon',-1)>=0}
    mounted=a.kind in ('quadruped','ray','crawler','hover','serpent') and bool(slots)
    fixtures=[(arsenal.bracket(),'mount')] if mounted else []
    if mounted and a.kind=='ray':
        import cradle
        fixtures=cradle.hardware()
    if mounted and 'sockets' in a.aux.get('claws',{}):
        import pincer
        fixtures=pincer.hardware()
    gear=props(doc,acc,slots,fixtures)
    times={}
    doc['animations']=[]
    for key,track in sorted(clips.items(),key=lambda item:(item[0]!='idle',item[0])):
        samples=list(track['poses'])
        cycle=track.get('loop',False)
        if cycle:samples.append(samples[0])
        duration=float(track['length'])
        spec=(duration,len(samples))
        if spec not in times:times[spec]=acc(np.linspace(0,duration,len(samples)),'SCALAR',bounds=True)
        inputs=times[spec]
        channels=[]
        samplers=[]
        def curve(node,kind,points):
            idx=len(samplers)
            target=dict(node=node,path=kind)
            channels.append(dict(sampler=idx,target=target))
            out=acc(points,'VEC4' if kind=='rotation' else 'VEC3')
            samplers.append(dict(input=inputs,output=out,interpolation='LINEAR'))
        root=np.stack([p.p[0] for p in samples])
        curve(1,'translation',.01*basis(root))
        local=np.stack([p.local() for p in samples])
        for j in range(len(a.names)):
            curve(j+1,'rotation',rotations(local[:,j]))
        held=track.get('weapon',-1)
        if held>=0:
            curve(gear[held],'translation',.01*basis(np.stack([p.weapon for p in samples])))
            curve(gear[held],'rotation',rotations(np.stack([p.weaponR for p in samples])))
            curve(gear[held],'scale',np.repeat([[p.weaponS] for p in samples],3,axis=1))
            import mechanism
            movement=mechanism.timing(key,track)
            for j in range(2):
                offset=movement[:,j,None] if movement is not None else np.zeros((len(samples),1))
                curve(gear[held,j],'translation',.01*basis(mechanism.TRAVEL[held,j])*offset)
            if mounted:
                equipment=[arsenal.mounts(p) for p in samples]
                assert all(len(parts)==len(fixtures) for parts in equipment)
                for slot,mount in enumerate(zip(*equipment),5):
                    curve(gear[slot],'translation',.01*basis(np.stack([row[1] for row in mount])))
                    curve(gear[slot],'rotation',rotations(np.stack([row[2] for row in mount])))
                    curve(gear[slot],'scale',np.stack([row[3] for row in mount])[:,[1,2,0]])
        extras=dict(loop=bool(cycle),sourceFrames=len(track['poses']),
                    strideMetres=float(track.get('stride',0))*.01,
                    equipped=WEAPONS[held] if held>=0 else "",
                    contacts=track.get("contact",{}))
        if track.get("origin"):extras["motion"]=track["origin"]
        doc['animations'].append(dict(name=key,channels=channels,samplers=samplers,extras=extras))
