"""Diagnostic-only Unreal skin variants for testing relief conventions."""
import argparse,struct,zlib
from pathlib import Path
import numpy as np,cv2

def inspect(src,mode):
    raw=zlib.decompress(src.read_bytes()[8:])
    def n(i):return struct.unpack_from('<I',raw,i)[0]
    off=0
    for j in range(4):off+=4+n(off)
    off+=12
    bones=n(off)
    off+=4
    for j in range(bones):off+=20+n(off)
    vertices=n(off)
    elements=n(off+4)
    off+=8
    begin=off
    v=np.ndarray((vertices,12),dtype='<f4',buffer=raw,offset=off,strides=(56,4)).copy()
    tri=np.frombuffer(raw,offset=off+56*vertices,dtype='<u4',count=elements).reshape(-1,3)
    edge=np.linalg.norm(v[tri[:,0],3:6]-v[tri[:,1],3:6],axis=1)
    print(src.name,mode,'edges',np.quantile(edge,[.1,.5,.9]).round(3),'seams',len(v)-len(np.unique(v[:,:3],axis=0)))
    off+=56*vertices+4*elements
    off+=4+n(off)
    size=n(off)
    image=cv2.imdecode(np.frombuffer(raw,dtype='u1',offset=off+4,count=size),-1)
    if mode.startswith('soft'):
        import sys
        sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Forge'))
        import finish
        m=dict(v=v[:,:3],n=v[:,3:6],tan=v[:,6:10],uv=v[:,10:12],f=tri)
        weights={'soft0':(1.,0),'soft2':(1.,2),'soft3':(1.,2),'soft4':(1.,3),'soft5':(.85,2),'soft8':(.68,1)}
        m=finish.shading(m,*weights[mode])
        buf=bytearray(raw)
        target=np.ndarray((vertices,12),dtype='<f4',buffer=buf,offset=begin,strides=(56,4))
        target[:,3:6]=m['n']
        target[:,6:10]=m['tan']
        raw=bytes(buf)
        if mode in ('soft0','soft2'):image[:,:,1:3]=128
        else:
            strength={'soft3':(.53,.065),'soft4':(.32,.024),'soft5':(.62,.15),'soft8':(.78,.46)}
            rgb=cv2.cvtColor(image,cv2.COLOR_BGRA2RGBA)
            image=cv2.cvtColor(finish.grain(rgb,*strength[mode]),cv2.COLOR_RGBA2BGRA)
    elif mode=='flat':image[:,:,1:3]=128
    elif mode=='gx':image[:,:,1]=255-image[:,:,1]
    elif mode=='rx':image[:,:,2]=255-image[:,:,2]
    elif mode=='xy':image[:,:,1:3]=255-image[:,:,1:3]
    elif mode=='lite':
        image[:,:,1:3]=np.clip(128+(image[:,:,1:3].astype('f')-128)*.29,0,255).astype('u1')
    elif mode=='matte':
        image[:,:,0]=211
        image[:,:,3]=6
    elif mode=='blank':
        p=4+n(0)
        for j in range(3):p+=4+n(p)
        p+=16
        for j in range(bones):p+=20+n(p)
        p+=8+56*vertices+4*elements
        rgb=cv2.imdecode(np.frombuffer(raw,dtype='u1',offset=p+4,count=n(p)),-1)
        rgb[:]=159
        jpeg=cv2.imencode('.jpg',rgb)[1].tobytes()
        raw=raw[:p]+struct.pack('<I',len(jpeg))+jpeg+raw[off:]
        off=p+4+len(jpeg)
    else:raise ValueError(mode)
    png=cv2.imencode('.png',image,[cv2.IMWRITE_PNG_COMPRESSION,2])[1].tobytes()
    alias='shade_'+src.stem.removeprefix('qa_')+'_'+mode
    body=struct.pack('<I',len(alias))+alias.encode()+raw[4+n(0):off]+struct.pack('<I',len(png))+png+raw[off+4+size:]
    package=Path('Saved/QA/face01/Skins')/(alias+'.pns')
    package.write_bytes(src.read_bytes()[:4]+struct.pack('<I',len(body))+zlib.compress(body,2))

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('names',nargs='+')
    p.add_argument('--modes',nargs='+',default='flat gx rx xy lite matte blank'.split())
    args=p.parse_args()
    for key in args.names:
        path=Path('Saved/QA/face01/Skins/qa_'+key+'.pns')
        if not path.is_file():path=Path('Content/Wardrobe/'+key+'.pns')
        for mode in args.modes:inspect(path,mode)
