"""Keep a single clock for every large feature visible in a zoom shot."""
import numpy as np
import cv2
import portrait_zoom,pinna_fit


class Shot:
    def __init__(self,data,frames):
        self.frames=frames
        self.info={}
        self.curves={}
        self.stable=frames
        self.enabled=False
        self.data=data
        if data.tag=='human':
            import human_read
            mouth,desc=human_read.measure(data,frames)
            if desc:
                self.info['smile']=desc
                self.curves['smile']=mouth
            return
        if not any(f.get('external') or (data.dog and f['name']=='mandible') for f in data.features):return
        fit=portrait_zoom.Fit(data)
        track=fit.track(frames)
        if track is None:return
        self.camera,self.confidence=track
        self.enabled=True
        zoom=np.linalg.norm(self.camera[:,:,0],axis=1)
        self.info.update(zoom=np.round([zoom.min(),zoom.max()],3).tolist(),
                         registered=int(np.sum(self.confidence>.25)))
        import mouth_read
        if np.ptp(zoom)>.146:
            self.stable=[fit.stabilize(frame,M) for frame,M in zip(frames,self.camera)]
        registered=self.stable
        if registered is frames:registered=[fit.stabilize(frame,M) for frame,M in zip(frames,self.camera)]
        mouth,desc=mouth_read.measure(data,registered,self.confidence)
        if desc:
            self.info['smile']=desc
            self.curves['smile']=mouth
        curves,result=pinna_fit.measure(data,frames,fit,*track)
        if result:
            self.info['folds']=result
            self.curves['fold']=curves

    def integrate(self,signal):
        from muscles import smooth
        if 'fold' in self.curves:
            fold=self.curves['fold']
            influence=smooth(np.linalg.norm(fold[:,:,1:],axis=2)/.534)
            signal=signal+influence*(fold[:,:,0]-signal)
        return signal


def clock(curves,label,track):
    # Keep the rise and fall of a large observed gesture. In a short edit
    # compress its held centre, rather than beginning on a fully bent pose.
    tracks=[curves[key+'_'+label] for key in ('fold','smile') if key+'_'+label in curves]
    if not tracks:return
    full=len(tracks[0])
    period=track['length']*24.
    n=len(track['poses'])
    order=np.arange(n)/max(1,n-(not bool(track['loop'])))
    signal=np.zeros(full)
    for c in tracks:
        amp=np.linalg.norm(c.reshape(full,-1),axis=1)
        signal=np.maximum(signal,amp/max(1.e-5,amp.max()))
    idx=np.flatnonzero(signal>.05)
    if len(idx)<5:return
    x0=max(0.,idx[0]-6.)
    x1=min(full-1.,idx[-1]+6.)
    when=min(period,full-1.)
    if x1-x0<=when:
        return np.clip((x1+x0-when)/2,0.,full-1.-when)+order*when
    from scipy.interpolate import PchipInterpolator
    dst=min(.367,14./max(1.,when))
    src=min(14.,(x1-x0)*.279)
    return PchipInterpolator([0.,dst,1.-dst,1.],[x0,x0+src,x1-src,x1])(order)


def evaluate(samples,time,span,loop):
    from scipy.interpolate import PchipInterpolator
    from muscles import smooth
    n=len(time)
    t=np.arange(n)
    rate=(n-(not loop))/span
    edge=np.minimum(t,t[::-1]+int(loop))
    q=PchipInterpolator(np.arange(len(samples)),samples,axis=0)(time.clip(0.,len(samples)-1))
    q*=smooth(edge/max(2.,min(.165*rate,n*.235))).reshape(-1,*([1]*(q.ndim-1)))
    return q
