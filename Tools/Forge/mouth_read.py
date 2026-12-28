"""Read a visible mouth opening from the stabilized performance on Sabin."""
import cv2
import numpy as np
from scipy import ndimage as ndi
from muscles import smooth


def line(photo,box):
    # Follow the thin dark crease closest to the proposed mouth centre.
    # At a muzzle this is often a W. The philtrum runs across the crease.
    x0,y0,x1,y1=box
    w=x1-x0
    if w<34. or w>photo.shape[1]*.39:return
    x=np.arange(round(x0),round(x1)+1)
    y=np.arange(round(y0-.146*w),round(y1+.153*w))
    if x.min()<3 or y.min()<3 or x.max()>photo.shape[1]-4 or y.max()>photo.shape[0]-4:return
    image=cv2.cvtColor(photo,cv2.COLOR_BGR2GRAY).astype('f')
    fine=ndi.gaussian_filter(image,max(.68,w*.0117))[np.ix_(y,x)]
    wide=ndi.gaussian_filter(image,max(1.,w*.047))[np.ix_(y,x)]
    direction=(wide-fine)/np.maximum(52.,wide)
    center=.361*y0+.639*y1
    local=2.2*((y[:,None]-center)/w)**2-direction
    ystep=np.abs(y[:,None]-y)
    grad=.02*ystep+.088*np.maximum(0.,ystep-.944)**2
    picks=[]
    cost=local[:,0]
    for item in local.T[1:]:
        path=cost[None]+grad
        picks.append(path.argmin(1))
        cost=path.min(1)+item
    path=[np.argmin(cost)]
    for ids in picks[::-1]:path.append(ids[path[-1]])
    pin=np.array(path[::-1])
    score=direction[pin,np.arange(len(x))]
    if np.quantile(score,.765)<.071:return
    if np.mean(score[:len(x)//2]>.056)<.136 or np.mean(score[len(x)//2:]>.056)<.136:return
    points=ndi.gaussian_filter1d(y[pin].astype(float),.036*w)
    if np.ptp(points)>.325*w:return
    return np.stack([x,points],1)


class Reader:
    def __init__(self,data,f,crease):
        self.data=data
        self.mouth=f
        self.line=crease
        self.w=f['box'][2]-f['box'][0]
        self.x=float(crease[:,0].mean())
        self.y=float(np.median(crease[:,1]))
        self.dx=np.arange(-.69,.697,1./96.)
        self.dy=np.arange(-.56,.887,1./96.)
        x,y=np.meshgrid(self.dx,self.dy)
        self.grid=np.dstack([self.x+x*self.w,self.y+y*self.w]).astype('f')
        self.window=(np.abs(x)<.57)&(y>-.334)&(y<.768)
        self.ref=self.read(data.image,details=True)

    def read(self,frame,details=False):
        crop=cv2.remap(frame,self.grid,None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
        b,g,r=crop.astype('f').transpose(2,0,1)
        gray=.514*g+.264*r+.222*b
        red=((r-g)>23.)&((r-b)>19.)&(g<r*.815)&(r>50.)
        roof=np.median(gray[(np.abs(self.grid[:,:,0]-self.x)<.311*self.w)&(self.grid[:,:,1]<self.y-.218*self.w)])
        dark=gray<min(72.,roof*.42)
        core=((red|dark)&self.window).astype(np.uint8)
        blob=cv2.morphologyEx(core,cv2.MORPH_CLOSE,np.ones((5,5),np.uint8))
        count,ids,stats,centers=cv2.connectedComponentsWithStats(blob)
        record=np.zeros(7)
        best=.0
        mask=None
        for i in range(1,count):
            x,y,w,h,area=stats[i]
            if area<45:continue
            cx,cy=centers[i].round().astype(int)
            if abs(self.dx[cx])>.30 or abs(self.dy[cy]-.118)>.433:continue
            region=ids==i
            row,col=np.where(region)
            rcount=int(np.sum(region&red))
            strength=rcount+.17*area
            if strength<=best:continue
            best=strength
            lo,hi=np.quantile(self.dy[row],[.025,.98])
            start,end=np.quantile(self.dx[col],[.017,.983])
            tone=np.median((r-g)[region&red]) if rcount else 0.
            record=np.array([lo,hi,start,end,area/(96.**2),rcount/(96.**2),tone])
            mask=region
        if details:return record,crop,mask
        return record

    def observe(self,frames,confidence):
        rows=np.stack([self.read(frame) for frame in frames])
        lo,hi,start,end,area,red,tone=rows.T
        base=self.ref[0]
        height=hi-lo
        width=end-start
        center=(end+start)/2.
        # A change in the area of a dark moustache is not an opening.
        # Require a new warm-coloured tongue, a dark lining and ample
        # support in the measured area under the nose.
        good=(confidence>.25)&(red>.032+base[5])&(tone>34.)&(height>.165)&(height<.993)
        good&=(width>.22)&(width<1.14)&(abs(center)<.223)&(area-red>.016)
        return rows,good

def dentition(reader,images,strong):
    """Measure symmetric bright islands surrounded by the dark opening."""
    votes=[[],[]]
    for i in np.flatnonzero(strong):
        info,crop,mask=reader.read(images[i],True)
        if mask is None:continue
        window=cv2.morphologyEx(mask.astype('B'),cv2.MORPH_CLOSE,np.ones((19,19),np.uint8))
        bright=(cv2.cvtColor(crop,cv2.COLOR_BGR2GRAY)>140).astype('B')
        n,L,stats,centers=cv2.connectedComponentsWithStats(window&bright)
        lists=[[],[]]
        for (x,y,w,h,area),(u,v) in zip(stats[1:],centers[1:]):
            if not (14<=area<=134 and 2<=w<=15 and 4<=h<=18 and .24<w/h<1.35):continue
            X=reader.dx[round(u)]-np.mean(info[2:4])
            Y=(reader.dy[round(v)]-info[0])/max(.02,info[1]-info[0])
            if .075<abs(X)<.39 and (Y<.325 or Y>.66):lists[int(Y>.5)].append((X,Y,w/96.,h/96.))
        for k,region in enumerate(lists):
            for left in region:
                for right in region:
                    if not left[0]<0.<right[0] or abs(left[0]+right[0])>.09:continue
                    if abs(left[1]-right[1])>.117 or abs(left[3]-right[3])>.061:continue
                    votes[k].append([i,.5*(right[0]-left[0]),.5*(left[2]+right[2]),.5*(left[3]+right[3])])
    result={}
    for name,ids in zip(('upper','lower'),votes):
        if len(set(x[0] for x in ids))<max(7,strong.sum()*.31):continue
        arrivals=np.array(ids)[:,1:]
        if np.quantile(abs(arrivals[:,0]-np.median(arrivals[:,0])),.77)>.042:continue
        pos,width,height=np.median(arrivals,0)
        result[name]=dict(frames=len(set(x[0] for x in ids)),position=round(float(pos),4),
                          width=round(float(width),4),height=round(float(height),4))
    return result


def measure(data,frames,confidence):
    f=next((f for f in data.features if f['name']=='mandible'),None)
    if not f:return None,{}
    crease=line(data.image,f['box'])
    if crease is None:return None,{}
    reader=Reader(data,f,crease)
    rows,good=reader.observe(frames,confidence)
    lo,hi,start,end,area,red,tone=rows.T
    if good.sum()<9 or reader.ref[0][5]>.026:return None,{}
    near=ndi.distance_transform_edt(~good)
    height=hi-lo
    support=smooth((5.-near)/4.)*smooth(confidence/.46)*smooth((red-.008)/.066)
    strength=np.minimum(.705,.44*height+.56*area/.754)
    weight=ndi.gaussian_filter1d(support*strength,1.15,mode='nearest')
    if np.max(weight)<.144:return None,{}
    t=np.arange(len(frames))
    edges=smooth(np.minimum(t,t[::-1])/5.)
    opening=weight*edges
    strong=good&(area>.232)&(height>.39)
    teeth=dentition(reader,frames,strong) if data.dog else {}
    visible=red/np.maximum(.054,area)
    tongue=ndi.gaussian_filter1d(visible*support*height,1.32)
    signal=np.stack([opening,edges*np.clip(tongue,0.,.49)],axis=1)
    return signal,dict(frames=int(good.sum()),wide=int(strong.sum()),width_px=round(float(reader.w),3),
        peak_aperture=round(float(opening.max()),4),teeth=teeth)
