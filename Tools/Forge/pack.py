"""Create a streamable, versioned Unreal wardrobe package and an editable skinned GLB.
No executable files or provider credentials are included. The client only needs the bundle.
"""
import argparse,hashlib,io,json,struct,zlib,os
from pathlib import Path
import numpy as np
import cv2
import trimesh
from PIL import Image
from scipy.spatial.transform import Rotation
import pose,finish
from pose import WEAPONS
from camera import role_for

def u32(f,x):
    f.write(struct.pack('<I',x))
def string(f,s):
    b=s.encode('utf-8')
    u32(f,len(b))
    f.write(b)
def piece(f,b):
    u32(f,len(b))
    f.write(b)
def data(f,v,dtype='<f4'):
    a=np.asarray(v,dtype=dtype)
    if not np.isfinite(a).all():raise ValueError('Bad pose or vertex')
    f.write(a.tobytes())

def source_maps(a,source):
    glb=trimesh.load_scene(source,process=False).to_geometry()
    mat=glb.visual.material
    rgb=np.array(mat.baseColorTexture.convert('RGB'))
    h,w=rgb.shape[:2]
    assert h==w and w in (1024,2048,4096)
    orm=np.array(mat.metallicRoughnessTexture.convert('RGB').resize((w,h)))
    dense=source.parent/'Dense'
    relief=dense/(source.stem+'_Relief.png')
    if relief.exists():
        normal=np.array(Image.open(relief).convert('RGB'))
        _,_,detail,base=finish.profiles(a)
        normal=finish.grain(normal,detail,base)
        occlusion=np.array(Image.open(dense/(source.stem+'_Irradiance.png')).convert('RGB'))
        rgb=np.clip(rgb.astype(np.float32)*(.855+.175*occlusion[:,:,0:1]/255.),0,255).astype(np.uint8)
    elif mat.normalTexture:
        normal=np.array(mat.normalTexture.convert('RGB').resize((w,h)))
    else:
        normal=np.full_like(rgb,128)
        normal[:,:,2]=255
    # UE tangents use +V, glTF's tangent-space green uses -V.
    surface=np.empty((h,w,4),np.uint8)
    surface[:,:,0]=normal[:,:,0]
    surface[:,:,1]=255-normal[:,:,1]
    surface[:,:,2]=np.clip(orm[:,:,1].astype(float)*.76+42,53,240)
    # Stylized metals need diffuse fill in open shade. Painted fabrics must
    # not reflect like metal even if the source predicts a glossy blue coat.
    metal=orm[:,:,2].astype(float)
    metal*=.69 if a.spec.get('metal',False) or any(s in a.spec['prompt'].lower() for s in ['armor','metal','robot','steel','chrome','mech']) else .22
    surface[:,:,3]=np.clip(metal,0,225)
    return rgb,surface

def textures(a,source):
    if hasattr(a,'_ornament'):return a._ornament
    import orbitshade,topknot,eyecaps
    repair=a.folder/'felt.npy'
    if repair.exists():
        rgb=a.surface()['tex']
        surface=np.load(repair,allow_pickle=False)
        assert surface.dtype==np.uint8 and surface.shape==(*rgb.shape[:2],4)
        return eyecaps.shade(a,topknot.shade(a,orbitshade.soften(a,rgb,surface)),surface),surface
    rgb,surface=source_maps(a,source)
    h,w=rgb.shape[:2]
    coat=a.folder/'undercoat.json'
    if coat.exists():
        trim=json.loads(coat.read_text())
        rows=trim["rows"]
        assert 0<rows<h//2 and a.surface()['tex'].shape==rgb.shape
        rgb=np.vstack((cv2.resize(rgb,(w,h-rows),interpolation=cv2.INTER_AREA),a.surface()['tex'][-rows:]))
        fur=np.full((rows,w,4),[128,128,207,1],dtype=np.uint8)
        if 'bearing' in trim:
            patch=trim['bearing']
            start=patch['offset']-(h-rows)
            fur[start:start+patch['height'],:,2:]=[108,157]
        surface=np.vstack((cv2.resize(surface,(w,h-rows),interpolation=cv2.INTER_AREA),fur))
    return eyecaps.shade(a,topknot.shade(a,orbitshade.soften(a,rgb,surface)),surface),surface

def encoded(arr,mode):
    stream=io.BytesIO()
    if mode=='png':Image.fromarray(arr).save(stream,'PNG',compress_level=4)
    else:Image.fromarray(arr).save(stream,'JPEG',quality=96,subsampling=0)
    return stream.getvalue()

def stance_slots(a):
    if a.kind!='crawler':return 4
    n=len(a.aux['feet'])
    if n==4 and a.aux['pairs']==2 and 'claws' in a.aux:
        import chela,crawler_brief,carapace
        if (crawler_brief.four_feet(a.spec) and a.aux['feet']==carapace.tip_names(2)
            and len(a.names)==22 and a.names[-6:]==chela.names('R')+chela.names('L')
            and list(a.parent[-6:])==[0,16,17,0,19,20]):
            return 8
        raise ValueError('Four-foot crawlers require the offline reader study')
    if n not in (6,8,10) or 2*a.aux['pairs']!=n:
        raise ValueError('Unexpected walking contact count')
    return 10 if n==10 else 8


def magic(a,fitting=False):
    # The size of the contact table is part of each track's binary
    # layout. Old versions keep their original stride indefinitely.
    return {4:(b'PNS5',b'PNF1'),8:(b'PNS6',b'PNF2'),10:(b'PNS7',b'PNF3')}[stance_slots(a)][fitting]


def contact_data(a):
    import feet
    # A small directional hull for each sole transfers shoe geometry into
    # the runtime ground solver. Avoid a single offset shared across skins.
    if a.kind=='biped':parts=[('ankle'+s,('toe'+s,)) for s in 'RL']
    elif a.kind=='quadruped':parts=[(leg+s,()) for leg in ['front','back'] for s in 'RL']
    elif a.kind=='crawler':parts=[(pad,()) for pad in a.aux['feet']]
    else:parts=[]
    f=io.BytesIO()
    if a.kind=='crawler':data(f,[a.aux['dorsal']])
    data(f,a.aux.get('gripArms',[0,7]),'<i4')
    u32(f,len(parts))
    for name,tips in parts:
        sole=feet.get_sole(a,name,tips)
        normals=np.array([[np.sin(p),np.sin(r)*np.cos(p),np.cos(r)*np.cos(p)]
                          for p in np.linspace(-1.5,1.5,21) for r in np.linspace(-.69,.69,9)])
        verts=sole.hull[np.unique(np.argmin(sole.hull@normals.T,axis=0))]
        u32(f,a.index[name])
        u32(f,len(verts))
        data(f,verts)
    return f.getvalue()

def mesh_body(a,source,key):
    finish.prepare(a)
    f=io.BytesIO()
    m=a.surface()
    string(f,key)
    string(f,a.spec['name'])
    string(f,a.kind)
    string(f,source.parent.name)
    data(f,a.size)
    u32(f,len(a.names))
    for i,n in enumerate(a.names):
        string(f,n)
        data(f,a.parent[i],'<i4')
        data(f,a.p[i])
    u32(f,len(m['v']))
    u32(f,m['f'].size)
    import influences
    w=influences.quantize(a)
    assert w.min()>=0 and w.max()<=255
    base=np.column_stack((m['v'],m['n'],m['tan'],m['uv'])).astype('<f4')
    assert np.isfinite(base).all() and np.isfinite(w).all()
    interleaved=np.column_stack((base.view('u1'),m['joints'],w.astype('u1')))
    assert interleaved.shape[1]==56
    data(f,interleaved,'u1')
    data(f,m['f'],'<u4')
    rgb,maps=textures(a,source)
    if os.environ.get('NIGHT_REPACK')=='1' and max(rgb.shape[:2])>1536:
        # Keep the UV coordinates, colors and material channels in register.
        h,w=rgb.shape[:2]
        ratio=1536/max(w,h)
        size=(max(1,round(w*ratio)),max(1,round(h*ratio)))
        rgb=cv2.resize(rgb,size,interpolation=cv2.INTER_AREA)
        maps=cv2.resize(maps,size,interpolation=cv2.INTER_AREA)
    piece(f,encoded(rgb,'jpg'))
    piece(f,encoded(maps,'png'))
    return f.getvalue()

def editable(a,source,destination,clips=None,face=None):
    finish.prepare(a)
    # The skeleton uses translations relative to each parent. Rotations are
    # applied as deltas to the measured bind pose, identical to the game.
    m=a.surface()
    doc={'asset':{'version':'2.0','generator':'PromptKnight / Sabin'},
         'scene':0,'scenes':[{'nodes':[0,1]}],'nodes':[{'mesh':0,'skin':0,'name':a.spec['name']}],
         'buffers':[{}],'bufferViews':[],'accessors':[]}
    blob=bytearray()
    def add(b):
        while len(blob)%4:blob.append(0)
        idx=len(doc['bufferViews'])
        doc['bufferViews'].append(dict(buffer=0,byteOffset=len(blob),byteLength=len(b)))
        blob.extend(b)
        return idx
    def acc(data,typ,component=5126,bounds=False):
        store=np.asarray(data,{5126:'<f4',5125:'<u4',5121:'u1'}[component])
        obj=dict(bufferView=add(store.tobytes()),componentType=component,count=len(store),type=typ)
        if bounds:obj.update(min=np.atleast_1d(store.min(0)).tolist(),max=np.atleast_1d(store.max(0)).tolist())
        idx=len(doc['accessors'])
        doc['accessors'].append(obj)
        return idx
    to_gl=lambda x:x[..., [1,2,0]]*[-1,1,1]
    for i,n in enumerate(a.names):
        node=dict(name=n,translation=(to_gl(a.rel[i])*.01).tolist())
        children=(np.where(a.parent==i)[0]+1).tolist()
        if children:node['children']=children
        doc['nodes'].append(node)
    inverse=np.tile(np.eye(4),(len(a.names),1,1))
    inverse[:,3,:3]=-to_gl(a.p)*.01
    doc['skins']=[{'inverseBindMatrices':acc(inverse,'MAT4'),'joints':list(range(1,len(a.names)+1)),'skeleton':1}]
    used=np.where(m['weights']>0.,m['joints'],0)
    tangent=np.column_stack([to_gl(m['tan'][:,:3]),-m['tan'][:,3]])
    attrib=dict(POSITION=acc(to_gl(m['v'])*.01,'VEC3',bounds=True),NORMAL=acc(to_gl(m['n']),'VEC3'),
                TANGENT=acc(tangent,'VEC4'),TEXCOORD_0=acc(m['uv'],'VEC2'),
                JOINTS_0=acc(used,'VEC4',5121),WEIGHTS_0=acc(m['weights'],'VEC4'))
    doc['meshes']=[dict(primitives=[dict(attributes=attrib,indices=acc(m['f'].ravel(),'SCALAR',5125),material=0)])]
    rgb,surface=textures(a,source)
    xy=surface[:,:,:2].astype(float)/127.5-1
    normal=np.dstack((surface[:,:,0],255-surface[:,:,1],np.rint((np.sqrt(np.maximum(0,1-(xy**2).sum(2)))+1)*127.5).astype(np.uint8)))
    mr=np.dstack((np.full_like(surface[:,:,0],255),surface[:,:,2:]))
    doc['images']=[dict(bufferView=add(encoded(im,'png')),mimeType='image/png') for im in (rgb,normal,mr)]
    doc['textures']=[dict(source=i) for i in range(3)]
    doc['materials']=[dict(pbrMetallicRoughness=dict(baseColorTexture={'index':0},metallicRoughnessTexture={'index':2}),
                            normalTexture={'index':1})]
    if clips:
        import gltf_tracks
        gltf_tracks.animate(a,doc,acc,clips)
        if face is not None:
            import gltf_eyes
            gltf_eyes.export(a,doc,acc,add,encoded,face,clips)
    for mesh in doc['meshes']:
        for part in mesh['primitives']:
            for index in part['attributes'].values():
                doc['bufferViews'][doc['accessors'][index]['bufferView']]['target']=34962
            doc['bufferViews'][doc['accessors'][part['indices']]['bufferView']]['target']=34963
    while len(blob)%4:blob.append(0)
    doc['buffers'][0]['byteLength']=len(blob)
    js=json.dumps(doc,separators=(',',':')).encode()
    js+=b' '*(-len(js)%4)
    with destination.open('wb') as f:
        f.write(struct.pack('<4sIIII',b'glTF',2,28+len(js)+len(blob),len(js),0x4E4F534A))
        f.write(js)
        f.write(struct.pack('<II',len(blob),0x004E4942))
        f.write(blob)

def quantize_quats(matrices):
    q=Rotation.from_matrix(np.reshape(matrices,(-1,3,3))).as_quat()
    q=np.where(q[:,3:]<0,-q,q)
    return np.round(q*32767).astype('<i2')
def motion_data(a,clips,swing=b'',swing_record=None,body_size=0):
    stream=io.BytesIO()
    u32(stream,len(clips))
    for name,track in clips.items():
        poses=track['poses']
        string(stream,name)
        u32(stream,len(poses))
        data(stream,[track['length'],track.get('stride',0.)])
        data(stream,[track.get('weapon',-1),int(track.get('loop',False))],'<i4')
        c=track.get('contact',{})
        parts=['right','left'] if a.kind=='biped' else ['frontR','frontL','backR','backL']
        if a.kind=='crawler':parts=a.aux['feet']
        duty=c.get('duty',0.)
        for j in range(stance_slots(a)):
            if j>=len(parts):data(stream,[0.,0.])
            else:
                pad=parts[j]
                data(stream,[c.get(pad,0.),duty.get(pad,0.) if isinstance(duty,dict) else duty])
        for p in poses:
            data(stream,p.p[0])
            data(stream,quantize_quats(p.local()),'<i2')
            data(stream,p.weapon if p.weapon is not None else [0,0,0])
            data(stream,quantize_quats(p.weaponR),'<i2')
            data(stream,p.weaponS)
    import mechanism
    if swing and swing_record is not None:
        swing_record['channel']={'offset':body_size+stream.tell(),'bytes':len(swing)}
    extra=b''
    if 'sockets' in a.aux.get('claws',{}):
        import pincer
        extra=pincer.packet(a)
    return stream.getvalue()+swing+mechanism.packet(clips)+extra
def rehearsal(a):
    # Temporary animation diagnostics for the importer. Not exported to the accepted library.
    clips={}
    for key,g,speed in [('idle',-1,0),('walk',-1,1),('run',-1,2)]+[(gun,j,0) for j,gun in enumerate(WEAPONS)]:
        poses=[pose.sample(a,j/40,speed=speed,idle=np.sin(j*np.pi/20)*.57,g=g,aim=.71) for j in range(40)]
        clips[key]=dict(poses=poses,loop=True,length=[3.3,1.,.65][speed],stride=[0,128,279][speed],weapon=g)
    return clips

def encode_packet(version,raw,limit,*,repack=False):
    """Try stronger lossless compression before asking for a smaller texture."""
    header=version+struct.pack('<I',len(raw))
    data=zlib.compress(raw,9 if repack else 3)
    if not repack and len(header)+len(data)>limit:
        candidate=zlib.compress(raw,9)
        if len(candidate)<len(data):
            data=candidate
    return header+data


def bundle(folder,out,clips,keep_glb=False,cache=False,identifier=None,swing=b'',swing_record=None,travel=b''):
    key=identifier or role_for(folder)
    import stock_reference
    a=stock_reference.actor(folder,Path('runs')/key/'ref')
    source=Path('Art')/folder.parent.name/(folder.name+'.glb')
    out.mkdir(exist_ok=True,parents=True)
    import secondary
    a,clips,chains=secondary.resolve(a,clips)
    if chains:
        cache=False
        (out/(key+'.secondary.json')).write_text(json.dumps(chains,indent=2))
    import digits
    a,clips,fingers=digits.bake(a,clips)
    if fingers:
        (out/(key+'.digits.json')).write_text(json.dumps(fingers,indent=2))
        cache=False
    import sleeve_roll
    a,clips,roll=sleeve_roll.bake(a,clips)
    if roll:
        (out/(key+'.roll.json')).write_text(json.dumps(roll,indent=2))
        cache=False
    adjustment=None
    if len(clips)==51 and a.kind in ('biped','quadruped','crawler'):
        # Fit the body in its final finger and sleeve poses before
        # baking the invariant head and body masses for facial motion.
        import tension,pendant
        adjustment=tension.fit(a,list(clips.values()),mount=pendant.locate(a))
        (out/(key+'.tension.json')).write_text(json.dumps(adjustment,indent=2)+'\n')
        cache=False
    import expression_bake
    a,clips,gesture=expression_bake.apply(a,clips,Path('Expressions')/key)
    if gesture:
        (out/(key+'.expression.json')).write_text(json.dumps(gesture,indent=2)+'\n')
        cache=False
    import handplant,stitch
    handplant.seat_fingers(a,clips)
    patches=stitch.stress(a,clips)
    if patches:
        (out/(key+'.patches.json')).write_text(json.dumps(patches,indent=2)+'\n')
        # The actor may have the same poses but a different edit or fitted grip.
        # Keep clip-specific connectivity out of preview cache entries.
        cache=False
    import orbitshade
    expression=Path("Expressions")/key
    makeup=False
    if (expression/'performance.npy').exists() or (expression/'shutter.npz').exists():
        makeup=orbitshade.prepare(a,expression)
    import pendant
    clips,ornament=pendant.install(a,clips,source)
    if ornament:
        (out/(key+'.pendant.json')).write_text(json.dumps(ornament,indent=2)+'\n')
        cache=False
    if gesture and hasattr(a,'_smiles'):
        import mouth_surface
        smile=mouth_surface.install(a,clips,source,gesture)
        if smile:
            gesture['mouth']=smile
            (out/(key+'.expression.json')).write_text(json.dumps(gesture,indent=2)+'\n')
    if a.kind=='crawler':
        import feelers
        repair=feelers.install(a,source)
        if repair:
            cache=False
            (out/(key+'.feelers.json')).write_text(json.dumps(repair,indent=2,allow_nan=False)+'\n')
    case=None
    if a.kind=='biped':
        # Also support an older fitting whose source film, painted hand
        # anchors and face tracks must keep their original vertex indices.
        import groundprint,socket_plate,topknot
        band=topknot.ribbon(a,source)
        if band:
            chains[0]['ribbon']=band
            (out/(key+'.secondary.json')).write_text(json.dumps(chains,indent=2))
        joint=socket_plate.apply(a)
        if joint:
            cache=False
            (out/(key+'.coupling.json')).write_text(json.dumps(joint,indent=2)+'\n')
        repair=groundprint.separate(a.surface())
        if repair:
            cache=False
            if hasattr(a,'soles'):del a.soles
            (out/(key+'.heel.json')).write_text(json.dumps(repair,indent=2)+'\n')
        if len(clips)==51:
            import lining
            patch=lining.apply(a,expression,clips)
            if patch:
                cache=False
                (out/(key+'.lining.json')).write_text(json.dumps(patch,indent=2,allow_nan=False)+'\n')
        if 'drape' in a.aux:
            import drape
            fold=drape.install(a,clips,quantize_quats)
            if fold:
                cache=False
                (out/(key+'.drape.json')).write_text(json.dumps(fold,indent=2,allow_nan=False)+'\n')
        if 'case' in a.aux.get('torso',{}):
            import appliance
            case=appliance.apply(a,source,clips)
            if case:
                cache=False
        if 'wing_mount' in a.aux.get('torso',{}):
            import wing_cover
            layer=wing_cover.apply(a,clips,quantize_quats)
            if layer:
                from production_checkpoint import write
                write(out/(key+'.wing.json'),layer)
                cache=False
    if len(clips)==51 and 'rear_center' in (a.aux.get('torso') or {}):
        import rear_contact
        from production_checkpoint import write
        review=rear_contact.verify_packet(a,clips,quantize_quats)
        write(out/(key+'.ground.json'),review)
        if review['blockers']:raise ValueError('Rear contact failed packed motion review')
    # A size retry must actually resize the texture. Leave the original
    # full-size cache untouched for subsequent exports.
    repack=os.environ.get('NIGHT_REPACK')=='1'
    cached=folder/'body.bin'
    # The original cached bodies used split chart normals. A digest prevents
    # stale shading, bone counts or labels after a restore or re-bind.
    stamp=folder/'body.version'
    inputs=[folder/'surface.npz',folder/'rig.json',source,Path(__file__),Path(finish.__file__),Path(secondary.__file__)]
    inputs+=[p for p in [folder/'trim.npy',folder/'undercoat.json',folder/'felt.npy'] if p.is_file()]
    inputs+=sorted((source.parent/'Dense').glob(source.stem+'_*.png'))
    signature=hashlib.sha256(key.encode())
    for path in inputs:
        with path.open('rb') as f:signature.update(hashlib.file_digest(f,'sha256').digest())
    cache=cache and not makeup and stamp.is_file() and stamp.read_text()==signature.hexdigest()
    if not repack and cached.exists() and cache:
        body=cached.read_bytes()
    else:
        body=mesh_body(a,source,key)
        if not repack and not hasattr(a,'_ornament') and not adjustment and not patches and not makeup and not gesture and not ornament and not fingers and not getattr(a,'_fitted_plate',False):
            cached.write_bytes(body)
            stamp.write_text(signature.hexdigest())
    if keep_glb:
        editable(a,source,out/(key+'.glb'),clips,Path('Expressions')/key)
    if swing and a.kind=='biped':
        import hammer_seat
        swing,seat=hammer_seat.finished(a,swing,clips,compact=bool((swing_record or {}).get('compact_grip')),
                                       windup='windup_pitch_rad' in (swing_record or {}),
                                       solo=(swing_record or {}).get('one_hand'),
                                       imperfect=bool((swing_record or {}).get('imperfection')))
        if swing_record is not None:
            swing_record['grip']=seat
            swing_record['performance']=seat['performance']
    header=body+contact_data(a)
    raw=header+motion_data(a,clips,swing,swing_record,len(header))+travel
    path=Path('Expressions')/key
    eyes=b''
    if (path/'performance.npy').is_file() or (path/'shutter.npz').is_file():
        import ocular
        eyes=ocular.packet(path,clips=clips,actor=a)
    if len(clips)==51:
        socket=path/'socket.json'
        expected=socket.is_file() and json.loads(socket.read_bytes())['enabled']
        if bool(eyes)!=expected:raise ValueError('Eye controls differ from the fitted portrait')
        if eyes:
            # Fit-time visibility predates the expression bake, moving
            # ornaments and mesh edits. Check the final weighted result.
            import eye_visibility
            from production_checkpoint import write
            report=eye_visibility.export_review(a,clips,path,quantize_quats)
            write(out/(key+'.aperture.json'),report)
            if report['hidden'] or report['detached']:
                raise ValueError('Final facial motion obscures or detaches an eye')
    if case:
        # The original motion audit is on the unmodified bind. Record
        # post-fit geometry separately, against the bytes the game reads.
        from production_checkpoint import write
        case['package']=appliance.export_review(a,clips,quantize_quats)
        write(out/(key+'.case.json'),case)
        if case['package']['blockers']:
            raise ValueError('Repaired shell failed its final stretch check')
    raw+=eyes
    from courier import LIMITS
    payload=encode_packet(magic(a),raw,LIMITS['result'],repack=repack)
    temp=out/(key+'.partial')
    temp.write_bytes(payload)
    temp.replace(out/(key+'.pns'))
    print(key,len(payload),'bytes',len(clips),'tracks',hashlib.sha256(payload).hexdigest()[:12],flush=True)
    return len(a.names)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folders',type=Path,nargs='+')
    p.add_argument('--glb',action='store_true')
    p.add_argument('--review',action='store_true')
    p.add_argument('--out',type=Path,default=Path('export'))
    args=p.parse_args()
    for folder in args.folders:
        bundle(folder,args.out,rehearsal(pose.Actor(folder)) if args.review else {},args.glb)
