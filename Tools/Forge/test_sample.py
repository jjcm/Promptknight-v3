"""Compare streamed skin sampling on Sabin to the reference array expression."""
from types import SimpleNamespace
import numpy as np

import inspect_motion as motion

rng=np.random.default_rng(8192)
samples=0
for joints,frames,verts in [(3,7,16232),(60,32,4079),(83,91,1779),(131,247,603)]:
    pos=rng.normal(size=(joints,3))*50.
    m={'v':(rng.normal(size=(verts,3))*60.).astype('f'),
       'joints':rng.integers(0,joints,size=(verts,4),dtype='u1'),
       'weights':rng.random((verts,4)).astype('f')}
    m['weights']/=m['weights'].sum(1)[:,None]
    a=SimpleNamespace(p=pos,surface=lambda:m)
    p=rng.normal(size=(frames*2,joints,3))[::2]*50.
    r=rng.normal(size=(frames*2,joints,3,3))[::2]
    off=(p-np.einsum('tbij,bj->tbi',r,a.p)).astype('f')
    select=np.arange(len(m['joints'])-1,0,-2)
    values=motion.vertices(a,p,r,select)
    baseline=motion.reference(m['joints'][select].astype(int),m['weights'][select],
                              m['v'][select],r.astype('f'),off)
    assert baseline.tobytes()==values.tobytes()
    samples+=values.size
    for problem in [joints,255]:
        m['joints'][select[-1],3]=problem
        try:motion.vertices(a,p,r,select)
        except ValueError:pass
        else:raise AssertionError('Unverified bone reached native sampler')
print('Matched the original skin expression in',samples,'coordinates with non-contiguous input.')
