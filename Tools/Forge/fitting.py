"""Optional pre-film mesh and skeleton for inspection. No playable animation or grant."""
import argparse
import hashlib
from pathlib import Path
import struct
import zlib
import pack
import pose


def write(folder,dest):
    key=folder.name
    actor=pose.Actor(folder)
    source=Path("Art")/folder.parent.name/(key+".glb")
    mesh=pack.mesh_body(actor,source,key)
    magic=pack.magic(actor,fitting=True)
    data=magic+struct.pack("<I",len(mesh))+zlib.compress(mesh,2)
    assert 64<len(mesh)<=(80<<20) and len(data)<=(36<<20)
    assert zlib.decompress(data[8:])==mesh
    temp=dest.with_suffix('.pending')
    temp.write_bytes(data)
    temp.replace(dest)
    print("Fitting",key,len(actor.names),len(data),hashlib.sha256(data).hexdigest()[:12])


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folder',type=Path)
    cli.add_argument('--out',type=Path,default=Path("fitting.pnf"))
    opts=cli.parse_args()
    write(opts.folder,opts.out)
