"""Frame two H3 views in the existing 5-second preview atlas, entirely on CPU.

Find one rectangle per view over the *whole* take. The camera must not pump,
follow an arm or make a jump read as in-place motion. Never change the source
footage or the images consumed by the joint tracker.
"""
import sys
import cv2
import numpy as np

cv2.setNumThreads(1)


def foreground(pic):
    # The trained stage is neutral gray over a lighter gray floor, occasionally
    # tinted by the video model. Estimate the two tones from the frame's edges.
    view=cv2.resize(pic,(pic.shape[1]//3,pic.shape[0]//3),interpolation=cv2.INTER_AREA)
    values=view.astype('int16')
    sides=np.concatenate((values[:,1:5],values[:,-5:-1]),axis=1)
    neutral=np.median(sides,axis=1,keepdims=True).astype('int16')
    gap=np.abs(values-neutral).max(axis=2)
    color=values.max(axis=2)-values.min(axis=2)
    mask=((gap>27)|(color>28)).astype('uint8')
    # Imperfect gray floor edges should not force both cameras to pull back.
    # Restore the border when there is a real colored wingtip on it.
    mask[(mask.mean(axis=1)>.945)&(color.mean(axis=1)<13)]=0
    count,_,stats,_=cv2.connectedComponentsWithStats(mask)
    largest=stats[1:,4].max(initial=0)
    pieces=stats[1:][stats[1:,4]>=max(8,largest*.002)]
    if not len(pieces) or largest<28:return None
    lo=pieces[:,:2].min(axis=0)
    hi=(pieces[:,:2]+pieces[:,2:4]).max(axis=0)
    return np.array([*lo,*hi])*np.tile(np.array(pic.shape[1::-1])/view.shape[1::-1],2)


def window(frames):
    h,w=frames[0].shape[:2]
    fits=[b for p in frames if (b:=foreground(p)) is not None]
    if len(fits)<len(frames)*.8:return (0,0,w,h)
    boxes=np.array(fits)
    lo=boxes[:,:2].min(axis=0)
    hi=boxes[:,2:4].max(axis=0)
    if min(hi-lo)<12:return (0,0,w,h)
    pad=np.maximum(14,.075*(hi-lo))
    limits=np.array([w,h])
    lo=np.maximum(0,lo-pad)
    hi=np.minimum(limits,hi+pad)
    size=hi-lo
    # Keep the original aspect ratio of the viewport where it can be
    # filled, otherwise retain every pixel of the subject and letterbox.
    scale=max(size/limits)
    extent=np.minimum(limits,np.ceil(scale*limits))
    origin=np.minimum(limits-extent,np.maximum(0,(lo+hi-extent)*.5)).astype('int32')
    return tuple(int(x) for x in [*origin,*(origin+extent)])


def frames(path,high):
    movie=cv2.VideoCapture(str(path),cv2.CAP_FFMPEG,[cv2.CAP_PROP_N_THREADS,2])
    try:
        if not movie.isOpened() or abs(movie.get(cv2.CAP_PROP_FPS)-24.)>.01:raise ValueError("Invalid film")
        for i in range(120):
            if not movie.grab():raise ValueError("Short H3 take")
            if not high and i%2:continue
            ok,picture=movie.retrieve()
            if not ok or picture.shape!=(576,1024,3):raise ValueError("Unexpected stage dimensions")
            yield picture
    finally:movie.release()


def compose(path,split,high=True):
    if not .27<=split<=.69:raise ValueError("Invalid divider")
    # Both editions use the same 5 seconds. Older clients sample at 12 Hz.
    # The new one keeps *every* H3 frame, using a power-of-two-friendly
    # tile size with 16px macroblock boundaries and a <8192px footprint.
    width,height,cols,rows=(768,432,10,12) if high else (512,288,6,10)
    src=list(frames(path,high))
    atlas=np.empty((rows*height,cols*width,3),dtype=np.uint8)
    left=round(width*split)
    cut=round(1024*split)
    stats=[]
    for a,b,c,d in ((0,cut,0,left),(cut,1024,left,width)):
        strip=[im[:,a+5:b-5] for im in src]
        x,y,u,v=window(strip)
        stats.append(dict(rect=[x+a+5,y,u+a+5,v],scale=round(576/(v-y),3)))
        for j,im in enumerate(strip):
            r,s=divmod(j,cols)
            w=d-c
            # Original framing has up to a few columns occupied by the
            # divider. Scale isotropically and replicate any outer margin.
            picture=im[y:v,x:u]
            thumb=cv2.resize(picture,(round((u-x)*height/(v-y)),height),interpolation=cv2.INTER_LANCZOS4)
            gap=w-thumb.shape[1]
            if gap<0:thumb=thumb[:,(-gap)//2:(-gap)//2+w]
            elif gap:thumb=cv2.copyMakeBorder(thumb,0,0,gap//2,gap-gap//2,cv2.BORDER_REPLICATE)
            atlas[r*height:(r+1)*height,s*width+c:s*width+d]=thumb
    for quality in ((93,88,83,77) if high else (94,)):
        ok,data=cv2.imencode(".jpg",atlas,[cv2.IMWRITE_JPEG_QUALITY,quality])
        if ok and 1000<len(data)<(5<<20):return data.tobytes(),stats
    raise ValueError("No monitor picture")


if __name__=="__main__":
    import json
    data,stats=compose(sys.argv[1],float(sys.argv[2]),sys.argv[3:]!=['legacy'])
    print(json.dumps(stats),file=sys.stderr)
    sys.stdout.buffer.write(data)
