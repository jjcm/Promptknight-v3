"""Stress-test the grasp where a long tentacle reaches down or back."""
import numpy as np
from armfold import chain,close

def check(count):
    rng=np.random.default_rng(1130)
    worst=0.
    for i in range(count):
        direction=rng.normal(size=3)
        lengths=rng.uniform(.8,1.25,6)*[18,21,20,17,13,11]
        ratio=rng.uniform(.002,.999)
        target=direction*(ratio*lengths.sum()/np.linalg.norm(direction))
        obs=rng.normal(0,25,(8,3))
        links=chain(lengths,target,obs,rng.uniform(10,23,3),137.)
        assert np.allclose(np.linalg.norm(links,axis=-1),lengths,rtol=1.e-8)
        error=np.linalg.norm(links.sum(0)-target)
        # Redistribute an approaching wrist between the free links.
        free=lengths[:-1]
        reach=target-links[-1]+rng.normal(0,8,(3,))
        reach*=min(1.,free.sum()*.998/np.linalg.norm(reach))
        v=close(links[:-1]/free[:,None],free,reach)
        assert np.allclose(np.linalg.norm(v,axis=-1),free,rtol=1.e-8)
        worst=max(worst,error,np.linalg.norm(v.sum(0)-reach))
    print(2*count,'arm configurations. Peak residual in cm',worst)
    assert worst<.00005

if __name__=='__main__':
    import sys
    check(int(sys.argv[1]) if len(sys.argv)>1 else 2000)
