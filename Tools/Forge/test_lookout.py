"""Deterministic layout checks on a plain octopus silhouette."""
import cv2,numpy as np
from lookout import describe,adjustment,grip_bias


def test():
    total=[]
    for level in (176,347):
        img=np.zeros((784,1230,4),'uint8')
        fill=(0,110,228,255)
        cv2.ellipse(img,(615,332),(194,268),0,0,360,fill,-1)
        for x in (86,148,237,357,873,993,1082,1144):
            cv2.line(img,(615,501),(x,716-abs(x-615)//4),fill,40)
        assert abs(adjustment(describe(img)))<.002
        for x in (548,682):
            cv2.circle(img,(x,level),25,(255,255,255,255),-1)
            cv2.circle(img,(x,level),16,(76,92,19,255),-1)
            cv2.circle(img,(x-1,level+2),10,(2,15,4,255),-1)
        m=describe(img)
        assert abs(m['eye']-(level-64)/607.)<.045,m
        total.append(adjustment(m))
        alt=describe(cv2.resize(img,(615,392),interpolation=cv2.INTER_AREA))
        assert abs(m['eye']-alt['eye'])<.04,(m,alt)
    assert total[1]-total[0]>1.45,total
    assert describe(np.zeros((200,760,4),'uint8'))=={}
    assert not any(grip_bias({}))
    assert not any(grip_bias(dict(eye=.17,span=.24,strength=856.)))
    assert not any(grip_bias(dict(eye=.61,span=.24,strength=109.)))
    x,y,z=grip_bias(dict(eye=.58,span=.308,strength=656.))
    assert 0.<x<.118 and .043<y<.148 and -.2<z<-.17
    print('Passed high and low eyes, invisible features and scale checks')


if __name__=='__main__':test()
