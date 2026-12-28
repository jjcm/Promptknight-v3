"""A weak front landmark and a shortened profile can mimic a false roll."""
from types import SimpleNamespace as NS
import numpy as np
from fit import crown_target


def sample():
    count=62
    c=NS(names=['head','crown','nose'],actor=NS(kind='biped'),
         cfg={'markers':{'crown':['head',[0.,0.,59.]],'nose':['head',[12.,0.,4.]]}},
         fc=np.full((count,3),.98),sc=np.full((count,3),.94))
    obs=np.zeros((count,3,3))
    obs[:,1]=[-36.,1.7,42.]
    obs[:,2]=[7.,.4,7.5]
    c.fc[:,1]=.19
    weight=np.ones_like(obs)
    weight[:,1,1]=.031
    return c,obs,weight


if __name__=='__main__':
    c,p,w=sample()
    old=p.copy()
    assert crown_target(c,p,w)==len(p)
    assert w[:,1,1].min()>.28
    np.testing.assert_allclose(p,old,atol=1.e-9)
    # A real side bend in the front camera, turn of the face,
    # occlusion or a decisive observation should remain unmodified.
    for variant in ['turn','roll','occluded','wrong body','certain','offset marker']:
        c,p,w=sample()
        if variant=='turn':p[:,2,1]=7.
        if variant=='roll':p[:,1,1]=16.
        if variant=='occluded':c.fc[:,1]=.028
        if variant=='wrong body':c.actor.kind='radial'
        if variant=='certain':w[:,1,1]=.91
        if variant=='offset marker':c.cfg['markers']['crown'][1][0]=7.
        prior=p.copy(),w.copy()
        assert not crown_target(c,p,w)
        np.testing.assert_array_equal(p,prior[0])
        np.testing.assert_array_equal(w,prior[1])
    c,p,w=sample()
    p[:,1,1]+=np.cos(np.arange(len(p))*np.pi)
    assert crown_target(c,p,w)==len(p)
    assert np.max(np.abs(p[3:-3,1,1]-1.7))<.21
    print('Crown stability, true roll, camera confidence and non-human exclusions passed')
