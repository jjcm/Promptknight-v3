"""Export an isolated QA combination of finished takes and edits for matrix tests."""
from pathlib import Path
import struct,zlib,re,json,sys
import pack,pose,export

def preview(name,role):
    assert re.fullmatch('[a-z0-9_]{3,24}',name)
    assert re.fullmatch('[a-z0-9_]{2,48}',role)
    root=Path('runs')/role
    a=pose.Actor(json.loads((Path('assets')/role/'creature.json').read_text())['bind'])
    key='qa_'+role
    clips={}
    for p in sorted((root/'cut').glob('*.npz')):
        folder=root/name if (root/name/p.name).is_file() else p.parent
        clip=export.load_clip(a,folder,p.stem)
        clips[p.stem]=clip.as_track()
    assert len(clips)==51
    out=Path('Tests')/name/'Fixtures'
    out.mkdir(parents=True,exist_ok=True)
    body=pack.mesh_body(a,Path('Art')/a.folder.parent.name/(a.folder.name+'.glb'),key)
    payload=body+pack.contact_data(a)+pack.motion_data(a,clips)
    data=pack.magic(a)+struct.pack('<I',len(payload))+zlib.compress(payload,3)
    (out/(key+'.pns')).write_bytes(data)
    print(name,role,len(data),flush=True)
if __name__=='__main__':
    for role in sys.argv[2:]:preview(sys.argv[1],role)
