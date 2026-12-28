"""Rasterize hotbar variants from the same Tideworks solids as the island.

At slot size, emphasize differences in value and metal rather than inscribing
fine lines that vanish after filtering. Base guns keep their factory paint.
"""
from pathlib import Path
import sys
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'Tools'/'Forge'))
import arsenal,portraits,studio

# RGB ramps for recessed steel, dyed steel, enamel, polished edges, light.
FINISHES=[
    [0x192745,0x22776b,0x29cf80,0xbcf8ca,0x85ffe6],
    [0x182449,0x164fb4,0x299bea,0x9bf6ff,0x68ecff],
    [0x2d1956,0x682ac4,0xb254fa,0xf8baff,0xff79fc],
    [0x4d251a,0xbb630f,0xffb21a,0xffec8f,0xfffce4],
]
def render(kind,tier,edition=0):
    original=arsenal.weapon(kind,edition)
    ramp=np.array([[(c>>i)&255 for i in (16,8,0)] for c in FINISHES[tier-1]])
    src=np.unique(original['values'],axis=0)
    tex=original['tex'].copy()
    assert np.all(tex[0]==src[:,:3])
    for i,(r,g,b,rough,metal,emit) in enumerate(src):
        if tier==0:continue
        y=.23*r+.69*g+.08*b
        if rough>.69:continue
        if emit>0:c=ramp[4 if emit>1 else 0]
        elif y>178:c=ramp[3]
        elif y>121:c=ramp[2]
        elif y>80:c=(ramp[2]+ramp[3])*.5
        elif y>32:c=ramp[1] if tier>1 else ramp[0]
        else:c=ramp[0]
        tex[0,i]=c
    model={**original,'tex':tex}
    cam=studio.camera(81,8)
    verts=model['v']@cam
    pivot=.5*(verts.min(0)+verts.max(0))@cam.T
    width=max(np.ptp(verts,0)[0],np.ptp(verts,0)[1]*2.43)*1.068
    suffix=('','b','c')[edition]+(f'_{tier}' if tier else '')
    path=ROOT/'Content'/'Ink'/f'gear{kind}{suffix}.png'
    portraits.render(path,model,cam,pivot,width,340,140)
    return path

if __name__=='__main__':
    for edition in (1,2):
        for index in range(5):
            for rank in range(5):render(index,rank,edition)
    if '--editions' in sys.argv:sys.exit(0)
    for rank in range(1,5):
        for index in range(5):render(index,rank)
