"""Make repeatable eye-level and elevated camera paths for the island's new lots."""
import argparse
import math
import struct
from pathlib import Path

root=Path(__file__).resolve().parents[2]

def plots():
    data=(root/'Content/Archipelago/Lantern.pni').read_bytes()
    spec,n,stride,count=struct.unpack_from('<4sIII',data)
    assert spec==b'PNI2' and stride==18
    for i in range(count):
        yield struct.unpack_from('<5fii',data,16+28*i)

def views(kinds,second=False):
    for x,y,z,r,angle,k,edition in plots():
        if k not in kinds:
            continue
        def take(label,bearing,distance,height,look,fov):
            theta=angle+math.radians(bearing)
            px=x+distance*math.cos(theta)
            py=y+distance*math.sin(theta)
            yaw=(math.degrees(theta)+360.)%360.-180.
            pitch=math.degrees(math.atan2(look-height,distance))
            return f'a{k}_{edition}{label},{px:.2f},{py:.2f},{z+height:.2f},{pitch:.2f},{yaw:.2f},{fov},water'
        # A few of the street corners sit inside the tree canopy, and
        # the tallest frozen columns need more headroom than the arches.
        if second:
            if k in (40,41,43):
                yield take('gate',0,3920,222,665,83)
                yield take('high',68,3970,1180,760,82)
            if k in (50,51,52,53,54,55) and edition==0:
                yield take('front',18 if k!=50 else -17,r*1.91,r*.63,r*.414,71)
                yield take('back',-162,r*1.88,r*.82,r*.434,73)
                yield take('trail',-9,r*1.13,215,r*.33,85)
            if k==54 and edition==1:
                yield take('back',-127,r*1.86,r*.82,r*.45,72)
            if (k,edition) in ((63,0),(60,0)):
                yield take('front',21,1840,760,395,88)
            if (k,edition) in ((63,2),(67,2)):
                yield take('back',-158,1780,723,411,90)
            if k==61:
                yield take('door',-12,1610,180,392,91)
            continue
        if k in range(40,48):
            yield take('gate',0,3560,225,464,80)
            yield take('front',27,5160,1590,524,77)
            yield take('back',-143,5500,1960,549,74)
            yield take('atlas',-37,4850,4980,128,66)
            yield take('high',72,3460,966,568,77)
        elif k in range(50,58):
            yield take('trail',-2,r*.88,205,.2*r,85)
            yield take('front',29,r*1.64,r*.57,r*.218,73)
            yield take('back',-138,r*1.69,r*.73,r*.28,70)
        elif k in range(60,68):
            yield take('door',-8,1480,171,245,89)
            yield take('front',34,2090,646,370,77)
            yield take('back',-137,2190,870,357,76)

def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('kinds',type=int,nargs='*')
    cli.add_argument('--second',action='store_true')
    args=cli.parse_args()
    assert args.tag.replace('_','').isalnum() and args.tag.islower()
    text=list(views(args.kinds or [*range(40,48),*range(50,58),*range(60,68)],args.second))
    assert text and len(set(x.split(',')[0] for x in text))==len(text)
    dest=root/'Saved/Views'/(args.tag+'.csv')
    dest.parent.mkdir(exist_ok=True,parents=True)
    dest.write_text('\n'.join(text)+'\n')
    print(dest,len(text))

if __name__=='__main__':main()
