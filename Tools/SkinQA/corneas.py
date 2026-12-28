"""Measure visibility of the two cooked corneas against the deformed mesh.

This is an offline geometry test. Keep both eyes open for the probe, so that
an intentional blink cannot read as a socket hidden behind an eyelid.
"""
from pathlib import Path
import json
import tempfile
from types import SimpleNamespace
import sys
import numpy as np

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'Forge'))
sys.path.insert(0,str(HERE.parent/'Art'))
import beats
from eye_visibility import playback,positions,sample_index,validate,visible


def precheck(rec,bones):
    """Replay the before-filming angle selection check on serialized sockets."""
    if not rec.get('eyes'):return
    validate(rec['eyes'],rec['profile'],len(bones))
    rest={b[0]:np.asarray(b[2]) for b in bones}
    actor=SimpleNamespace(at=rest.get,kind=rec['kind'],aux={},spec={},surface=lambda:rec['surface'])
    fits=[(dict(pts=e['lid'],tb=e['tb'],forward=e['forward']),dict(width=e['width']),None)
          for e in rec['eyes']]
    visible(actor,fits)
    return [stats for _,stats,_ in fits]


def scenes(bones,tracks):
    rest=np.asarray([b[2] for b in bones])
    yield 'rest',0,rest,np.broadcast_to(np.eye(3),(len(rest),3,3))
    for clip in ('idle','run','jump','aim_rifle'):
        p,r,_=beats.unpack(bones,tracks[clip])
        # beats includes the closing sample on loops. The export contains
        # each pose just once, so match the original time interval here.
        i=sample_index(clip,r[:len(tracks[clip][3])])
        yield clip,i,p[i],r[i]


def check(rec,bones,tracks,aux=None,*,preview=None):
    if not rec.get('eyes'):return dict(controls=False)
    rest=np.asarray([b[2] for b in bones])
    head=[b[0] for b in bones].index('head')
    actor=SimpleNamespace(at=lambda name:rest[head],kind=rec['kind'],aux=aux or {},spec={})
    return playback(actor,rec['eyes'],rec['profile'],rec['surface'],rest,head,
                    scenes(bones,tracks),preview=preview)


def reassemble(rec,bones,tracks):
    """Recover the last stage's inputs from an already checked-in package."""
    import pose,pack,eye_visibility
    rest=np.array([b[2] for b in bones])
    parent=np.array([b[1] for b in bones])
    lookup={b[0]:i for i,b in enumerate(bones)}
    actor=SimpleNamespace(at=lambda name:rest[lookup[name]],kind=rec['kind'],aux={},spec={},
        surface=lambda:rec['surface'],index=lookup,parent=parent,p=rest,rel=rest-rest[parent])
    clips={}
    for name in ('idle','run','jump','aim_rifle'):
        p,r,_=beats.unpack(bones,tracks[name])
        frames=[]
        for t in range(len(tracks[name][3])):
            q=pose.Pose(actor)
            q.p=p[t]
            q.r=r[t]
            frames.append(q)
        clips[name]=dict(poses=frames)
    with tempfile.TemporaryDirectory() as t:
        path=Path(t)
        data=dict(profile=rec['profile'])
        info=dict(enabled=True,eyes=[])
        for j,eye in enumerate(rec['eyes']):
            info['eyes'].append(dict(width=eye['width']))
            for dst,src in [('idx','joints'),('w','weights'),('pts','lid'),('tb','tb'),('forward','forward')]:
                data[dst+str(j)]=eye[src]
        (path/'socket.json').write_text(json.dumps(info))
        np.savez(path/'sockets.npz',**data)
        return eye_visibility.export_review(actor,clips,path,pack.quantize_quats)
