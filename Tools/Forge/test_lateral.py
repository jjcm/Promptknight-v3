"""An off-axis camera sees both halves of the eye. The front seed sees one."""
import cv2
import numpy as np
from facecues import boxes
from ocular import lateral, columns, depth_field


def refused(fn,*args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError('An incomplete eye was accepted')


def check():
    narrow=[[285,384,360,530],[637,384,712,530]]
    assert boxes(dict(type='creature',eyes=narrow)) is not None
    assert boxes(dict(type='human',eyes=narrow)) is None
    assert boxes(dict(type='hidden',eyes=narrow)) is None
    assert boxes(dict(type='animal',eyes=[narrow[0],[637,171,712,291]])) is None
    for sign in (-1,1):
        # A reflection in each half must still produce a single continuous iris.
        image=np.full((672,672,3),[38,202,163],'u1')
        at=(336+sign*42,336)
        z=np.full((672,672),8.,'f')
        cv2.ellipse(image,at,(106,101),23,0,360,(99,48,133),-1)
        for x in (-39,39):
            cv2.ellipse(image,(at[0]+x,336),(17,29),sign*20,0,360,(47,19,66),-1)
        seed=np.array([278,231,394,441])
        lo,top,hi,bottom=lateral(image,z,seed)
        assert abs(.5*(lo+hi)-at[0])<2 and 212<hi-lo<245
        assert abs(.5*(top+bottom)-at[1])<2 and 202<bottom-top<235
        band,score=columns(np.array([lo,top,hi,bottom]),image,'creature')
        assert score>.70
        z[:209]=-np.inf
        px,d,_,stats=depth_field(z,.038,band,True)
        assert np.isfinite(d).all() and stats['coverage']>=.995
        z[295:300,345:350]=-np.inf
        refused(depth_field,z,.038,band,True)
        refused(lateral,np.full_like(image,201),z,seed)
        z[:]=-np.inf
        refused(lateral,image,z,seed)


if __name__=='__main__':
    check()
    print("Lateral eyes, rim, invalid pair, open surface and obstructions passed")
