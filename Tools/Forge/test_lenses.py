"""Calibrate the film solver against known 3D paths with missing 2D observations.
Use a temporary workspace to prevent diagnostic inputs from entering an edit.
"""
from pathlib import Path
import tempfile,json,os,sys
import numpy as np
from scipy.interpolate import CubicSpline
import camera,fit,lenses,pose,skitter,timing,inspect_motion,readers

def evaluate(folder,lag):
    """Create simulated observations only inside a fresh, isolated tree."""
    here=Path.cwd()
    folder=folder.resolve()
    with tempfile.TemporaryDirectory(prefix='night-lens-study-') as tmp:
        try:
            os.chdir(tmp)
            return _isolated(folder,lag)
        finally:
            os.chdir(here)

def _isolated(folder,lag):
    a=pose.Actor(folder)
    k=a.key
    assert a.kind in ('crawler','hover','serpent')
    assert not list(Path.cwd().iterdir()) and Path.cwd().name.startswith('night-lens-study-')
    cfg=camera.design(a)
    cfg['bind']=str(folder)
    loc=cfg['layout']
    role=Path('assets')/k
    role.mkdir(parents=True,exist_ok=True)
    (role/'creature.json').write_text(json.dumps(cfg))
    n=124
    truth=[]
    for i in range(n):
        sine=np.sin(2*np.pi*i/22.)
        frame=pose.sample(a,i/22.+.03,speed=1.9*pose.ease(i/8.),idle=.17*sine)
        truth.append(camera.estimate(frame,cfg))
    truth=np.stack(truth)
    offset=np.array([loc['W_SIDE']*.5,loc['W_FRONT']*.5,loc['GROUND_V']])
    flat=truth*np.array([1.,-1.,-1.])/(100.*loc['M_PER_PX'])+offset
    phase=np.arange(n)
    error=lag*np.sin(np.pi*phase/(n-1))**2
    front=CubicSpline(phase,flat[:,:,[1,2]])(phase-error)
    side=flat[:,:,[0,2]]
    rng=np.random.default_rng(1956)
    measurements={}
    for view,x in [('front',front),('side',side)]:
        z=x+rng.normal(0.,2.0,x.shape)
        mask=rng.random(z.shape[:2])<.046
        mask[0]=False
        conf=np.where(mask,.081,.912)
        z[mask]+=rng.uniform(-53.,53.,z[mask].shape)
        measurements[view+'_uv']=z
        measurements[view+'_conf']=conf
    dest=Path('runs')/k
    (dest/'cues').mkdir(exist_ok=True,parents=True)
    (dest/'cues'/'run.json').write_text(json.dumps(dict(action='run',ref='ref.png')))
    stage=dest/'clips'/'run'
    stage.mkdir(exist_ok=True,parents=True)
    np.savez(stage/'det.npz',names=[p['name'] for p in cfg['keypoints']],fps=24.,**measurements)
    c=lenses.Capture(k,'run')
    x=fit.MotionFit(c,1.)
    pts,r,q=x.solve(145)
    raw=np.linalg.norm(c.points-truth,axis=-1)
    final=np.linalg.norm(q-truth,axis=-1)
    pads=[a.index[name] for name in a.aux.get('feet',['head','tail2'])]
    # Check phase stability after fitting and contact editing. No recording
    # metadata is manufactured, and no production takes are written.
    take=timing.Take.__new__(timing.Take)
    take.a=a
    take.name=take.key='run'
    take.N=len(pts)
    take.p,take.r=pts,r
    take.t=np.arange(n)
    take.quality=np.mean(np.minimum(np.linalg.norm(q-c.points,axis=2)/c.mpp,54),axis=1)
    take.quality+=9.*(1.-c.weights.mean((1,2)))
    take.source=dict(film=None,reader=None,error=c.residual(q))
    take.hz=24.
    take.channels=CubicSpline(take.t,np.hstack((pts[:,0],r.reshape(n,-1))),axis=0)
    import feet
    shot=feet.gait(take)
    measures=inspect_motion.contact(a,shot,*shot.matrices())
    result=dict(rig=k,reader_layout=readers.family(a.spec),drift_frames=lag,frames=n,observations=int(np.prod(raw.shape)),
                raw_p95_cm=float(np.quantile(raw,.95)),fit_p95_cm=float(np.quantile(final,.95)),
                pad_p95_cm=float(np.quantile(final[:,pads],.95)),phase_error=float(np.mean(abs(c.timeline-phase-error))),
                stride_period=shot.meta['period']['autocorrelation'],max_slip_cm=max((row['integrated_slide_cm'] for row in measures.values()),default=0.))
    print(k,lag,*(str(m)+' %.3f'%v for m,v in list(result.items())[5:]),flush=True)
    return result

if __name__=='__main__':
    root=Path.cwd()
    out=[]
    with tempfile.TemporaryDirectory() as temp:
        os.chdir(temp)
        for name in ['walker6','walker8']:
            for drift in [0.,2.]:
                out.append(evaluate(root/'Binds'/'Local'/name,drift))
        os.chdir(root)
    Path('optics.json').write_text(json.dumps(out,indent=2)+'\n')
    for r in out:
        assert r['pad_p95_cm']<5. and r['fit_p95_cm']<3.8 and r['fit_p95_cm']<r['raw_p95_cm']
        assert abs(r['stride_period']-22.)<1.1 and r['max_slip_cm']<.7
