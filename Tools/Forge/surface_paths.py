"""One extra pre-camera bind for outstretched bipeds with fused silhouettes.

The nearest joint in 3-D can be on the other side of a thin gap. Measure
from the distal limb and torso over welded triangles instead. Keep the
original sculpt, UVs, rest pivots, socket definitions and 4-weight format.
"""
from pathlib import Path
import shutil
import tempfile

import numpy as np
from scipy import sparse
from scipy.sparse.csgraph import dijkstra
from compact_fit import ramp, chain


def forward_pair(a):
    """Both hands can be well in front of the chest in a bent-arm pose.

    A single distant point can instead be a prop. Require both chains to
    advance together. Compare relative to each shoulder to allow an offset
    torso, and keep the ordinary eligibility checks on each individual arm.
    """
    pair=[]
    for side,sign in (('L',-1),('R',1)):
        sh,el,wr,pa=[a.at(k+side)/a.h for k in ('shoulder','elbow','wrist','palm')]
        reach=(pa-sh)*[1,sign,1]
        if not (.09<reach[0]<.24 and reach[1]>.165 and -.32<reach[2]<.04
                and sh[0]-.075<el[0]<wr[0]+.02 and abs(wr[0]-pa[0])<.058):
            return False
        pair.append(np.vstack((reach,(el-sh)*[1,sign,1],(wr-sh)*[1,sign,1])))
    return np.max(np.abs(pair[0]-pair[1]))<.074


def eligible(a):
    if (a.kind!='biped' or len(a.names)!=23 or not np.isfinite(a.h) or a.h<=0
            or set(a.aux)&{'rear_mount','separate_arms','low_tail'} or 'case' in (a.aux.get('torso') or {})):
        return False
    hip,waist,chest,neck,head=[a.at(k)[2]/a.h for k in ('pelvis','waist','chest','neck','head')]
    if not .24<hip<waist<chest<neck<head<1.04 or min(waist-hip,chest-waist,neck-chest)<.04:
        return False
    for side,s in [('L',-1),('R',1)]:
        sh,el,wr,pa=[a.at(k+side)/a.h for k in ('shoulder','elbow','wrist','palm')]
        if not (.07<s*sh[1]<s*el[1]<s*wr[1]<s*pa[1]<.72 and
                hip+.06<sh[2]<neck+.025 and pa[2]>.21):return False
        if abs(pa[0]-sh[0])>=.14 and not forward_pair(a):return False
        # The sleeve must admit a single ordered coordinate from shoulder
        # to palm. A crossed arm or a folded elbow needs a different solve.
        length=np.linalg.norm(pa-sh)
        if not .19<length<.62:return False
        axis=(pa-sh)/length
        e=(el-sh)@axis
        r=(wr-sh)@axis
        if not (.07<e<r-.045 and .012<length-r<.11 and np.linalg.norm(el-sh-e*axis)<.091):
            return False
        knee,ankle=[a.at(k+side)/a.h for k in ('knee','ankle')]
        if not .016<ankle[2]<knee[2]<hip-.03 or min(s*knee[1],s*ankle[1])<.02:return False
    return True


def solve(a):
    if not eligible(a):return

    m=a.surface()
    h=a.h
    v,inv=np.unique((m['v']/h).round(6),axis=0,return_inverse=True)
    inv=inv.ravel()
    t=inv[m['f']]
    x,y,z=v.T
    # Collapse duplicate UV rows for the solve only. Each edge has one
    # cost regardless of how many triangles share it.
    edges=np.column_stack([t.ravel(),np.roll(t,-1,axis=1).ravel()])
    edges=np.unique(np.sort(edges,axis=1),axis=0)
    edges=edges[edges[:,0]!=edges[:,1]]
    edges=np.vstack((edges,edges[:,::-1]))
    lengths=np.linalg.norm(v[edges[:,0]]-v[edges[:,1]],axis=1)
    n=len(v)
    g=sparse.csr_matrix((lengths,edges.T),shape=(n,n))
    def dist(mask):
        return np.minimum(.66,dijkstra(g,indices=np.flatnonzero(mask),min_only=True))
    w=np.zeros((n,len(a.names)),dtype=float)
    hip=a.at('pelvis')[2]/h
    # A centre seam on a short, wide stance may otherwise take five
    # influences (pelvis, two hips and two knees). Taper the opposite leg
    # sooner on this extra solve. Keep the four-weight mass test unchanged.
    extended=any(abs(a.at('palm'+s)[0]-a.at('shoulder'+s)[0])>=.14*h for s in 'LR')
    overlap=.013 if extended else .03
    for side,s in [('L',-1),('R',1)]:
        shoulder,elbow,wrist,palm=[a.at(k+side)/h for k in ('shoulder','elbow','wrist','palm')]
        root,knee,ankle,toe=[a.at(k+side)/h for k in ('hip','knee','ankle','toe')]
        u=s*y
        axis=(palm-shoulder)/np.linalg.norm(palm-shoulder)
        at=(v-shoulder)@axis
        radius=np.linalg.norm((v-shoulder)-at[:,None]*axis,axis=1)
        fore=(u>s*elbow[1]-.015)&(radius<.109)&(at>.055)
        torso=(u<.57*s*shoulder[1])|(z>shoulder[2]+.092)|(radius>.169)|(z<hip-.055)
        if fore.sum()<24 or np.count_nonzero(fore&(np.linalg.norm(v-palm,axis=1)<.079))<12:return
        arm=dist(fore)
        back=dist(torso&~fore)
        # A gap in space does not imply a route down the sleeve. Even a
        # fused armpit must also lie within the arm corridor.
        active=ramp(.5+(back-arm+.032)/.30)
        active*=ramp((.29-radius)/.192)*ramp((u-.38*s*shoulder[1])/.125)*ramp((.20+at)/.236)
        active[arm>=.66]=0.
        chain(a,w,active,['shoulder'+side,'elbow'+side,'wrist'+side,'palm'+side],at,
              [((elbow-shoulder)@axis,.145),((wrist-shoulder)@axis-.010,.086),((palm-shoulder)@axis-.01,.062)])
        boot=(u>.012)&(z<hip*.50)&(np.abs(x-ankle[0])<.183)&(np.abs(u-s*ankle[1])<.14)
        if boot.sum()<24 or np.count_nonzero(boot&(np.linalg.norm(v-ankle,axis=1)<.085))<12:return
        foot=dist(boot)
        pelvis=dist(((z>hip+.05)|(x<root[0]-.172)|(u<-.02))&~boot)
        leg=ramp(.5+(pelvis-foot+.038)/.315)
        leg*=ramp((u+overlap)/.076)*ramp((x-root[0]+.226)/.167)*ramp((hip+.08-z)/.17)
        leg[foot>=.66]=0.
        flex=ramp((knee[2]-z)/.146+.5)
        low=ramp((ankle[2]-z)/.093+.56)
        end=ramp((x-ankle[0]-.009)/.083)
        for key,factor in [('hip',1-flex),('knee',flex*(1-low)),
                           ('ankle',flex*low*(1-end)),('toe',flex*low*end)]:
            w[:,a.index[key+side]]=leg*factor
    remain=np.maximum(0.,1.-w.sum(1))
    waist=a.at('waist')[2]/h
    chest=a.at('chest')[2]/h
    neck=a.at('neck')[2]/h
    chain(a,w,remain,['pelvis','waist','chest','neck','head'],z,
          [((hip+waist)*.5,.16),((waist+chest)*.5,.15),(neck-.051,.115),(neck+.014,.10)])
    w/=np.maximum(w.sum(1,keepdims=True),1.e-9)
    # Diffuse on the same edge graph, tethered to the initial fields.
    g.data=1./np.maximum(g.data,.002)
    N=sparse.diags(1./np.maximum(g@np.ones(n),.01))@g
    first=w.copy()
    for _ in range(22):w=.098*first+.902*(N@w)
    return w[inv]

def rebind(a):
    pred=solve(a)
    if pred is None or not np.isfinite(pred).all() or pred.min()<0:return False
    rows=np.argsort(-pred,axis=1,kind='stable')[:,:4]
    values=np.take_along_axis(pred,rows,axis=1)
    mass=values.sum(axis=1,keepdims=True)
    if mass.min()<.94 or mass.max()>1.001:return False
    values/=mass
    m=a.surface()
    # A smooth solution obtained by freezing a hand to the jacket is
    # unusable. Test support on the ACTUAL four retained influences.
    for side in 'LR':
        for key,bones,limit in [('palm',('palm','wrist'),.68),('elbow',('shoulder','elbow'),.68),
                                ('ankle',('ankle','toe'),.34),('knee',('hip','knee'),.66)]:
            d=np.linalg.norm(m['v']-a.at(key+side),axis=1)/a.h
            close=d<min(d.min()+.041,.082)
            if close.sum()<12:return False
            match=np.isin(rows[close],[a.index[k+side] for k in bones])
            if np.sum(values[close]*match)/close.sum()<limit:return False
    m['joints'][:]=rows
    m['weights'][:]=values
    return True


def retry(key,folder,base,probe):
    """Only after earlier local fixes fail on an otherwise sound biped."""
    from pose import Actor
    from sleeve_fit import validate
    prior=base.get('recovery',{})
    if (base.get('kind')!='biped' or base.get('accepted') is not False
            or {n for n,ok in base['checks'].items() if not ok}!={'no widespread stretching'}
            or prior.get('result') not in ('guard','unchanged','rejected')
            or key.endswith('_meshy') or not base.get('tests')
            or any((folder/f).exists() for f in ('anchors.npz','body.bin','body.version'))):
        return base
    try:
        a=Actor(folder)
        if a.key!=key or not rebind(a):return base
        repair=dict(original=base['checks'],methods=[*prior.get('methods',[]),'surface_paths'],result='guard')
        base=dict(base,recovery=repair)
        with tempfile.TemporaryDirectory(prefix='.paths-',dir=folder) as scratch:
            trial=Path(scratch)
            shutil.copyfile(folder/'rig.json',trial/'rig.json')
            with np.load(folder/'surface.npz',allow_pickle=False) as raw:
                data=dict(raw)
            for field in ('joints','weights'):data[field]=a.surface()[field]
            np.savez(trial/'surface.npz',**data)
            # Float, holdout and the exported byte weights all need to
            # pass. This also bounds the single worst edge in every pose.
            verdict=validate(key,trial,max(row['max'] for row in base['tests']),probe)
            if not verdict:return base
            clean,extra,packed=verdict
            repair.update(result='accepted',remaining=[],holdout=extra,packed=packed)
            (trial/'surface.npz').replace(folder/'surface.npz')
            return dict(clean,recovery=repair)
    except (ValueError,KeyError,IndexError,ArithmeticError):
        return base
