"""Package the original red panda and manta studies for the offline rig viewer.

Only the exact public study files are accepted. No arbitrary GLB metadata, skin
identifiers, filenames, source prompts or private directories in this output.
"""
import argparse
import base64
import gzip
import hashlib
import io
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'Skills/prompt-to-rig/scripts'))
from inspect_rig import Player, measure

EXHIBITS = {
    'porter': ('b0991ff63b162aea27fb397742b67f88882818eea90dbeff10ffd54de4229237',
               '5bea75dd67caee2ef405e9c1724a55896b83b829463ad09d2428b036749fee1d'),
    'manta': ('7670009a2fc3d7ad0f9b8ed643a8a0beebe4ce65b98d0731201f0695284d4260',)
}


def stretch(p, matrices):
    """Per-frame p99 and per-vertex worst incident stretch over the whole motion."""
    a,b=np.concatenate([p.f[:,[i,(i+1)%3]] for i in range(3)]).T
    lengths=np.linalg.norm(p.v[a]-p.v[b],axis=1)
    visible=lengths>max(.002,np.ptp(p.v,axis=0).max()*.00165)
    a,b,lengths=a[visible],b[visible],lengths[visible]
    worst=np.zeros_like(lengths)
    curve=[]
    for pose in matrices:
        v=p.skin(pose)
        strain=np.linalg.norm(v[a]-v[b],axis=1)/lengths
        worst=np.maximum(worst,strain)
        curve.append(round(float(np.quantile(strain,.99)),4))
    heat=np.zeros(len(p.v))
    np.maximum.at(heat,a,worst)
    np.maximum.at(heat,b,worst)
    return curve,np.rint(np.clip(np.log2(np.maximum(1.,heat))/4,0,1)*255)


def make(name,paths,dest):
    def encode(data):
        return base64.b64encode(data).decode('ascii')
    def buffer(a,kind):
        return encode(gzip.compress(np.asarray(a,dtype=kind).tobytes(),compresslevel=7,mtime=0))
    def check(test):
        if not test:raise ValueError('Unexpected exhibit input')
    def checked(p,digest):
        check(p.is_file() and not p.is_symlink() and hashlib.sha256(p.read_bytes()).hexdigest()==digest)
        return Player(p)

    players=[checked(p,d) for p,d in zip(paths,EXHIBITS[name],strict=True)]
    main=players[0]
    name0=next(iter(main.clips))
    times,motion=main.clips[name0]
    # Texture compression for display only. Numeric results use the exact
    # original GLB and every skinning transform is shared with the viewer.
    texture=io.BytesIO()
    with Image.open(io.BytesIO(main.texture)) as tex:
        tex.convert('RGB').save(texture,'WEBP',quality=94,method=5)
    xyz=main.v
    extent=xyz.max(0)-xyz.min(0)
    normalized=(xyz-xyz.min(0))/extent
    check(main.n<=32 and np.all((main.uv>=0)&(main.uv<=1)))
    # Transpose before packing for better compression of neighbouring samples.
    result=dict(name=name, positions=buffer(np.rint(normalized*65535).T,'<u2'),
                sizes=extent.tolist(), origin=xyz.min(0).tolist(),
                normal=buffer(np.rint(np.clip(main.normal,-1,1)*127).T,'i1'),
                uv=buffer(np.rint(main.uv*65535).T,'<u2'),
                triangles=buffer(main.f,'<u4'),texture=encode(texture.getvalue()),
                names=main.names,parents=main.parent.tolist(),
                bind=(-main.inverse[:,:3,3]).tolist(),frames=len(times),
                times=times.tolist(),vertices=len(xyz),
                motion=buffer(motion.transpose(0,1,3,2),'<f4'),variants=[])
    for j,p in enumerate(players):
        check(all(np.array_equal(getattr(p,k),getattr(main,k)) for k in ('uv','v','f','normal','texture')))
        check(np.array_equal(p.clips[name0][1],motion[:,:p.n]))
        measured=measure(p)
        check(measured['passed']==(j==0))
        curve,heat=stretch(p,p.clips[name0][1])
        stats=measured['clips'][name0]
        check(abs(stats['peaks']['p99']['value']-max(curve))<.0001)
        result['variants'].append(dict(joint=buffer(p.joint.T,'u1'),
            weight=buffer(p.weight.T,'<f4'),heat=buffer(heat,'u1'),curve=curve,
            joints=p.n,report=measured))
    dest.mkdir(parents=True,exist_ok=True)
    path=dest/(name+'.js')
    path.write_text('window.rigScene('+json.dumps(result,separators=(',',':'),allow_nan=False)+');\n')
    print(name,len(xyz),len(main.f),len(times),path.stat().st_size)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name',choices=EXHIBITS)
    parser.add_argument('inputs',nargs='+',type=Path)
    parser.add_argument('--out',type=Path,default=ROOT/'Proof/FromPrompt')
    args=parser.parse_args()
    make(args.name,args.inputs,args.out)
