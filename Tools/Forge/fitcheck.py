"""Reject bad rig assignments before spending a video session. Run on Sabin.

Check the actual four-influence surface, not just the rest-joint layout.
Duplicate UV seams are deliberately included in the crack test. Tiny edges
and faces are excluded from strain measurement only.
"""
from pathlib import Path
import json
import numpy as np
from pose import Actor,sample

TRIALS=[dict(speed=1.72),dict(speed=.9,direction=-.76),dict(air=1.,speed=.5),
            dict(g=0,aim=1),dict(g=1,aim=.33,speed=1.5),dict(g=2,reload=.8),
            dict(g=3,crouch=1,pitch=.21),dict(g=4,pitch=-.28)]

def probe(key,where=None,*,phase=0.):
    where=where or Path("Binds")/("Meshy" if key.endswith("_meshy") else "Local")/key.removesuffix("_meshy")
    a=Actor(where)
    m=a.surface()
    w,j,v,f=(m[x] for x in ("weights","joints","v","f"))
    n=len(a.p)
    checks={}
    def expect(test,name):
        checks[name]=bool(test)
        if not test:print("Outside envelope:",key,name,flush=True)
    expect(1200<len(v)<180000 and 1000<len(f)<150000 and f.min()>=0 and f.max()<len(v),"surface")
    expect(all(np.isfinite(k).all() for k in [a.p,w,v,m['tan'],m['uv'],m['n']]),"finite")
    count=4+6*(a.aux.get('pairs',0)+int('claws' in a.aux))
    if 'claws' in a.aux:
        import chela
        expect(a.kind=='crawler' and a.aux.get('pairs') in (2,3,4,5) and len(a.aux['feet'])==2*a.aux['pairs'] and a.names[-6:]==chela.names('R')+chela.names('L')
               and a.parent[-6:].tolist()==[0,n-6,n-5,0,n-3,n-2],'independent claws')
    expect(n==dict(biped=23,quadruped=26,hover=14,serpent=20,crawler=count,ray=26,radial=83)[a.kind] and (a.parent[1:]<np.arange(1,n)).all() and
           a.parent[1:].min()>=0 and a.parent[0]==-1 and len(set(a.names))==n,"skeleton")
    expect(j.shape==w.shape==(len(v),4) and j.min()>=0 and j.max()<n and w.min()>=0 and
           np.abs(w.sum(1)-1).max()<.00015,"weights")
    if not all(checks.values()):
        (where/'fitcheck.json').write_text(json.dumps(dict(key=key,kind=a.kind,checks=checks,accepted=False)))
        return False
    digest={}
    mass=np.bincount(j.ravel(),weights=w.ravel(),minlength=n)/len(j)
    for side in ('R','L'):
        tips=dict(hover=['fin'+side+'2'],serpent=['tail12','neck'],crawler=[k for k in a.aux.get('feet',[]) if k.endswith(side)],biped=['toe'+side,'palm'+side],quadruped=['front'+side,'back'+side],ray=['fin'+side+'7','tail7'],
                  radial=['t%d_9'%k for k in range(0 if side=='R' else 4,4 if side=='R' else 8)])[a.kind]
        for name in tips:
            i=a.index[name]
            expect(mass[i]>.00015 and np.count_nonzero(w[j==i]>.19)>=9,'weighted '+name)
            if name.startswith(('front','back','toe','pad')):
                expect(a.at(name)[2]<a.h*.16,'rest floor '+name)
            digest[name]=round(float(mass[i]),6)
    if 'claws' in a.aux:
        for side in 'RL':
            for joint in chela.names(side):
                k=a.index[joint]
                expect(mass[k]>.00015 and np.count_nonzero(w[j==k]>.19)>=9,'weighted '+joint)
            name='claw'+side
            expect(name not in a.aux['feet'] and a.at(name)[2]>a.h*.13,'free '+name)
            digest[name]=round(float(mass[a.index[name]]),6)
        import pincer
        pin=pincer.stamp(a)
        if a.aux['claws'].get('raised'):
            expect(bool(pin),'paired upper grip sockets')
            stalks=a.aux['claws'].get('stalks')
            if stalks:
                tips=np.asarray(stalks)
                expect(tips.shape==(2,3) and np.isfinite(tips).all(),'balanced stalks')
                skull=(w*(j==a.index['head'])).sum(axis=1)
                for side,tip in zip('LR',tips):
                    zone=skull[np.linalg.norm(v-tip,axis=1)<.041*a.h]
                    expect(len(zone)>9 and np.median(zone)>.72,'stalk attached '+side)
        if pin:
            pincer.check_layout(a)
            (where/'rig.json').write_text(json.dumps(a.meta,indent=2)+'\n')
    if a.kind=='biped':
        import wing_arms
        hands=wing_arms.contact_distances(a.names,a.p,m)
        expect(wing_arms.supported(hands,a.h,refit='separate_arms' in a.aux),
               'palm surface reach')
    expect(mass[a.index["head"]]>.015,'head')
    length=np.linalg.norm(a.rel[1:],axis=-1)
    expect(length.min()>.11 and length.max()<.55*a.size.max(),'bone lengths')
    # Probe the mounted long rifle as well as the shortest support distance.

    u,h=np.vstack([f[:,[k,(k+1)%3]] for k in range(3)]).T
    d=np.linalg.norm(v[u]-v[h],axis=-1)
    good=d>max(.2,a.size.max()*.00165)
    u,h,d=(arr[good] for arr in (u,h,d))
    _,anchor,index=np.unique(np.round(v*500.),axis=0,return_index=True,return_inverse=True)
    tie=anchor[index.flatten()]
    measures=[]
    mounted='rear_mount' in a.aux
    if mounted:
        import rider_mount
        secured=rider_mount.check(a,v)
    # A repositioned, separately surfaced load must stay seated on the
    # second set of timings too, even if the first assignment passes.
    # Do the same for a reoriented flight frame. A visible tip can
    # still have a folding problem between the standard samples.
    pitched=a.kind=='ray' and 'wing_frame' in a.meta.get('conversion',{})
    phases=(0.,.109) if (mounted or pitched) and phase==0. else (phase,)
    for i,kwargs in enumerate(TRIALS*len(phases)):
        cycle,frame=divmod(i,len(TRIALS))
        pose=sample(a,.11+frame*.23+phases[cycle],**kwargs)
        r=a.deform(pose)['v']
        expect(np.isfinite(r).all(),"pose "+str(i))
        if mounted:secured=secured and rider_mount.check(a,r)
        strain=np.linalg.norm(r[u]-r[h],axis=-1)/d
        crack=float(np.max(np.linalg.norm(r-r[tie],axis=-1)))
        q99,q999=np.quantile(strain,[.99,.999])
        measures.append(dict(trial=kwargs,p99=float(q99),p999=float(q999),crack_cm=crack,max=float(strain.max())))
    values=[max(x[k] for x in measures) for k in ('p99','p999','crack_cm','max')]
    expect(values[0]<3.25 and values[1]<7.4,'no widespread stretching')
    expect(values[2]<1.,'seams')
    if mounted:
        expect(secured,'rear mount contact')
        expect(values[3]<12.,'peak stretch')
    report=dict(key=key,kind=a.kind,checks=checks,surface_mass=digest,tests=measures,accepted=all(checks.values()))
    if a.kind=='biped':
        report['hand_surface_cm']={k:round(d,3) for k,d in hands.items()}
    if pitched:report['alignment']='wing_frame'
    if 'claws' in a.aux:report['sockets_cm']=pin
    (where/'fitcheck.json').write_text(json.dumps(report,indent=2))
    print(key,len(v),n,'strain %.2f/%.2f  crack %.3f cm  peak %.2f'%tuple(values),report['accepted'],flush=True)
    return report['accepted']


def initial(key,where=None,*,transfer=False,capture=None):
    """The only point where a failed assignment may be changed."""
    where=where or Path('Binds/Local')/key
    path=where/'fitcheck.json'
    path.unlink(missing_ok=True)
    accepted=probe(key,where)
    if capture is not None:capture()
    if accepted:
        if not transfer and path.is_file():
            from rear_contact import challenge
            guarded=challenge(key,where,json.loads(path.read_bytes()),probe)
            if guarded:
                path.write_text(json.dumps(guarded,indent=2))
                return guarded['accepted']
        return True
    from fit_recovery import correct
    result=correct(key,where,json.loads(path.read_bytes()),probe,TRIALS,transfer=transfer)
    if not transfer and not result['accepted'] and result.get('kind')=='biped':
        from sleeve_fit import retry
        result=retry(key,where,result,probe)
        if not result['accepted']:
            import surface_paths
            result=surface_paths.retry(key,where,result,probe)
    path.write_text(json.dumps(result,indent=2))
    return result['accepted']


if __name__=="__main__":
    import argparse
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('actors',nargs='+')
    mode=cli.add_mutually_exclusive_group()
    mode.add_argument('--repair',action='store_true',help='Initial local fit only, before any filming or reader training')
    mode.add_argument('--verify-contour',action='store_true',help='Test the reconstructed surface at two sets of motion phases')
    args=cli.parse_args()
    if args.repair and (Path('binding.json').exists() or Path('tracking.json').exists()
                        or any(Path('runs',k,'films').exists() or k.endswith('_meshy') for k in args.actors)):
        cli.error('The fitted surface is already in use')
    def verify(key):
        # Leave the ordinary report on success and the failed one on rejection.
        return probe(key,phase=.41) and probe(key)
    check=initial if args.repair else verify if args.verify_contour else probe
    raise SystemExit(0 if all([check(x) for x in args.actors]) else 1)
