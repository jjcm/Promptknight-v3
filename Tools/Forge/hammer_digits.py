"""Add a fixed hand pose to a filmed MAL2 track without re-encoding its motion.

Extra finger joints are only created at export. The existing game otherwise
substitutes its pistol hold for *both* hands. Appending the extra channels also
lets the verifier compare every recorded byte to the original after export.
"""
import math
import re
import struct

DIGIT=re.compile(r'(?:finger|digit)([RL])(?:[0-9]|[1-9][0-9])')
WEIGHT=struct.pack('<ff',1.,1.)


def layout(blob):
    tag,count,takes,samples,scale=struct.unpack_from('<4sIIIf',blob)
    if (tag!=b'MAL2' or not 1<=count<=256 or takes not in (1,2)
            or samples!=61 or not .28<=scale<=2.75):
        raise ValueError('Invalid grip channel')
    stride=32+8*count
    return count,len(blob)-stride*takes*samples,stride,takes*samples


def append(packet,local):
    if not local:return packet
    count,offset,stride,frames=layout(packet)
    header=bytearray(packet[:offset])
    struct.pack_into('<I',header,4,count+len(local))
    extra=bytearray()
    for name,quat in local.items():
        if not DIGIT.fullmatch(name) or len(quat)!=8:raise ValueError('Invalid finger channel')
        header+=struct.pack('<I',len(name))+name.encode()+WEIGHT
        extra+=quat
    for i in range(offset,len(packet),stride):header+=packet[i:i+stride]+extra
    return bytes(header)


def unchanged(packet,exported,right,left):
    """Prove header, root, prop and all original joints are bit-identical."""
    if any(type(n)!=int or not 0<=n<=60 for n in (right,left)):return False
    if right+left==0:return packet==exported
    if len(packet)<20 or len(exported)<20:return False
    try:
        before,offset,stride,frames=layout(packet)
        after,end,step,n=layout(exported)
    except ValueError:return False
    if (n!=frames or after!=before+right+left or offset<20 or end<=offset or
            packet[:4]!=exported[:4] or packet[8:offset]!=exported[8:offset]):return False
    names=set()
    counts={'R':0,'L':0}
    pos=offset
    while pos<end:
        if pos+4>end:return False
        size=struct.unpack_from('<I',exported,pos)[0]
        pos+=4
        if pos+size+8>end:return False
        label=exported[pos:pos+size]
        pos+=size
        if not label.isascii():return False
        match=DIGIT.fullmatch(label.decode())
        if not match or label in names or exported[pos:pos+8]!=WEIGHT:return False
        names.add(label)
        counts[match[1]]+=1
        pos+=8
    if counts!={'R':right,'L':left}:return False
    fixed=exported[end+stride:end+step]
    for xyzw in struct.iter_unpack('<4h',fixed):
        if abs(math.sqrt(sum(x*x for x in xyzw))-32767.)>1.1:return False
    for i in range(n):
        src=offset+i*stride
        dst=end+i*step
        if packet[src:src+stride]!=exported[dst:dst+stride] or exported[dst+stride:dst+step]!=fixed:
            return False
    return True
