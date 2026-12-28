"""Offline regression for the rigid display's illuminated, tracked eyes."""
from types import SimpleNamespace
import numpy as np
import led


def check():
    a = SimpleNamespace(kind="hover", aux={"rigid": True},
                        spec={"original": "purple casing, red button, two glowing mint eyes"})
    assert led.panel(a)
    v, x = np.mgrid[-.5:.5:41j, 0:1:49j]
    edge = np.minimum(np.minimum(x, 1.-x), .5-np.abs(v))
    sample = np.array([0, 0, 0, 80, 65, 255])
    gaze = lambda pan: led.texture(a, sample, x, v, v, [pan,.0], edge)
    fixed = gaze(0.)
    assert fixed.dtype == np.uint8 and fixed.shape == (41,49,3)
    assert np.all(fixed[:,0]==7) and fixed[20,24,1]>235
    assert fixed[20,24,1]>fixed[20,24,2]>fixed[20,24,0]
    assert np.mean(np.abs(gaze(-.13).astype(float)-gaze(.13)))>2
    a.spec["original"]="a dark purple case, bright eyes"
    assert np.argmax(led.color(a,sample))==2
    a.aux["rigid"]=False
    assert not led.panel(a)


if __name__ == "__main__":
    check()
    print("Display, color selection, edge and gaze passed")
