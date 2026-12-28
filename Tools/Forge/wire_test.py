"""Make two distinct, non-house fixtures on Sabin from the approved roster.
Copy the packed geometry and clips verbatim, replacing only the opaque id.
"""
from pathlib import Path
import zlib,struct,sys
out=Path('WireTest')
out.mkdir(exist_ok=True)
for role,key in [('sumi','p'+'a'*32),('kiko','p'+'b'*32)]:
    src=(Path('Export')/(role+'.pns')).read_bytes()
    raw=zlib.decompress(src[8:])
    n=struct.unpack('<I',raw[:4])[0]
    assert raw[4:4+n].decode()==role
    body=struct.pack('<I',len(key))+key.encode()+raw[4+n:]
    dest=out/(key+'.pns')
    dest.write_bytes(src[:4]+struct.pack('<I',len(body))+zlib.compress(body,3))
    print(role,dest,dest.stat().st_size)
