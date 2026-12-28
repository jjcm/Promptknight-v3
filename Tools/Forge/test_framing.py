"""Measure 3D recovery with the actual skinned mesh and known moving cameras.

Only the test creates observations. It uses a private temporary working
directory. Every missing or noisy joint is identical between both fits.
"""
import sys, tempfile, os, json, argparse
from pathlib import Path
from contextlib import contextmanager
import cv2
import numpy as np
import pose, camera, fit, lenses, studio, lenspair


@contextmanager
def sandbox():
    start=Path.cwd()
    with tempfile.TemporaryDirectory(prefix="night-zoom-") as temp:
        try:
            os.chdir(temp)
            yield
        finally:
            os.chdir(start)


def sequence(actor,cfg,power,lag):
    n=124
    phase=np.arange(n)
    delta=lag*np.sin(np.pi*phase/(n-1))**2
    cycle=phase/(n-1)
    zoom=1.+power*pose.ease(cycle/.33)*(.93+.07*np.sin(phase/11))
    pan=power*16.*np.sin(cycle*np.pi*1.6)
    loc=cfg['layout']
    mpp=100*loc['M_PER_PX']
    wf=loc['W_FRONT']
    ground=loc['GROUND_V']
    project=lambda m,angle,w,scale,dz:studio.project(m,w,720,studio.camera(angle),mpp/scale,ground+dz)[0]
    def animate(i):
        return pose.sample(actor,i/22.+.03,speed=1.9*pose.ease(i/8.),idle=.17*np.sin(i*2.*np.pi/22))
    indices=np.unique(np.r_[phase[::4],n-1])
    truth=[]
    front=[]
    rows=[]
    for i in phase:
        s=animate(i)
        f=animate(i-delta[i])
        truth.append(camera.estimate(s,cfg))
        front.append(camera.estimate(f,cfg)[:,[1,2]]*(-zoom[i]/mpp)+[wf*.5,ground+pan[i]])
        if i not in indices:continue
        f_image=project(actor.deform(f),0,wf,zoom[i],pan[i])
        s_image=project(actor.deform(s),90,1280-wf,1.,0.)
        mix=np.hstack((f_image,s_image))
        # Treat the render as a raw H3 frame. The calibration routine
        # never sees the actor mask, 3D points or exact lens settings.
        view=np.full((720,1280,3),127,dtype='uint8')
        view[ground:]=155
        view[mix[:,:,3]>0]=mix[:,:,:3][mix[:,:,3]>0]
        compressed=cv2.imencode('.jpg',view,[cv2.IMWRITE_JPEG_QUALITY,85])[1]
        rows.append(lenspair.observe(cv2.imdecode(compressed,1),wf))
    truth=np.array(truth)
    side=truth[:,:,[0,2]]*[1./mpp,-1./mpp]+[loc['W_SIDE']*.5,ground]
    rows=np.array(rows)
    framing=lenspair.from_samples(rows,indices,n,ground)
    error=np.abs(framing[:,0]-zoom)
    rng=np.random.default_rng(7317)
    observations=dict(names=np.array([v['name'] for v in cfg['keypoints']]),fps=24.)
    for camera_name,clean in [('front',np.array(front)),('side',side)]:
        seen=clean+rng.normal(0,2.,clean.shape)
        occluded=rng.random(clean.shape[:2])<.046
        occluded[0]=False
        seen[occluded]+=rng.uniform(-55.,55.,seen[occluded].shape)
        observations[camera_name+'_uv']=seen
        observations[camera_name+'_conf']=np.where(occluded,.08,.92)
    return truth,observations,framing,error


def study(folder,power,lag):
    actor=pose.Actor(folder)
    assert actor.kind=='serpent'
    key=actor.key
    cfg=camera.design(actor)
    cfg['bind']=str(folder)
    assets=Path('assets')/key
    assets.mkdir(parents=True,exist_ok=True)
    (assets/'creature.json').write_text(json.dumps(cfg))
    base=Path('runs')/key
    (base/'cues').mkdir(parents=True,exist_ok=True)
    (base/'cues/run.json').write_text(json.dumps(dict(action='run',ref='ref.png')))
    clips=base/'clips/run'
    clips.mkdir(parents=True,exist_ok=True)
    actual,obs,framing,error=sequence(actor,cfg,power,lag)
    report=dict(zoom_factor=round(1.+power,2),shift_frames=lag,actual_peak=round(float(framing[:,0].max()),4),
                median_scale_error=round(float(np.median(error)),5),p95_scale_error=round(float(np.percentile(error,95)),5))
    for name in ('original','corrected'):
        if name=='corrected':obs['framing']=framing
        np.savez(clips/'det.npz',**obs)
        c=lenses.Capture(key,'run')
        optimizer=fit.MotionFit(c)
        _,_,points=optimizer.solve(470)
        distance=np.linalg.norm(points-actual,axis=-1)
        report[name]=dict(mean_cm=round(float(distance.mean()),4),p95_cm=round(float(np.percentile(distance,95)),4),
                          p95_head_cm=round(float(np.percentile(distance[:,actor.index['head']],95)),4))
    return report


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('--out',type=Path)
    args=p.parse_args()
    folder=args.folder.resolve()
    cv2.setNumThreads(1)
    output=[]
    with sandbox():
        for power,lag in [(0.,0.),(0.,2.),(.61,0.),(1.36,0.),(1.18,2.)]:
            r=study(folder,power,lag)
            print(json.dumps(r),flush=True)
            output.append(r)
    if args.out:args.out.write_text(json.dumps(output,indent=2)+'\n')
    for r in output:
        if r['zoom_factor']==1.:assert r['original']==r['corrected']
        else:
            assert r['corrected']['p95_cm']<r['original']['p95_cm']*.45
            assert r['corrected']['p95_cm']<7.
