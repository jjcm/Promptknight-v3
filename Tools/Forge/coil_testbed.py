"""Measure the effect of re-fitting a long raised coil on six archived camera solves."""
import json,sys
from pathlib import Path
import numpy as np
import pose,cut,coilsupport
from timing import Take
from edition import link

def review(k):
    original=Path(__file__).resolve().parents[3]/'jobs'/k
    for folder in ('Art','Binds','runs','assets','Readers'):
        link(original/folder,Path(folder))
    a=pose.Actor(Path('Binds/Local')/k)
    assert a.kind=='serpent'
    s=coilsupport.Spine(a)
    np.set_printoptions(precision=2,suppress=True,linewidth=155)
    summary=[]
    for key in ('idle','walk','run','down','win','carry_pistol'):
        shot=Take(k,a,key,'clips')
        motion=list(cut.edit(shot))[0]
        p,r=motion.matrices()
        z,_=s.minimum(p,r)
        line=p[:,s.bones]
        dif=np.diff(line,axis=1)
        dif/=np.linalg.norm(dif,axis=2,keepdims=True)
        sharp=np.arccos(np.clip((dif[:,1:]*dif[:,:-1]).sum(2),-1,1))
        support=motion.meta['support']
        summary.append(dict(key=key,lowest=float(z.min()),percent=round(float((z<=2).mean()*100),2),
                     bend_max_deg=round(float(np.degrees(sharp.max())),2),support=support,median_gap_cm=np.median(z,axis=0).tolist()))
        print(key,summary[-1]['percent'],summary[-1]['bend_max_deg'],support.get('angle_deg'),np.median(z,axis=0),flush=True)
    Path(k+'.json').write_text(json.dumps(summary,indent=2))

if __name__=='__main__':review(sys.argv[1])
