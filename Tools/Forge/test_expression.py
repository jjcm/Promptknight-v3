"""On Sabin, distinguish real cranial controls from camera and skull drift."""
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
import faceview,muscles,expression_rig as rig,facesolve,pose,studio,cv2

def run(key,frames=41):
    home=Path('Expressions')/key
    a=faceview.actor(key)
    doc=muscles.Portrait(a,home)
    m=a.surface()
    ctrls=doc.features
    if not ctrls:return
    samples=[pose.Pose(a) for _ in range(frames)]
    limits=np.array([f['limit'] for f in ctrls])
    names=[f['name'] for f in ctrls]
    t=np.linspace(0.,1.,len(samples))
    truth=.786*limits*np.sin(2.*np.pi*t[:,None]*np.arange(1,1+len(ctrls)))
    shift=np.stack([8.1*np.sin(t*2*np.pi),6.*np.sin(6.*np.pi*t),t*0.],1)
    turn=Rotation.from_rotvec(.042*np.stack([np.sin(2*np.pi*t),np.sin(8*np.pi*t),np.sin(4*np.pi*t)],1)).as_matrix()
    rig.rig(doc,ctrls)
    rig.animate(doc,ctrls,samples,truth)
    # Re-render the same real mesh under translation, camera rotation and
    # expressions. Re-fit from pixels alone, withholding the source pose.
    fit=[];weight=[];clean=[]
    def draw(v,camera,off):
        img,_=studio.project(v,*doc.dim,camera,doc.step,doc.dim[1]*.5,doc.mid-off*doc.step@doc.axes.T)
        img[img[:,:,3]==0,:3]=[79,86,107]
        return img[:,:,2::-1].copy()
    optical=facesolve.Lens(doc,draw(m,doc.axes,np.zeros(3)))
    for shot,R,d in zip(samples,turn,shift):
        full=draw(a.deform(shot),doc.axes@R,d)
        rate,q,*_=optical.fit(full)
        w,*_=optical.fit(draw(m,doc.axes@R,d))
        fit.append(rate)
        weight.append(q)
        clean.append(w)
    fit=np.array(fit)
    q=np.array(weight)
    neutral=np.array(clean)
    result=[]
    for i,name in enumerate(names):
        corr=np.corrcoef(truth[:,i],fit[:,i])[0,1]
        gain=np.dot(truth[:,i],fit[:,i])/np.dot(truth[:,i],truth[:,i])
        residual=np.degrees(np.sqrt(np.mean((truth[:,i]-fit[:,i])**2)))
        false=np.degrees(np.quantile(abs(neutral[:,i]),.95))
        stats=dict(name=name,gain=round(gain,4),correlation=round(corr,4),rms_deg=round(residual,4),
               still_p95_deg=round(false,4),quality=round(q[:,i].mean(),4))
        result.append(stats)
        print(key,name,'r, gain, rms, still, confidence',np.array([corr,gain,residual,false,q[:,i].mean()]).round(3),flush=True)
    np.savez_compressed(home/'test.npz',truth=truth,read=fit,quality=q,still=neutral,limits=limits)
    faceview.write(home/'calibration.json',dict(controls=result,samples=frames))

if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--frames',type=int,default=41)
    opts=p.parse_args()
    cv2.setNumThreads(3)
    for key in opts.keys:run(key,opts.frames)
