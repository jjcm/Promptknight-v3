"""Measure actual deformation on the seams added by stitch in a face study."""
from pathlib import Path
import argparse,json
import numpy as np
import pose,faceview,inspect_motion

def measure(key,study):
    root=Path('Expressions')/key/study
    if not (root/'undercoat.json').exists():return
    report=json.loads((root/'undercoat.json').read_text()).get('stitch')
    if not report:return
    a=pose.Actor(root)
    m=a.surface()
    base=faceview.actor(key)
    bank=base.folder.parents[2]/'runs'/base.key/'cut'
    corners=m['f'][-report['triangles']:]
    _,ids,inv=np.unique(m['v'][corners].reshape(-1,3).round(5),axis=0,return_index=True,return_inverse=True)
    tri=inv.reshape(-1,3)
    select=corners.ravel()[ids]
    xyz=m['v'][select]
    edges=np.unique(np.sort(np.vstack([tri[:,[0,1]],tri[:,[0,2]],tri[:,[1,2]]]),axis=1),axis=0)
    i,j=edges.T
    rest=np.linalg.norm(xyz[i]-xyz[j],axis=1)
    peak=rest.copy()
    clips=0
    count=0
    for p in sorted(bank.glob('*.npz')):
        with np.load(p) as clip:
            vertices=inspect_motion.vertices(a,clip['positions'],clip['rotations'],select)
        for batch in range(0,len(vertices),64):
            v=vertices[batch:batch+64]
            d2=((v[:,i]-v[:,j])**2).sum(2)
            peak=np.maximum(peak,np.sqrt(d2.max(0)))
        clips+=1
        count+=len(vertices)
    assert clips==51
    ratio=peak/np.maximum(.07,rest)
    gain=peak-rest
    bad=(gain>1.4)&(ratio>2.8)
    highest=int(np.argmax(gain))
    stretch={'frames':count,'edges':len(edges),'bad':int(bad.sum()),'ratio':inspect_motion.stats(ratio),
             'abscm':inspect_motion.stats(gain),'maximum':dict(p=xyz[i[highest]].tolist(),q=xyz[j[highest]].tolist())}
    print(key,stretch['edges'],stretch['bad'],stretch['ratio']['p95'],stretch['ratio']['max'],stretch['abscm']['max'],flush=True)
    (root/'patches.json').write_text(json.dumps(stretch,indent=2)+'\n')
    np.savez_compressed(root/'patches.npz',edges=select[edges],bad=bad,gain=gain,ratio=ratio)
if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('study')
    parser.add_argument('actors',nargs='+')
    opt=parser.parse_args()
    for key in opt.actors:measure(key,opt.study)
