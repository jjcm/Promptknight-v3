"""Place inspection cameras in the new vegetation layer on the built island."""
from pathlib import Path
import itertools,math,struct,zlib
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
NAMES=('Tea','Beacon','Koi','Maple','Dunes','Wind','Salt','Moon')

def plants(file,tag,checksum):
    data=file.read_bytes()
    key,stamp,count=struct.unpack_from('<4sII',data)
    assert key==tag and stamp==checksum and len(data)==12+24*count
    return np.frombuffer(data,dtype=[('xy','<f4',2),('angle','<f4'),('h','<f4'),('w','<f4'),('k','u1',4)],offset=12)

def views():
    folder=ROOT/'Content/Archipelago'
    land=(folder/'Lantern.pni').read_bytes()
    _,n,step,total=struct.unpack_from('<4I',land)
    flat=16+28*total
    assert n==1025 and step==18
    stamp=zlib.crc32(land)
    beds=plants(folder/'Briar.pnf',b'SRB1',stamp)
    canopy=plants(folder/'Copse.pnf',b'GRO1',stamp)
    rows=[]
    rng=np.random.default_rng(42177)
    def height(pos):
        u,v=np.rint(pos/375.).astype(int)+512
        return struct.unpack_from('<h',land,flat+(u+n*v)*step)[0]
    for i,j in itertools.product(range(8),range(3)):
        mask=(beds['k'][:,0]==i)&(beds['k'][:,1]==j)&(beds['h']>.89)
        choices=rng.permutation(beds[mask])
        for bulb in choices[:120]:
            p=bulb['xy']
            if height(p)<210:continue
            b=beds['xy']-p
            roots=canopy['xy']-p
            b=b[np.sum(b*b,axis=1)<1900**2]
            roots=roots[np.sum(roots*roots,axis=1)<1900**2]
            if len(b)<3 or not len(roots):continue
            angle=bulb['angle']+rng.uniform(-1.,1.)
            front=np.array([math.cos(angle),math.sin(angle)])
            def blocking(x,width,near,far):
                d=x@front
                return np.any((d>-far)&(d<-near)&(np.abs(x@np.array([-front[1],front[0]]))<width))
            if blocking(b,132.,46,485) or blocking(roots,178.,0,634.):continue
            eye=p-420*front
            pitch=math.degrees(math.atan2(height(p)+.55*122*bulb['h']-height(eye)-118,420))
            rows.append(f'{NAMES[i]}Spray{j},{eye[0]:.1f},{eye[1]:.1f},118,{pitch:.1f},{math.degrees(angle):.1f},64')
            break
        else:raise ValueError((i,j))
    f=ROOT/'Saved/Views/briar.csv'
    f.parent.mkdir(parents=True,exist_ok=True)
    f.write_text('\n'.join(rows)+'\n')
    print(len(rows),'views from',len(beds),'bushes')

if __name__=='__main__':views()
