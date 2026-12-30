"""Sample an existing fitted take for the private Studio viewer, entirely on CPU."""
from pathlib import Path
import json
import os
import re
import sys

CLIPS=('run','walk','idle','swing','sprint','jump','down','reload')


def choose(root,key,failure):
    order=('swing',*CLIPS) if failure in ('swing','swing_arc') else CLIPS
    base=root/'runs'/key
    for clip in dict.fromkeys(order):
        for track in (base/'cut'/(clip+'.npz'),base/'clips'/clip/'fit.npz',base/'pilot'/clip/'fit.npz'):
            if track.is_file() and not track.is_symlink() and 0<track.stat().st_size<=24<<20:
                yield clip,track


def render():
    root=Path.cwd()
    key=json.loads((root/'request.json').read_bytes())['id']
    if not re.fullmatch('[a-zA-Z0-9_-]{1,64}',key):return
    info=json.loads((root/'state.json').read_bytes())
    source=root/'assets'/key/'creature.json'
    if not source.is_file():return
    takes=list(choose(root,key,info.get('failure')))
    if not takes:return
    os.environ['CUDA_VISIBLE_DEVICES']='-1'
    sys.path.insert(0,str(Path(__file__).resolve().parent))
    import cv2
    import numpy as np
    import pose,review,study
    actor=pose.Actor(json.loads(source.read_bytes())['bind'])
    cv2.setNumThreads(1)
    for clip,track in takes:
        try:
            with np.load(track,allow_pickle=False) as data:
                seq={k:data[k] for k in ('positions','rotations','prop','q','scale','gun') if k in data}
            n=len(seq['positions'])
            if n<2 or n!=len(seq['rotations']) or not all(np.isfinite(a).all() for a in seq.values()):continue
            frames=np.empty((4,5,256,256,3),np.uint8)
            for j,i in enumerate(np.linspace(0,n,20,endpoint=False,dtype=int)):
                body=review.get(actor,seq,i)
                frames[j//5,j%5]=study.capture(actor,body,angle=34,size=256,zoom=.8 if clip=='swing' else .98)
            sheet=frames.transpose(0,2,1,3,4).reshape(1024,1280,3)
            good,jpg=cv2.imencode('.jpg',sheet[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,92])
            if good:
                sys.stdout.buffer.write(clip.encode()+b'\n'+jpg.tobytes())
                return
        except (OSError,ValueError,IndexError,TypeError,KeyError):
            # An incomplete fit may be followed by another captured take.
            continue


if __name__=='__main__':render()
