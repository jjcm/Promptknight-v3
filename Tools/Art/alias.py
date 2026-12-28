"""Re-key an Unreal skin for an isolated developer rehearsal."""
import argparse,re,struct,zlib,hashlib
from pathlib import Path

def rename(source:Path,dest:Path):
    key=source.stem
    name=dest.stem
    assert re.fullmatch('[a-z0-9_]{1,56}',name)
    data=source.read_bytes()
    assert data[:4] in (b'PNS5',b'PNS6',b'PNS7')
    u32=lambda v:struct.pack('<I',v)
    raw=zlib.decompress(data[8:])
    old=u32(len(key))+key.encode()
    assert u32(len(raw))==data[4:8] and raw.startswith(old)
    new=u32(len(name))+name.encode()
    fresh=new+raw[len(old):]
    dest.parent.mkdir(exist_ok=True,parents=True)
    dest.write_bytes(data[:4]+u32(len(fresh))+zlib.compress(fresh,3))
    assert zlib.decompress(dest.read_bytes()[8:])[len(new):]==raw[len(old):]
    return hashlib.sha256(dest.read_bytes()).hexdigest()

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('folder',type=Path)
    ap.add_argument('aliases',nargs='+')
    cfg=ap.parse_args()
    for item in cfg.aliases:
        src,name=item.split('=')
        print(name,rename(cfg.folder/(src+'.pns'),cfg.folder/(name+'.pns'))[:15])
