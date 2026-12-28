"""Compare streamed skin sampling on Sabin to the reference array expression."""
from types import SimpleNamespace
from unittest.mock import patch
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

# Different clips of one actor share the same surface. Another actor,
# an empty list or a different bind must never inherit the sample.

original=motion.edge_sample
for verts in (5141,6623):
    m={'v':(rng.normal(size=(verts,3))*60.).astype('f'),
       'joints':rng.integers(0,joints,size=(verts,4),dtype='u1'),
       'weights':rng.random((verts,4)).astype('f'),
       'f':rng.integers(0,verts,(verts*2,3),dtype='i4')}
    m['weights']/=m['weights'].sum(1)[:,None]
    a=SimpleNamespace(p=pos,surface=lambda:m)
    a.h=175
    a.names=[str(i) for i in range(joints)]
    old_rows=[motion.stretch(a,p[:n],r[:n]) for n in (3,5)]
    def take(actor,folder,name):
        assert actor is a
        return int(name)
    def review(n,*,sample):
        return motion.stretch(a,p[:n],r[:n],sample=sample)
    with patch.object(motion,'edge_sample',wraps=original) as draws, \
            patch.object(motion,'load_clip',side_effect=take), \
            patch.object(motion,'audit',side_effect=review):
        assert not list(motion.audit_actions(a,None,[])) and draws.call_count==0
        compared=list(motion.audit_actions(a,None,('3','5')))
        assert compared==list(zip(('3','5'),old_rows))
        assert draws.call_count==1
print('Matched all stretch fields and selected bind edges once per actor.')

# The mallet computes each influence about its bone in float64,
# accumulating in float32. Check its distinct rounding and fallback.
import hammer_clear,motion_kernel
motion_kernel.grip_skinner()
samples=0
for bones,count in ((3,2855),(31,9873),(131,44075)):
    bind=rng.normal(size=(bones*2,3))[::2]*37.
    vertices=(rng.normal(size=(count*2,3))*65.).astype('f')[::-2]
    indices=rng.integers(0,bones,size=(count*2,4),dtype='i8')[::2]
    weights=rng.random((count*2,4)).astype('f')[1::2]
    weights/=weights.sum(1,keepdims=True)
    args=(indices,weights,vertices,bind)
    native=hammer_clear.sampler(*args)
    original=hammer_clear.original(*args)
    assert native.__code__ is not original.__code__
    for frame in range(12):
        pose=SimpleNamespace(p=rng.normal(size=(bones*2,3))[::2]*51.,
                             r=rng.normal(size=(bones*2,3,3))[::-2])
        baseline=original(pose)
        assert native(pose).tobytes()==baseline.tobytes()
        samples+=baseline.size
    mixed=SimpleNamespace(p=pose.p.astype('f'),r=pose.r)
    assert native(mixed).tobytes()==original(mixed).tobytes()
    for error in (OSError,AttributeError):
        with patch.object(motion_kernel,'grip_skinner',side_effect=error):
            assert hammer_clear.sampler(*args)(pose).tobytes()==baseline.tobytes()
    for bad in (-1,bones):
        invalid=indices.copy()
        invalid[1,0]=bad
        try:hammer_clear.sampler(invalid,*args[1:])
        except ValueError:pass
        else:raise AssertionError('Bad hammer influence reached native code')
    disposable=indices.copy()
    fixed=hammer_clear.sampler(disposable,*args[1:])
    disposable.fill(-1)
    assert fixed(pose).tobytes()==baseline.tobytes()
    try:native(SimpleNamespace(p=pose.p[:-1],r=pose.r))
    except ValueError:pass
    else:raise AssertionError('Truncated pose reached hammer kernel')
print('Matched double precision mallet transforms in',samples,'coordinates and checked CPU fallback.')
