"""Import each exported GLB in a headless Blender session and compare playback
against the compressed in-game bundle. Never modifies the input files.
Blender --factory-startup -b --python-exit-code 1 --python Tools/verify-rigs.py -- Art/Rigs/*.glb
"""
from pathlib import Path
import bpy,sys,os,struct,io,json,zlib,math
import numpy as np
from mathutils import Matrix, Quaternion, Vector

WEAPONS=["pistol","smg","rifle","shotgun","sniper"]
TIPS=[(22,0,8),(37,0,9),(59,0,9),(64,0,9),(82,0,9)]
def point(v):return (-v.y,-v.x,v.z)
def xyz(x):
    return Vector((x[0],x[1],x[2]))

sys.path.insert(0,str(Path(__file__).resolve().parent/'Art'))
from night_bundle import bundle as load_bundle

def bundle(path):
    return load_bundle(path,xyz)

def read(bones,row):
    stream=io.BytesIO(row)
    def v():return xyz(struct.unpack("<3f",stream.read(12)))
    def q():
        x,y,z,w=struct.unpack("<4h",stream.read(8))
        return Quaternion((w/32767.,x/32767.,y/32767.,z/32767.)).normalized()
    root=v()
    p,r=[],[]
    for j,(name,parent,rest) in enumerate(bones):
        local=q()
        if not j:
            p.append(root)
            r.append(local)
        else:
            p.append(p[parent]+r[parent]@(rest-bones[parent][2]))
            r.append(r[parent]@local)
    return p,r,v(),q(),struct.unpack("<f",stream.read(4))[0]

def peg_bindings(path):
    """Re-find contact points on the compressed game surface independently."""
    f=io.BytesIO(zlib.decompress(path.read_bytes()[8:]))
    def u32():return struct.unpack('<I',f.read(4))[0]
    def label():return f.read(u32()).decode()
    key,title,kind,source=[label() for _ in range(4)]
    assert kind=='ray'
    span=struct.unpack('<3f',f.read(12))[1]
    skeleton=[(label(),struct.unpack('<i3f',f.read(16))) for _ in range(u32())]
    nv,ni=u32(),u32()
    data=f.read(56*nv)
    v=np.ndarray((nv,3),dtype='<f4',buffer=data,strides=(56,4))
    skin=np.frombuffer(data,dtype='u1').reshape(nv,56)
    x,y,z=(v-np.array(skeleton[0][1][1:])).T
    holders=[]
    fingers=[]
    for s in (-1,1):
        def at(fwd,side,area,gap,rise):
            cost=z+((x-fwd*span)**2+2.7*(s*y-side*span)**2)/(area*span)
            return int(np.argmin(cost+rise*np.maximum(0,gap*span-s*y)))
        palm=at(.035,.036,.054,.016,10.)
        holders.append(palm)
        tip=at(.084,.023,.04,.015,11.)
        rear=(abs(x-x[tip]+span*.026)<span*.006)&(abs(y-y[tip])<span*.01)
        if (x[tip]>=x[palm]+span*.03 and z[tip]<=min(-.057*span,z[palm]+.014*span) and
            s*y[tip]>=.014*span and rear.sum()>=4 and np.min(z[rear])-z[tip]>.004*span):
            fingers.append(tip)
    if len(fingers)==2 and abs(z[fingers[0]]-z[fingers[1]])<span*.017:holders=fingers
    for k in holders:
        yield Vector(v[k]),[(int(j),int(w)/255.) for j,w in zip(skin[k,48:52],skin[k,52:]) if w]

def check_pegs(bind,bones,p,r,base,orient,scale,gun):
    """Measure the ends of both piston rods, both clamps and the foot pins."""
    error=0.
    for (pos,weights),side,s in zip(bind,('L','R'),(-1,1)):
        foot=sum(((p[k]+r[k]@(pos-bones[k][2]))*w for k,w in weights),Vector())
        socket=base+orient@(Vector((6.2,s*3.2,8.34) if gun else (2.,s*1.84,5.1))*scale)
        def at(label,u=0.):
            obj=bpy.data.objects['Gear_'+label+'_'+side]
            return obj.matrix_world@Vector((0,-.01*u,0))*100.
        for a,b in [(at('Pin',-.5),Vector(point(socket))),
                    (at('Pin',.5),at('Socket')),(at('Cylinder',-.5),at('Socket')),
                    (at('Cylinder',.5),at('Knuckle')),(at('Rod',-.5),at('Knuckle')),
                    (at('Rod',.5),at('Stirrup')),(at('Stirrup'),Vector(point(foot)))]:
            error=max(error,(a-b).length)
    return error

def check_handles(sockets,p,r,center,q,scale,tips):
    """Track both fitted claw sockets and both ends of the telescoping rods."""
    def position(label,offset=0.):
        obj=bpy.data.objects['Gear_'+label]
        return obj.matrix_world@Vector((0.,-.01*offset,0.))*100.
    mismatch=0.
    pts=[]
    for side in 'RL':
        j=tips[side]
        x,y,z,radius=sockets[side]
        hand=p[j]+r[j]@Vector((x,y,z))
        pts.append(hand)
        for u in (-1.5,0.,1.5):
            pin=hand+r[j]@Vector((radius*u,0.,0.))
            mismatch=max(mismatch,(position('handle'+side,u)-Vector(point(pin))).length)
    pivot=center+q@(Vector((-.68,0.,.2))*scale)
    for name,a,b in [('axle',pts[0],pts[1]),('stem',.5*(pts[0]+pts[1]),pivot)]:
        half=.5*(b-a).length/((b-a).length+1.25)
        for loc,u in ((a,-half),(b,half)):
            mismatch=max(mismatch,(position(name,u)-Vector(point(loc))).length)
    return mismatch

def play(name):
    for ob in [*bpy.data.objects,*bpy.data.shape_keys]:
        player=ob.animation_data
        if player is None:continue
        player.action=None
        track=player.nla_tracks.get(name)
        if track and len(track.strips):
            strip=track.strips[0]
            player.action=strip.action
            player.action_slot=strip.action_slot
        elif ob.name.startswith("Gear_"):ob.scale=(0.,0.,0.)

def inspect(path):
    key=path.stem
    pns=path.with_suffix(".pns")
    if not pns.exists():pns=Path("Content/Wardrobe")/(key+".pns")
    sockets={}
    k,n,bones,clips,events,gaze,drives=load_bundle(pns,xyz,sockets=sockets)
    assert key==k
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.render.fps=60
    bpy.ops.import_scene.gltf(filepath=str(path.resolve()),disable_bone_shape=True)
    armature=next(o for o in bpy.data.objects if o.type=='ARMATURE')
    body=max((o for o in bpy.data.objects if o.type=='MESH' and o.find_armature()==armature),key=lambda ob:len(ob.data.vertices))
    assert len(armature.data.bones)==len(bones) and len(body.data.vertices)==n
    assert set(clips)==set(bpy.data.actions.keys()),set(clips)^set(bpy.data.actions.keys())
    report={}
    eyes=bool(events or len(gaze))
    eye_samples=0
    eye_error=0.
    pegs=list(peg_bindings(pns)) if 'Gear_Stirrup_L' in bpy.data.objects else []
    peg_samples=0
    peg_error=0.
    assert bool(sockets)==('Gear_handleR' in bpy.data.objects)
    # Each extra walking pair inserts six bones before the claws.
    names=[bone[0] for bone in bones]
    tips={side:names.index('claw'+side) for side in sockets}
    if sockets:assert len(tips)==2 and len(set(tips.values()))==2
    grasp_samples=0
    grasp_error=0.
    gear_error=0.
    gear_samples=0
    if eyes:
        lid=bpy.data.shape_keys['Eyelids']
        lens=bpy.data.shape_keys['Corneas']
        depth=np.array([.12,.25,.40,.56,.72,.88,1.])
        assert len(lid.key_blocks)==len(depth)+1 and len(lens.key_blocks)==5
    for name,(seconds,gun,loop,rows) in sorted(clips.items()):
        play(name)
        count=len(rows)
        worst=weapon=0.
        samples=sorted({0,int(.24*count),int(.61*count),count-1})
        if name in drives:
            samples=sorted(set(samples)|set(np.flatnonzero(drives[name].max(1)>.002).tolist()))
        if name in events:
            moving=np.where(events[name]>.001)[0]
            strong=np.argsort(abs(events[name]-.5))[:2]
            samples=sorted(set(samples)|{int(i) for i in np.r_[moving[::4],strong,events[name].argmax()]})
        for i in samples:
            # Direct actions use the time of their own first key. Blender may
            # offset the containing NLA strip by one frame when importing.
            offset=armature.animation_data.action.frame_range[0]
            t=offset+60.*float(seconds)*i/(count if loop else count-1)
            scene.frame_set(int(t),subframe=t-int(t))
            if eyes:
                level=depth@np.array([b.value for b in list(lid.key_blocks)[1:]])
                position=np.array([b.value for b in list(lens.key_blocks)[1:]])@np.array([[-.159,0],[.159,0],[0,-.159],[0,.159]])
                actual=np.r_[level,position]
                x=t-offset
                if len(gaze):
                    sample=(1.-x%1.)*gaze[int(x)%len(gaze)]+(x%1.)*gaze[(int(x)+1)%len(gaze)]
                    if loop:
                        fade=np.clip(min(x/60.,seconds-x/60.)/.113,0.,1.)
                        sample*=fade*fade*(3.-2.*fade)
                else:sample=np.zeros(3)
                if name in events:sample[0]=events[name][i]
                change=float(np.max(abs(sample-actual)))
                if change>.0023 and change>eye_error:print('FACE DIFFERENCE',name,i,actual.round(4),sample.round(4))
                eye_error=max(eye_error,change)
                eye_samples+=1
            j,r,m,Q,S=read(bones,rows[i])
            for k,(joint,_,_) in enumerate(bones):
                v=armature.matrix_world@armature.pose.bones[joint].head*100.
                error=(v-Vector(point(j[k]))).length
                if error>worst:worst=error
            if gun>=0:
                tip=bpy.data.objects["Muzzle_"+WEAPONS[gun]].matrix_world.translation*100.
                goal=m+Q@(S*Vector(TIPS[gun]))
                weapon=max(weapon,(tip-Vector(point(goal))).length)
                if sockets:
                    grasp_error=max(grasp_error,check_handles(sockets,j,r,m,Q,S,tips))
                    grasp_samples+=2
                if pegs:
                    peg_error=max(peg_error,check_pegs(pegs,bones,j,r,m,Q,S,gun))
                    peg_samples+=2
                if drives:
                    offset=drives[name][i] if name in drives else np.zeros(2)
                    for j,item in enumerate(('Cell','Slide')):
                        part=bpy.data.objects[item+'_'+WEAPONS[gun]]
                        local=Vector(part['rail'])*float(offset[j])
                        expected=part.parent.matrix_world@Vector((local.x,-local.z,local.y))
                        error=(part.matrix_world.translation-expected).length*100.
                        gear_error=max(gear_error,error)
                        gear_samples+=1
        report[name]=dict(samples=len(samples),joint_error_cm=round(worst,6),muzzle_error_cm=round(weapon,6))
        if worst>.034 or weapon>.034:
            print("FAIL",key,name,round(worst,4),round(weapon,4),flush=True)
    result=dict(id=key,blender=bpy.app.version_string,joints=len(bones),vertices=n,tracks=report)
    if sockets:
        result['handles']=dict(samples=grasp_samples,maximum_error_cm=round(grasp_error,6))
        print('HANDLES',key,grasp_samples,round(grasp_error,6),flush=True)
        assert grasp_samples and grasp_error<.034
    if pegs:
        result['cradle']=dict(samples=peg_samples,maximum_error_cm=round(peg_error,6))
        print('STIRRUPS',key,peg_samples,round(peg_error,6),flush=True)
        assert peg_samples and peg_error<.05
    if drives:
        result['mechanisms']=dict(samples=gear_samples,maximum_error_cm=round(gear_error,6),tracks=sorted(drives))
        print('ACTION',key,gear_samples,round(gear_error,6),flush=True)
        assert gear_error<.008
    if eyes:
        result['facial']=dict(samples=eye_samples,maximum_normalized_error=round(eye_error,6),timed=sorted(events))
        print('LIDS',key,eye_samples,'samples',round(eye_error,6),sorted(events),flush=True)
        assert eye_error<.0023
    peaks=[max(v[field] for v in report.values()) for field in ["joint_error_cm","muzzle_error_cm"]]
    print("CHECK",key,len(report),"actions",len(bones),"joints",*peaks,flush=True)
    out=Path(os.getenv("NIGHT_RIG_REPORT","Saved/QA/Blender"))
    out.mkdir(parents=True,exist_ok=True)
    (out/(key+'.json')).write_text(json.dumps(result,indent=2)+"\n")
    return max(peaks)<.034
files=[Path(p) for p in sys.argv[sys.argv.index('--')+1:]]
if not files:raise ValueError("Pass at least one GLB")
if not all([inspect(p) for p in files]):raise ValueError("Blender playback did not match the game animation")
