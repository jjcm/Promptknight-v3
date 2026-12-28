"""Recover synchronized lid and gaze curves from a character's H3 close-ups.

This runs on Sabin's CPU. The fixed reference and tracked brow/cheek pixels
separate head motion from eye motion. A pair of independent measurements
must support a blink before it can reach the exported 60 Hz performance.
"""
from pathlib import Path
import argparse,hashlib,json
import cv2
import numpy as np
from scipy import ndimage as ndi
from scipy.interpolate import PchipInterpolator
cv2.setNumThreads(2)

def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def read(p):return json.loads(p.read_text())
def smooth(x):
    t=np.clip(x,0.,1.)
    return t*t*(3.-2.*t)
def gray(im):return cv2.cvtColor(im,cv2.COLOR_BGR2GRAY)

def registered(ref,movie,boxes,crop=None):
    h,w=ref.shape[:2]
    allowed=np.ones((h,w),'u1')*255
    for box in boxes:
        u,v,x,y=box
        width=(x-u)*.115
        cv2.rectangle(allowed,(round(u-width),round(v-width)),(round(x+width),round(y+width)),0,-1)
    base=gray(ref)
    old=cv2.goodFeaturesToTrack(base,212,.0009,7,mask=allowed,blockSize=7)
    capture=cv2.VideoCapture(str(movie))
    fps=capture.get(cv2.CAP_PROP_FPS)
    if abs(fps-24.)>.01:raise ValueError('Wrong facial camera rate')
    A=np.eye(2,3,dtype='f')
    opt=dict(winSize=(29,29),maxLevel=3,criteria=(3,16,.022))
    try:
        while True:
            ok,img=capture.read()
            if not ok:break
            if crop is not None:img=crop(img)
            if img.shape!=ref.shape:raise ValueError('Unexpected eye camera size')
            g=gray(img)
            quality=0.
            if old is not None and len(old)>=6:
                found,good,err=cv2.calcOpticalFlowPyrLK(base,g,old,None,**opt)
                back,seen,_=cv2.calcOpticalFlowPyrLK(g,base,found,None,**opt)
                close=np.linalg.norm(old-back,axis=2)
                stable=((good>0)&(seen>0)&(close<2.7)&(err<26.)).ravel()
                if stable.sum()>=6:
                    move,inliers=cv2.estimateAffinePartial2D(old[stable],found[stable],
                              method=cv2.RANSAC,ransacReprojThreshold=4.5,maxIters=490,confidence=.991)
                    if move is not None and inliers is not None:
                        center=move@np.array([w*.5,h*.5,1.])
                        quality=float(inliers.sum()/max(7,min(50,len(old))))
                        if (.79<move[0,0]<1.24 and abs(move[0,1])<.221 and
                            abs(center[0]-w*.5)<w*.245 and abs(center[1]-h*.5)<h*.285):
                            A=move.astype('f')
                        else:quality=0.
            yield img,A,min(quality,1.)
    finally:capture.release()

def stabilized(ref,movie,boxes,crop=None):
    import facezoom
    yield from facezoom.correct(ref,boxes,list(registered(ref,movie,boxes,crop)))

SIDE=99
def tile(img,box,A):
    a,b,c,d=box
    w,h=c-a,d-b
    X=np.array([[w/(SIDE-1)*1.91,0.,(a+c)*.5-w*.955],
                [0.,h/(SIDE-1)*1.91,(b+d)*.5-h*.955],[0.,0.,1.]],'f')
    return cv2.warpAffine(img,(A@X).astype('f'),(SIDE,SIDE),
          flags=cv2.WARP_INVERSE_MAP|cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
def lab(im):
    smooth=cv2.GaussianBlur(im,(0,0),.94)
    return cv2.cvtColor(smooth,cv2.COLOR_BGR2LAB).astype('f')

v,u=np.mgrid[-.955:.955:complex(SIDE),-.955:.955:complex(SIDE)]
radius=np.hypot(u,v)
inner=radius<.375
iris=radius<.42
outer=(radius>.566)&(radius<.783)&(np.abs(u)<.59)
aperture=radius<.49
def clusters(p):
    cv2.setRNGSeed(17)
    return cv2.kmeans(p.reshape(-1,3).astype('f'),5,None,(3,11,.3),1,cv2.KMEANS_PP_CENTERS)[2]
def distance(colors,centers):
    best=None
    for c in centers:
        delta=colors-c
        d=delta[:,:,0]**2*.61+delta[:,:,1]**2+delta[:,:,2]**2
        best=np.minimum(best,d) if best is not None else d
    return np.sqrt(best)

class Opening:
    def __init__(self,im):
        c=lab(im)
        self.eye=clusters(c[iris])
        self.face=clusters(c[outer])
        self.gray=c[:,:,0]
        self.rim=np.median(c[outer],axis=0)
        self.dark=np.quantile(self.gray[inner],.14)
        self.light=np.quantile(self.gray[iris],.835)
        self.threshold=self.dark+.36*(self.light-self.dark)
        self.chroma=float(np.median(distance(c,self.face)[inner]))
        self.shiftable=(self.light-self.dark>56.) and self.threshold<157.
        self.still=im
    def read(self,frame):
        c=lab(frame)
        delta=np.median(c[outer],axis=0)-self.rim
        c-=np.clip(delta,[-26,-12,-12],[26,12,12])
        a=distance(c,self.eye)
        b=distance(c,self.face)
        likelihood=smooth((b-a+8.)/29.)*smooth((53.-a)/28.)
        # A shut lid can retain a dark crease. Measure vertical coverage
        # separately from pupil darkness so the eyelash cannot act as a pupil.
        amount=float(likelihood[inner].mean())
        score=(likelihood*aperture).sum(0)
        height=float(np.median(score[37:62])/49.)
        g=c[:,:,0]
        darkness=smooth((self.threshold+11.-g)/22.)*(radius<.45)
        if self.shiftable:
            den=max(1.,darkness.sum())
            x=float((u*darkness).sum()/den)
            y=float((v*darkness).sum()/den)
            dark=float(den/np.count_nonzero(iris))
        else:x=y=dark=0.
        return amount,height,dark,x,y

def normalize(s):
    base=max(float(np.median(s[:3])),np.quantile(s,.812),.045)
    return np.clip(s/base,0,1)
def measure(rows,model):
    amount,height,dark,x,y=rows.T
    support=.53*normalize(amount)+.47*normalize(height)
    if model.shiftable:support=.78*support+.22*normalize(dark)
    active=(support>.78)
    if model.shiftable and np.count_nonzero(active)>=7:
        # Recenter on the first undisturbed eye, with a confidence ramp near
        # occlusion. Never chase a disappearing pupil under a moving eyelid.
        ref=np.flatnonzero(active)[:5]
        x=x-np.median(x[ref])
        y=y-np.median(y[ref])
    else:x,y=np.zeros_like(x),np.zeros_like(y)
    return np.column_stack((1.-support,x,y))

def candidates(l,r,quality):
    both=np.minimum(l[:,0],r[:,0])
    avg=.5*(l[:,0]+r[:,0])
    core=.64*avg+.36*both
    out=np.zeros(len(core))
    seen=[]
    smoothed=ndi.gaussian_filter1d(core,.38)
    regions,count=ndi.label(smoothed>.205)
    for i in range(1,count+1):
        ids=np.flatnonzero(regions==i)
        start=int(ids.min());stop=int(ids.max())
        key=int(ids[np.argmax(core[ids])])
        if start<2 or stop>len(core)-3:continue
        # A single isolated dark measurement with two fully open neighbours
        # is usually the moment a lens switches scale. Require evidence of
        # closure in at least two consecutive frames at 24 Hz.
        if stop==start or stop-start>=32 or both[key]<.489 or core[key]<.606:continue
        if np.mean(quality[ids])<.047:continue
        if max(abs(l[ids,0]-r[ids,0]))>.61:continue
        ref=np.min([np.median(core[max(0,start-5):start]),np.median(core[stop+1:stop+6])])
        if ref>.215:continue
        lower=max(0,start-2);upper=min(len(core),stop+3)
        take=np.arange(lower,upper)
        depth=(core[take]-max(ref+.033,.107))/max(.42,core[key]-max(ref+.033,.107))
        closure=np.clip(1.108*depth,0.,1.)
        closure[[0,-1]]=0.
        out[take]=np.maximum(out[take],closure)
        seen.append(dict(start=start,peak=key,end=stop,score=round(float(core[key]),3),both=round(float(both[key]),3)))
    return out,seen

def solve(eyes,quality):
    a,b=eyes
    close,events=candidates(a,b,quality)
    spread=np.linalg.norm(a[:,1:]-b[:,1:],axis=1)
    consent=(np.maximum(a[:,0],b[:,0])<.34)&(spread<.078)&(quality>.1)
    raw=np.zeros((len(a),2))
    if consent.sum()>20:
        # A shared direction prevents a mismatched pair of wandering pupils.
        idx=np.flatnonzero(consent)
        for k in range(2):
            z=.5*(a[:,k+1]+b[:,k+1])
            f=np.interp(np.arange(len(z)),idx,z[consent])
            gain=ndi.gaussian_filter1d(ndi.median_filter(f,3,mode='nearest'),.68)
            gate=np.clip((np.abs(gain)-.009)/.021,0.,1.)
            raw[:,k]=np.clip(gate*gain,-.116,.116)
    raw*=smooth(np.minimum(np.arange(len(a)),np.arange(len(a))[::-1])/7.)[:,None]
    return np.column_stack([close,raw]),events

def study(ref,boxes,sequence):
    trackers=[Opening(tile(ref,box,np.eye(2,3))) for box in boxes]
    rows,quality,thumbnails=[],[],[]
    for frame,A,score in sequence:
        panels=[tile(frame,box,A) for box in boxes]
        quality.append(score)
        rows.append([t.read(im) for t,im in zip(trackers,panels)])
        thumbnails.append(np.hstack(panels))
    q=np.array(quality)
    matrix=np.array(rows)
    tracks=[measure(matrix[:,k],model) for k,model in enumerate(trackers)]
    curve,events=solve(tracks,q)
    stats=dict(events=events,frames=len(rows),peak_loss=np.max(np.array(tracks)[:,:,0],1).round(4).tolist(),
               consent=round(float(np.mean(q>.09)),4),gaze=np.max(abs(curve[:,1:]),axis=0).round(4).tolist(),
               pigment=[round(t.chroma,3) for t in trackers],pupils=[bool(t.shiftable) for t in trackers])
    return curve,stats,(thumbnails,matrix,q,tracks)

def chart(out,info,curve,events):
    thumbs,matrix,q,tracks=info
    chosen=[ev['peak'] for ev in events][:3]
    if not chosen:chosen=[int(np.argmax(np.minimum(tracks[0][:,0],tracks[1][:,0])))]
    rows=[]
    for j in chosen:
        panel=np.hstack([thumbs[np.clip(j+offset,0,len(q)-1)] for offset in [-5,-2,0,2,5]])
        rows.append(panel)
    graph=np.zeros((145,SIDE*10,3),'u1')
    graph[:]=[48,29,20]
    for i,field in enumerate([q,tracks[0][:,0],tracks[1][:,0],curve[:,0]]):
        x=np.linspace(0,graph.shape[1]-1,len(q))
        y=130.-112.*np.clip(field,0,1)
        color=[(115,87,65),(62,163,252),(233,149,92),(127,249,184)][i]
        cv2.polylines(graph,[np.column_stack([x,y]).round().astype('i')],False,color,2 if i==3 else 1,cv2.LINE_AA)
    rows.append(graph)
    cv2.imwrite(str(out),np.vstack(rows),[cv2.IMWRITE_JPEG_QUALITY,94])

def capture(home,base,key,role,name):
    root=base/'films'
    f=root/(name+'.mp4')
    meta=read(root/(name+'.json'))
    cue=read(base/'cues'/(name+'.json'))
    assert meta['role']==role==cue['role'] and meta['action']==name and meta['frames']==124
    assert meta['seed']==cue['seed'] and meta['prompt']==cue['prompt']
    wide=name=='watch'
    crop=read(home/('wide.json' if wide else 'crop.json'))
    source=base/'ref'/cue['ref']
    assert source.name==('portrait.png' if wide else 'eyes.png') and sha(source)==crop['ref']
    ref=cv2.imread(str(source))
    boxes=np.array(crop['regions'])
    curve,report,info=study(ref,boxes,stabilized(ref,f,boxes))
    if len(curve)!=124:raise ValueError('Missing close-up frames')
    chart(home/(name+'.jpg'),info,curve,report['events'])
    np.savez_compressed(home/(name+'.signals.npz'),left=info[3][0],right=info[3][1],
                        quality=info[2],measured=info[1],observed=curve)
    report.update(film=sha(f),reference=sha(source),seed=cue['seed'])
    return curve,report


def paired_holds(src,a,b,rate,high):
    """Find a measured partial reopening between two sustained closures.

    A half-open lid need not fall below the open-eye detection threshold.
    Never spend a timing cut on that second stroke. Ignore an isolated
    tracking dip or a small wobble near full closure.
    """
    if high<.70 or b-a>.88*rate:return None
    regions=ndi.find_objects(ndi.label(src[a:b+1]>=high)[0])
    holds=[(a+s.start,a+s.stop-1) for s, in regions if s.stop-s.start>=max(2,.05*rate)]
    if len(holds)!=2:return None
    (l,r),(p,q)=holds
    opening=src[r+1:p]
    if len(opening)<max(2,.05*rate) or opening.min()>high-.29:return None
    widths=ndi.find_objects(ndi.label(opening<high-.17)[0])
    if not any(s.stop-s.start>=max(2,.04*rate) for s, in widths):return None
    # Keep both photographed strokes and the entire interval between them
    # at the original rate. Trim only the interiors of the two plateaus,
    # splitting the removed time evenly across the outer quiet frames.
    max_step=np.max(np.abs(np.diff(src[a:b+1])))
    def plateau(left,right):
        # A high frame rate may still resolve a moving lid above the
        # detection threshold. Leave its approaches at their original pace.
        values=src[left:right+1]
        top=np.argmax(values)
        band=values>=values[top]-min(.048,max_step*.5)
        labels,_=ndi.label(band)
        quiet=np.flatnonzero(labels==labels[top])
        return left+quiet[0],left+quiet[-1]
    l,r=plateau(l,r)
    p,q=plateau(p,q)
    first=min(r-l,max(1,round(.062*rate)))
    second=min(q-p,max(1,round(.062*rate)))
    removed=(r-l-first)+(q-p-second)
    if removed<=0:return src[a:b+1].copy()
    lead=removed//2
    # Every retained value is a measured sample, including both ends
    # of each shortened interval. Avoid compressing either transition.
    def keep(start,end,frames):
        return src[np.rint(np.linspace(start,end,frames+1)).astype(int)]
    trimmed=np.concatenate([src[a:l],keep(l,r,first),src[r+1:p],keep(p,q,second),src[q+1:b+1]])
    return np.pad(trimmed,(lead,removed-lead),mode="edge")


def condense(values,rate,cyclic=False):
    """Tighten a sustained blink without changing the clock of the take.

    Keep the captured shape of the closing and opening strokes. Spend the
    cuts on the time the lids stay in contact. Preserve very short accents
    and never turn a partial squint into a full closure.
    """
    src=np.asarray(values,dtype=float)
    if not np.isfinite(src).all() or not 1.<rate<=1000:raise ValueError('Invalid lid clock')
    if len(src)<5 or src.max()<.60:return src.copy()
    if cyclic:
        # Cut in the longest quiet segment to keep a blink on a loop seam intact.
        quiet=src<.026
        if not np.any(quiet):return src.copy()
        q=np.flatnonzero(~quiet)
        gaps=np.diff(np.r_[q,q[0]+len(src)])
        start=(q[np.argmax(gaps)]+gaps.max()//2)%len(src)
        return np.roll(condense(np.roll(src,-start),rate),start)
    out=src.copy()
    labels,n=ndi.label(src>.046)
    for i in range(1,n+1):
        ids=np.flatnonzero(labels==i)
        if len(ids)<.313*rate or src[ids].max()<.66:continue
        a=max(0,ids[0]-1)
        b=min(len(src)-1,ids[-1]+1)
        if max(src[a],src[b])>.1:continue
        peak=ids[np.argmax(src[ids])]
        high=src[peak]*.86
        pair=paired_holds(src,a,b,rate,high)
        if pair is not None:
            out[a:b+1]=pair
            continue
        l=r=peak
        while l>a and src[l-1]>=high:l-=1
        while r<b and src[r+1]>=high:r+=1
        # Spend about three 60 Hz samples in a full closure. Keep the
        # measured asymmetry when the source has a long slow opening.
        hold=min(r-l,round(.062*rate))
        down=min(l-a,max(2,round(.109*rate)))
        up=min(b-r,max(2,round(.147*rate)))
        span=down+hold+up
        if span>=b-a:continue
        begin=int(np.clip(round((l+r-hold)/2)-down,a,b-span))
        keys=[(0,a),(down,l)]
        if hold:keys.append((down+hold,r))
        keys.append((span,b))
        t=np.interp(np.arange(span+1),*zip(*keys))
        out[a:begin]=src[a]
        out[begin:begin+span+1]=PchipInterpolator(np.arange(a,b+1),src[a:b+1])(t)
        out[begin+span+1:b+1]=src[b]
    return np.clip(out,0.,1.)

def sample_take(curve):
    points=np.arange(len(curve))*(60./24.)
    track=PchipInterpolator(points,curve,axis=0)(np.arange(round(points[-1])+1))
    track[:,0]=condense(np.clip(track[:,0],0.,1.),60.)
    track[:,1]=np.clip(track[:,1],-.137,.137)
    # Vertical estimates are most sensitive to the dark crease of a lid.
    # Only keep the slow part. Let the lateral glance lead.
    track[:,2]=np.clip(ndi.gaussian_filter1d(track[:,2],1.5)*.64,-.063,.063)
    return track

def solve_key(key,shared=False):
    role='eyes_'+key if shared else key
    home=Path('Expressions')/key
    base=(Path('.') if shared else Path('Expressions'))/'runs'/role
    if not (home/'sockets.npz').exists():return
    report={}
    parts=[]
    names=['blink','glance']
    if (base/'films/watch.json').exists() and (base/'films/watch.mp4').exists():
        names.append('watch')
    for name in names:
        curve,data=capture(home,base,key,role,name)
        report[name]=data
        use=data['consent']>=.66 and bool(data['events'] or np.max(abs(curve[:,1:]))>.027)
        data['use']=use
        if use:
            take=sample_take(curve)
            if name!='blink' and data['gaze'][0]>.042:parts.insert(0,(name,take))
            else:parts.append((name,take))
    if parts:
        track=np.vstack([x for _,x in parts])
        np.save(home/'performance.npy',track.astype('f'))
    else:
        (home/'performance.npy').unlink(missing_ok=True)
    stats=dict(key=key,cameras=report,rate=60,samples=len(track) if parts else 0,
               order=[name for name,_ in parts],events=sum(len(p['events']) for p in report.values() if p['use']))
    stats['needs_wide']=('watch' not in report and
            (stats['events']==0 or any(not c['use'] and c['consent']<.66 for c in report.values())))
    (home/'performance.json').write_text(json.dumps(stats,indent=2)+'\n')
    print(key,stats['events'],'blinks',stats['samples'],'frames',flush=True)
    return stats

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('keys',nargs='+')
    ap.add_argument('--shared',action='store_true')
    args=ap.parse_args()
    for key in args.keys:solve_key(key,args.shared)
