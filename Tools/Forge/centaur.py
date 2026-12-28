"""Locate the upper trunk of a four-hoofed centaur before fitting weights.

Keep the quadruped graph and cameras. The former neck carries the upright
torso so the arms move with the trunk instead of the head or walking feet.
"""
import numpy as np


def measure(spec,vertices,h,front,neck_z,faces=None):
    if spec.get('rig')!='quadruped' or spec.get('landmarks') or not h>0:return
    from brief import human_centaur
    if not human_centaur(spec.get('original','')):return
    if faces is not None:
        # Dense facial UV charts can outnumber the surfaces of both arms
        # by orders of magnitude. Estimate bands by triangle area.
        from torso import silhouette
        vertices=silhouette(vertices,faces)
    x,y,z=np.asarray(vertices,float).T/h
    front=front/h
    base=neck_z/h
    if not .45<base<.7:return
    near=(x>front-.18)&(x<front+.29)
    # Require sleeves extending laterally beyond both sides of the body,
    # and a broad shoulder line leading to a narrower skull.
    reach=[]
    for sign in (-1,1):
        arm=near&(z>base-.154)&(z<.819)&(y*sign>.155)
        if arm.sum()<124:return
        reach.append(np.quantile(y[arm]*sign,.91))
    if min(reach)<.175 or max(reach)>min(reach)*1.52:return
    # A twisted upper body can move both temples a few centimetres to
    # one side while the hooves and hip line remain centered. Use the
    # head axis only above the shoulders, never to infer a missing sleeve.
    upper=near&(z>.866)&(z<.94)
    if upper.sum()<96:return
    lo,hi=np.quantile(y[upper],[.021,.979])
    center=(lo+hi)*.5
    if not .056<hi-lo<.166 or abs(center)>.055:return
    if abs(center)<.018:center=0.
    side=y-center
    row=[]
    for height in np.arange(max(.63,base+.03),.92,.012):
        belt=(abs(z-height)<.014)&near
        if belt.sum()<33:continue
        left,right=np.quantile(side[belt],[.024,.976])
        row.append((height,min(-left,right)))
    if len(row)<13:return
    broad=[level for level,radius in row if .64<level<.842 and radius>.111]
    if len(broad)<3:return
    shoulder=max(broad)
    thin=[level for level,radius in row if shoulder<level<.918 and .02<radius<.097]
    if len(thin)<4:return
    collar=min(thin)
    if not .724<collar<.875 or collar-base<.125:return
    belt=near&(abs(z-base)<.035)&(abs(y)<.112)
    jaw=near&(abs(z-collar)<.028)&(abs(side)<.091)
    face=near&(z>collar+.012)&(z<min(.943,collar+.103))&(abs(side)<.073)
    if min(belt.sum(),jaw.sum(),face.sum())<82:return
    cx=np.median(x[jaw])
    low=np.median(x[belt])
    forward=np.quantile(x[face],.967)
    width=np.quantile(abs(side[face]),.953)
    if abs(cx-low)>.129 or not .021<width<.084 or not .027<forward-cx<.254:return
    head=np.array([cx,center,collar+.016])
    tip=np.array([forward,center,np.median(z[face&(x>forward-.01)])])
    # Anatomical ear channels remain on the skull. Human hair and a crest
    # are part of the head, never independent flapping ears.
    ears={}
    for side,s in (('R',1),('L',-1)):
        pivot=head+np.array([-.014,s*width*.83,.044])
        end=pivot+np.array([-.002,s*width*.22,.009])
        ears['ear'+side]=dict(base=(pivot*h).tolist(),tip=(end*h).tolist())
    return dict(neck=[float(low*h),0.,float(base*h)],head=(head*h).tolist(),nose=((tip-head)*h).tolist(),
                collar=float(collar*h),**ears)


def wrong_head(spec,layout,vertices,h,faces=None):
    """Reject a long horizontal muzzle only on a classical human torso.

    This is used before spending time filming. A hat, raised ear, lock of
    hair or sword can extend a long way from the head in one slice. Require
    substantial narrow forward mass through four separate levels.
    """
    if spec.get('rig')!='quadruped' or spec.get('landmarks') or not layout or not h>0:return False
    from brief import human_centaur
    import re
    caption=spec.get('original','')
    if (not human_centaur(caption) or
            re.search(r'\b(?:headless|hood\w*|hat|horn\w*|beak\w*|antler\w*|trunk|'
                      r'protuberance|mane|helmet\w*|long nose|beard\w*|mohawk|'
                      r'hybrid|mutant|alien|monster|dragon|robot|weapon\w*)\b',caption,re.I)):
        return False
    if faces is not None:
        from torso import silhouette
        vertices=silhouette(vertices,faces)
    x,y,z=np.asarray(vertices,float).T/h
    base=layout['neck'][0]/h
    axis=layout['head'][1]/h
    front=(abs(y-axis)<.102)&(x>base-.19)&(x<base+.33)
    count=0
    for level in (.855,.873,.891,.909,.927):
        row=front&(abs(z-level)<.011)
        if row.sum()<74:continue
        left,right=np.quantile(y[row],[.05,.95])
        back,nose=np.quantile(x[row],[.05,.95])
        depth=nose-back
        if (depth>.208 and .07<right-left<.15 and depth>1.89*(right-left)
                and nose-base>.19):
            count+=1
    return count>=4


def blend(layout,vertices,names,h,weights):
    """Pass the neck motion to the sleeve, keeping the horse belly and legs."""
    def ease(t):
        u=np.clip(t,0.,1.)
        return u*u*(3.-2.*u)
    x,y,z=np.asarray(vertices).T/h
    root=np.asarray(layout['neck'])/h
    skull=np.asarray(layout['head'])/h
    collar=layout['collar']/h
    upper=ease((z-collar+.021)/.054)
    upper*=ease((.137-abs(y-skull[1]))/.042)
    central=ease((z-root[2]+.044)/.093)
    outward=ease((abs(y)-.136)/.046)*ease((z-root[2]+.219)/.081)
    take=np.maximum(outward,central)*ease((x-min(root[0],skull[0])+.199)/.083)
    target=np.zeros_like(weights)
    target[:,names.index('head')]=upper
    target[:,names.index('neck')]=1.-upper
    return (1.-take[:,None])*weights+take[:,None]*target
