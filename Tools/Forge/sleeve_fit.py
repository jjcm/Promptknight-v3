"""A second, pre-filming arm fit for a broad head above much shorter sleeves.

Only the original fit may nominate the problem. A new socket must be supported
by negative space on BOTH sides, followed by three substantial cross sections.
Dimensions below are fractions of total height in the oriented neutral pose.
"""
import numpy as np


def trace(points,hip,d,*,inside=False):
    x,y,z=points.T
    seam,pit,old=(d[k] for k in ('seam','pit','shoulder'))
    if not (.10<seam<.27 and hip+.055<pit<hip+.19 and .15<old-pit<.31):return
    hands={}
    edges=[]
    for side,sign in (('R',1),('L',-1)):
        u=sign*y
        # Locate the hand below the head so a large ear cannot set its reach.
        band=(z>hip-.12)&(z<pit+.08)&(np.abs(x)<.205)
        if np.count_nonzero(band)<180:return
        reach=float(np.quantile(u[band],.999))
        span=reach-seam
        if not .115<span<.315:return
        distal=band&(u>reach-.035)
        if distal.sum()<46:return
        tip,end=np.mean(np.quantile(np.c_[x[distal],z[distal]],[.04,.96],axis=0),axis=0)
        if not (hip-.093<end<pit-.019):return
        # Read the lower and upper faces of an actual air gap. Require the
        # gap to continue across several cuts instead of trusting one hole.
        cuts=[]
        slab=(np.abs(x-tip)<.106)&(z>=pit-.027)
        # On a wider, three-contact body the cheek ends early. Probe
        # nearer the torso where its gap above the sleeve is still visible.
        origin=.002 if inside else .022
        for offset in np.arange(origin,origin+.044,.004):
            line=np.sort(z[slab&(np.abs(u-seam-offset)<.011)])
            for i in np.flatnonzero(np.diff(line)>.038):
                lo,hi=line[i:i+2]
                if (24<=i<len(line)-24 and pit+.062<lo<min(pit+.17,old-.056)
                        and hi<old+.06):
                    cuts.append((offset,lo,hi))
                    break
        pairs=[row for row,sibling in zip(cuts,cuts[1:])
               if sibling[0]-row[0]<.005 and abs(row[1]-sibling[1])<.032]
        if not pairs:return
        _,cap,ceiling=pairs[0]
        edges.append([tip,reach,cap,ceiling])
        arm=[]
        below=(np.abs(x-tip)<.084)&(z>hip-.12)&(z<min(pit+(.16 if inside else .11),cap+.01))
        for fraction in (.26,.54,.73):
            across=seam+fraction*span
            part=below&(np.abs(u-across)<.012)
            if np.count_nonzero(part)<45:return
            lo,hi=np.quantile(np.c_[x[part],z[part]],[.065,.935],axis=0)
            if np.min(hi-lo)<.022 or np.max(hi-lo)>(.198 if inside else .178):return
            fore,level=.5*(hi+lo)
            arm.append([fore,sign*across,level])
        elbow,wrist,palm=arm
        if not (pit-.042<elbow[2]<cap and palm[2]-.014<wrist[2]<elbow[2]+.01
                and .043<elbow[2]-palm[2]<.19):return
        hands[side]=np.asarray(arm)
    if np.any(np.ptp(edges,axis=0)>[.064,.058,.042,.061]):return
    if np.max(np.abs(hands['R']-hands['L']*[1,-1,1]))>.062:return
    front,_,cap,ceiling=np.mean(edges,axis=0)
    return dict(hanging=hands,shoulder=pit+.62*(cap-pit),socket=seam-.026,
                cap=cap,collar=min(.5*(ceiling+cap),cap+.012),sleeve_front=front)


def propose(a):
    import torso
    if a.kind!='biped' or a.spec.get('landmarks') or a.spec.get('winged'):return
    if set(a.aux)&{'drape','low_tail','collar','centaur','rear_mount','claws'}:return
    d=a.aux.get('torso')
    if not d or set(d)&{'case','hinges','breast','wing_mount','hanging','sleeve_front'}:return
    if any(not 0<a.length('wrist'+s)<.60*a.length('elbow'+s) for s in 'RL'):return
    m=a.surface()
    if 'bind_vital' in m:return
    points=torso.silhouette(m['v'],m['f'])/a.h
    scaled={k:d[k]/a.h for k in ('seam','pit','shoulder')}
    fit=trace(points,a.aux['hipZ']/a.h,scaled)
    if not fit:return
    return shape(d,fit,a.h)


def shape(d,fit,h,**extras):
    arms={s:(chain*h).tolist() for s,chain in fit['hanging'].items()}
    return dict(d,hanging=arms,**extras,**{k:float(v*h) for k,v in fit.items() if k!='hanging'})

def separate(rig,points,w):
    """Keep a broad cheek on the head and a rear overhang on the torso."""
    def band(v):
        u=np.clip(v,0.,1.)
        return u*u*(3.-2.*u)
    h=rig.size[2]
    d=rig.aux['torso']
    x,y,z=points.T/h
    hip=rig.aux['hipZ']/h
    # The arm cuts end at the back edge of the measured sleeve. Fade the
    # rest onto the spine, preserving the normal leg fit near the floor.
    rear=(band((d['sleeve_front']/h-.085-x)/.106)*band((np.abs(y)-.026)/.117)
          *band((z-hip+.249)/.136))
    waist=band((z-hip+.096)/.192)
    chest=band((z-hip-.013)/.149)
    out=w*(1.-rear[:,None])
    out[:,rig.names.index('pelvis')]+=rear*(1.-waist)*(1.-chest)
    out[:,rig.names.index('waist')]+=rear*waist*(1.-chest)
    out[:,rig.names.index('chest')]+=rear*chest
    skull=band((z-d['collar']/h+.037)/.087)
    out*=1.-skull[:,None]
    out[:,rig.names.index('head')]+=skull
    return out

def rebuild(a,shape,target):
    from copy import deepcopy
    import anatomy
    with np.load(a.folder/'surface.npz',allow_pickle=False) as source:
        surface=dict(source)
    # The production stitch pass stores positions in float32. Layout and
    # metadata use the same float64 arithmetic as the original GLB reader.
    m=dict(surface,v=surface['v'].astype(np.float64))
    rig=anatomy.Rig.__new__(anatomy.Rig)
    rig.spec=deepcopy(a.spec)
    rig.conversion=deepcopy(a.meta['conversion'])
    if 'rear_center' in shape:
        # Express the exact same mesh in its new reference frame. The
        # conversion offset keeps correspondence with the source GLB.
        shift=shape['rear_center']
        m['v'][:,0]-=shift
        surface['v']=m['v'].astype(surface['v'].dtype)
        rig.conversion['offset_xy'][0]+=shift
    rig.layout(m,sleeves=shape)
    if rig.names!=a.names or not np.array_equal(rig.parent,a.parent):return False
    if rig.aux.get('torso') is not shape:return False
    rig.weights(m)
    anatomy.fit_hands(rig,m,allow_mount=False)
    for side in 'RL':
        upper,lower,hand=[np.linalg.norm(rig.p[q+side]-rig.p[p+side])/a.h
                           for p,q in (('shoulder','elbow'),('elbow','wrist'),('wrist','palm'))]
        if not (.043<upper<.24 and .047<lower<.245 and .022<hand<.117 and
                .52<lower/upper<1.84):return False
    # Apart from the optional constant origin shift only the weights and
    # joint indices change. Keep repairs, UVs, normals and maps intact.
    surface.update(joints=m['joints'],weights=m['weights'])
    anatomy.save(surface,rig,target)
    return True


def validate(key,target,previous,probe):
    import json
    import influences
    from pose import Actor
    if not np.isfinite(previous):return
    def check(phase):
        if not probe(key,target,phase=phase):return
        passed=json.loads((target/'fitcheck.json').read_bytes())
        if (passed['key']==key and passed['kind']=='biped' and passed['accepted'] is True
                and passed['tests'] and all(0<row['max']<min(12.,previous) for row in passed['tests'])):
            return passed
    regular=check(0.)
    if not regular:return
    extra=check(.109)
    if not extra:return
    # Check a third set of poses with the game's actual byte apportionment.
    # The original float candidate is retained for training and export.
    actor=Actor(target)
    packed=influences.quantize(actor).astype('f')/255.
    path=target/'surface.npz'
    save=target/'float.npz'
    path.replace(save)
    with np.load(save,allow_pickle=False) as raw:
        np.savez(path,**dict(dict(raw),weights=packed))
    final=check(.41)
    if not final:return
    save.replace(path)
    return regular,extra['tests'],final['tests']


def install(folder,target):
    """Back up each old file before installing any new one.

    A worker only writes its binding checkpoint after this returns. A hard
    restart before that checkpoint starts again from the saved sculpt.
    """
    from shutil import copyfile
    names=('landmarks.jpg','surface.npz','rig.json')
    backup=target/'original'
    backup.mkdir()
    changed=[]
    for name in names:
        if not (target/name).is_file():raise ValueError('Incomplete sleeve fit')
        if (folder/name).exists():copyfile(folder/name,backup/name)
    try:
        for name in names:
            (target/name).replace(folder/name)
            changed.append(name)
    except BaseException:
        for name in reversed(changed):
            if (backup/name).exists():(backup/name).replace(folder/name)
            else:(folder/name).unlink()
        raise


def retry(key,folder,base,probe):
    """One deterministic candidate, after local weight fixes and before film."""
    from pathlib import Path
    import tempfile
    from pose import Actor
    failed={name for name,ok in base['checks'].items() if not ok}
    if (base.get('kind')!='biped' or base.get('accepted') is not False
            or base.get('recovery',{}).get('result') not in ('unchanged','rejected','guard')
            or not failed or not failed<={'no widespread stretching','weighted palmL','weighted palmR'}
            or any((folder/f).exists() for f in ('anchors.npz','body.bin','body.version'))
            or key.endswith('_meshy')):return base
    with tempfile.TemporaryDirectory(prefix='.sleeves-',dir=folder) as tmp:
        trial=Path(tmp)
        try:
            a=Actor(folder)
            if a.key!=key:return base
            if 'case' in (a.aux.get('torso') or {}):
                if failed!={'no widespread stretching'}:return base
                import case_fit
                shape=case_fit.propose(a)
                builder,method=case_fit.rebuild,'case_sleeves'
            else:
                shape=propose(a)
                builder,method=rebuild,'sleeves'
            if not shape:return base
            repair=dict(original=base['checks'],methods=[method],result='guard')
            base=dict(base,recovery=repair)
            if not builder(a,shape,trial):return base
            previous=max(row['max'] for row in base['tests'])
            verdict=validate(key,trial,previous,probe)
            if not verdict:return base
            clean,extra,packed=verdict
            repair.update(result='accepted',remaining=[],holdout=extra,packed=packed)
        except (ValueError,KeyError,IndexError,ArithmeticError):
            return base
        # Disk errors must escape as infrastructure errors. They do not
        # justify spending another sculpt on the same prompt.
        install(folder,trial)
        return dict(clean,recovery=repair)
