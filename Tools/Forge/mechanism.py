"""Sabin mechanical follow-through for the fitted props.

Use the finished film edit, including the measured local recoil and reload
roll. The game's hand solver can then follow the same motion as the GLB.
No action timers or model-specific firearm animation assets are needed.
"""
import numpy as np
import io,struct

# In prop centimetres. A captive cell travels on its magazine axis. The
# semi-automatic shell loader uses a short plunger under the receiver.
TRAVEL=np.array([[[-.72,0,-2.93],[-3.2,0,0]],
                 [[.92,0,-3.46],[-4.12,0,0]],
                 [[1.26,0,-4.74],[-5.4,0,0]],
                 [[-2.86,0,0],[-5.88,0,0]],
                 [[1.42,0,-5.35],[-6.1,0,0]]],float)

def ease(a,b,t):
    r=np.clip((t-a)/(b-a),0.,1.)
    return r*r*(3.-2.*r)

def detent(t,g):
    span=[.106,.094,.124,.132,.131][g]
    return ease(.436-span,.475,t)*ease(.589+span,.531,t)

def catch(t):
    """A tapered approach from the recorded low hold. The carrier must
    be captured before it moves and seated again before the hand lets go."""
    return ease(.0,.365,t)*ease(1.,.635,t)

def timing(name,track):
    if 'mechanism' in track:return track['mechanism']
    g=track.get('weapon',-1)
    if g<0 or track.get('loop',False):return None
    reload=name=='reload' or name.startswith('reload_')
    fire=name.startswith('fire_')
    if not (reload or fire):return None
    rows=track['poses']
    n=len(rows)
    t=np.linspace(0.,1.,n)
    R=np.stack([p.weaponR for p in rows])
    if fire:
        # Compensate the trunk path using the root. Find the largest
        # rearward impulse at the start of this actor's extracted shot.
        p=np.stack([p.weapon-p.p[0] for p in rows])
        back=-np.einsum('ij,ij->i',p-p[0],R[:,:,0])
        elevation=np.arcsin(R[:,2,0].clip(-1,1))
        energy=np.maximum(0.,back+17.*(elevation-elevation[0]))
        time=t*track['length']
        center=[.045,.032,.049,.065,.064][g]
        w=np.exp(-.5*((time-center)/.028)**2)*(.14+energy)
        apex=.47*(time@w/w.sum())+.53*center
        cycle=min(track['length']*.947,apex+[.068,.048,.081,.174,.154][g])
        slide=ease(0.,apex,time)*ease(cycle,apex,time)
        cell=np.zeros(n)
    else:
        # The side-on roll of the measured weapon determines the latch
        # timing. Wait for the support hand before moving the cell.
        bank=-np.unwrap(np.arctan2(R[:,2,1],R[:,2,2]))
        bank-=np.linspace(bank[0],bank[-1],n)
        w=np.exp(-.5*((t-.5)/.156)**2)*(.035+np.maximum(0.,bank))
        mid=float(np.clip(t@w/w.sum(),.435,.56))
        cell=detent(t,g)
        slide=ease(mid+.053,mid+.187,t)*ease(mid+.32,mid+.211,t)
    travel=np.column_stack((cell,slide))
    travel[[0,-1]]=0.
    assert np.isfinite(travel).all() and np.max(travel)<=1.0001 and np.min(travel)>=0.
    track['mechanism']=np.rint(travel*65535.)/65535.
    return track['mechanism']

def packet(clips):
    action={n:timing(n,t) for n,t in sorted(clips.items())}
    chosen=[(n,v) for n,v in action.items() if v is not None]
    if not chosen:return b''
    out=io.BytesIO()
    out.write(b'ACT1'+struct.pack('<I',len(chosen)))
    for name,v in chosen:
        text=name.encode('ascii')
        out.write(struct.pack('<I',len(text))+text+struct.pack('<I',len(v)))
        out.write(np.rint(v*65535).astype('<u2').tobytes())
    return out.getvalue()
