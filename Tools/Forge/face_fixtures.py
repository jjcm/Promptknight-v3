"""Compare an isolated facial test without overwriting a live export."""
from pathlib import Path
import argparse,json,hashlib,struct,zlib
import faceview,pose,secondary,ocular,export,pack

def build(test,tag,actor,glb=False,stage='cut'):
    base=faceview.actor(actor)
    folder=base.folder
    source_root=folder.parents[2]
    identifier=base.key
    if folder.parent.name=='Meshy':identifier+='_meshy'
    local=Path('Expressions')/actor
    if (local/test/'surface.npz').exists():a=pose.Actor(local/test)
    else:a=base
    bank=source_root/'runs'/identifier/stage
    source=source_root/'Art'/folder.parent.name/(base.key+'.glb')
    clips={p.stem:export.load_clip(a,bank,p.stem).as_track() for p in bank.glob('*.npz')}
    assert len(clips)==51,(identifier,bank)
    dest=Path('Tests')/tag
    dest.mkdir(exist_ok=True,parents=True)
    a,clips,report=secondary.resolve(a,clips)
    key='qa_'+actor
    if report:(dest/(key+'.secondary.json')).write_text(json.dumps(report,indent=2))
    import expression_bake
    a,clips,gesture=expression_bake.apply(a,clips,local)
    if gesture:(dest/(key+'.expression.json')).write_text(json.dumps(gesture,indent=2)+'\n')
    import stitch
    patches=stitch.stress(a,clips)
    if patches:(dest/(key+'.patches.json')).write_text(json.dumps(patches,indent=2)+'\n')
    import orbitshade
    orbitshade.prepare(a,local)
    body=pack.mesh_body(a,source,key)
    if glb:pack.editable(a,source,dest/(key+'.glb'),clips,local)
    payload=body+pack.contact_data(a)+pack.motion_data(a,clips)+ocular.packet(local,True,clips)
    data=pack.magic(a)+struct.pack('<I',len(payload))+zlib.compress(payload,3)
    (dest/(key+'.pns')).write_bytes(data)
    print(actor,len(a.names),len(data),hashlib.sha256(data).hexdigest()[:14],flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('study')
    p.add_argument('tag')
    p.add_argument('keys',nargs='+')
    p.add_argument('--glb',action='store_true')
    p.add_argument('--stage',default='cut')
    q=p.parse_args()
    for role in q.keys:build(q.study,q.tag,role,q.glb,q.stage)
