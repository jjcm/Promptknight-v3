"""Assemble QA fixtures from the exact archived bodies and Sabin's raw eye packets."""
import struct,json,zlib,hashlib,argparse
from pathlib import Path
import numpy as np

def eye_size(layer):
    def u(p):return struct.unpack_from('<I',layer,p)[0]
    if layer[:4] not in (b'EYE1',b'EYE2') or len(layer)<35726:return 0
    n=u(18)
    pos=35726+n*6
    if n>2400 or pos>len(layer):return 0
    if layer[:4]==b'EYE1':return pos
    labels=set()
    try:
        count=u(pos)
        if not 1<=count<=51:return 0
        pos+=4
        for _ in range(count):
            length=u(pos)
            pos+=4
            if not 1<=length<=64:return 0
            key=layer[pos:pos+length]
            if key in labels or not key.isascii():return 0
            labels.add(key)
            pos+=length
            samples=u(pos)
            if not 1<=samples<=2400:return 0
            pos+=4+samples*2
        return pos if pos<=len(layer) else 0
    except struct.error:return 0

def fixture(source,folder,alias):
    full=source.read_bytes()
    meta=full[:4]
    assert meta in (b'PNS5',b'PNS6',b'PNS7')
    raw=zlib.decompress(full[8:])
    uint=lambda n:struct.pack('<I',n)
    name=source.stem.encode()
    assert raw.startswith(uint(len(name))+name)
    assert full[4:8]==uint(len(raw))
    layer=(folder/'look.pne').read_bytes()
    assert eye_size(layer)==len(layer)
    for magic in (b'EYE1',b'EYE2'):
        idx=raw.rfind(magic)
        while idx>=0:
            size=eye_size(raw[idx:])
            if size and idx+size==len(raw):
                raw=raw[:idx]
                break
            idx=raw.rfind(magic,0,idx)
    body=uint(len(alias))+alias.encode()+raw[4+len(name):]+layer
    return meta+uint(len(body))+zlib.compress(body,3)
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--source',type=Path,default=Path('Content/Wardrobe'))
    ap.add_argument('--eyes',type=Path,default=Path('Saved/QA/face01'))
    ap.add_argument('--out',type=Path,default=Path('Saved/QA/face01/Skins'))
    args=ap.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    for role in args.roles:
        key='qa_'+role
        data=fixture(args.source/(role+'.pns'),args.eyes/role,key)
        (args.out/(key+'.pns')).write_bytes(data)
        print(key,len(data),flush=True)
