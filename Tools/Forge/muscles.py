"""Build compact facial controls on a measured head. Run on Sabin.

All boxes are proposals on an orthographic photo of this *rigged* skin.
Lift a proposed opening back to the visible skull. A missing opening,
uncertain projection or implausible size skips the individual control.
"""
from pathlib import Path
import json
import numpy as np
from scipy.spatial.transform import Rotation
import cv2
import acting,faceview,studio

def smooth(x):
    k=np.clip(x,0.,1.)
    return k*k*(3.-2.*k)

def boxes(key,number,data,dim):
    try:
        value=np.asarray(data.get(key,[]),dtype='d').reshape(number,4)
    except (ValueError,TypeError,OverflowError):return []
    if (not np.isfinite(value).all() or value.min()<1. or value.max()>999.
        or (value[:,2:]-value[:,:2]).min()<7):return []
    return value[np.argsort(value[:,0])]*np.tile(dim,2)/1000.

class Portrait:
    def __init__(self,actor,home):
        self.actor=actor
        self.home=home
        self.m=actor.surface()
        self.head=actor.index['head']
        spec=acting.read(home/'acting.json')
        self.tag=spec['style']
        self.dog=self.tag=='animal'
        self.axes=np.array(spec['axes'])
        self.step=spec['step']
        self.mid=np.array(spec['center'])
        self.dim=np.array([spec['width'],spec['height']])
        self.image=cv2.imread(str(home/'acting.png'))
        self.input=acting.read(home/'marks.json')
        if spec['ref']!=self.input['photo'] or spec['ref']!=acting.digest(home/'acting.png'):raise ValueError('Expression photo changed')
        self.eyes=np.array(spec['regions'])
        self.features=[]
        self.anchors=(self.eyes[:,2:]+self.eyes[:,:2])*.5
        self.gap=np.linalg.norm(self.anchors[1]-self.anchors[0])
        self.pivot=self.anchors.mean(0)
        self.xyz=self.project(self.m['v'])
        self.x,self.y,self.z=self.xyz.T
        # Existing head influence is the source for all new weights.
        self.skull=((self.m['joints']==self.head)*self.m['weights']).sum(1)
        if not 36.<self.gap<410.:return
        self.jaw()
        if self.dog:self.pinnae()
        else:self.brows()

    def project(self,v):
        return (v-self.mid)@self.axes/self.step+np.r_[self.dim*.5,0.]

    def unproject(self,p):
        return self.mid+self.step*(np.asarray(p)-np.r_[self.dim*.5,0.])@self.axes.T

    def jaw(self):
        choice=boxes('mouth',1,self.input,self.dim)
        if not len(choice):return
        left,upper,right,lower=choice[0]
        w,h=right-left,lower-upper
        point=(left+right)*.5
        offset=(point-self.pivot[0])/self.gap
        separation=(upper-self.pivot[1])/self.gap
        if not (.44<w/self.gap<1.84 and .116<h/w<.78 and abs(offset)<.28 and .25<separation<1.47):return
        if upper<self.eyes[:,3].max()+.061*self.gap:return
        # Lift the center of the lower lip to the most forward sheet. Find
        # the hinge behind it, aligned with the observed snout or chin.
        x=(self.x-point)/w
        y=(self.y-upper)/h
        support=(abs(x)<.43)&(y>.54)&(y<1.24)&(self.skull>.81)
        if support.sum()<12:return
        depth=np.quantile(self.z[support],.81)
        if np.ptp(self.z[support])<.002*w:return
        dz=(self.z-depth)/w
        corners=smooth((.718-abs(x))/.42)
        low=smooth((lower+.78*w-self.y)/(.46*w))
        front=smooth((dz+.69)/.53)
        cut=(.125 if self.dog else .217)+.45*x*x
        opening=smooth((y-cut)/(.85-cut*.48))
        field=opening*corners*low*front
        extent=.83 if self.dog else .77
        center=self.unproject([point,upper+.422*h,depth-w*extent])
        # Rotation about -image-right moves a forward point down.
        amplitude=.086 if self.dog else .069
        self.add('mandible',choice[0],center,-self.axes[:,0],field,amplitude,
                 pivot_px=[point,upper+.422*h],lever=extent*w)
    
    def add(self,name,box,center,axis,field,angle,**metadata):
        if field is not None:
            field=field*smooth((self.skull-.61)/.358)
            if (field>.46).sum()<7:return
            # Ensure both the frozen iris and all points around the canthi
            # remain attached only to their original joints.
            for left,top,right,bottom in self.eyes:
                half=np.array([right-left,bottom-top])*.5
                dist=np.maximum(abs(self.x-.5*(right+left))-half[0],abs(self.y-.5*(top+bottom))-half[1])
                field*=smooth((dist-self.gap*.016)/(.104*self.gap))
            if (field>.34).sum()<6:return
        self.features.append(dict(name=name,box=np.array(box),center=center,
            axis=axis,field=field,limit=angle,**metadata))

    def brows(self):
        found=boxes('brows',2,self.input,self.dim)
        if not len(found):return
        if np.any(found[:,3]>=self.eyes[:,1]):return
        pair=[]
        for k,(left,top,right,bottom) in enumerate(found):
            cx,cy=(right+left)*.5,(top+bottom)*.5
            w,h=right-left,bottom-top
            if not (.16<w/self.gap<.865 and .066<h/w<.62 and abs(cx-self.anchors[k,0])<.24*self.gap and
                    .169<(self.anchors[k,1]-cy)/self.gap<.82):return
            x=(self.x-cx)/w
            y=(self.y-cy)/w
            inside=(abs(x)<.62)&(abs(y)<.2)&(self.skull>.85)
            if inside.sum()<9:return
            z=np.quantile(self.z[inside],.81)
            depth=(self.z-z)/w
            weight=smooth((.93-abs(x))/.56)*smooth((.476-abs(y))/.39)*smooth((depth+.38)/.306)
            center=self.unproject([cx,cy,z-.97*w])
            pair.append((center,weight,w))
        for k,(p,f,w) in enumerate(pair):
            self.add('brow'+str(k),found[k],p,-self.axes[:,0],f,.085,pivot_px=self.project(p)[:2].tolist(),lever=w*.97)

    def pinnae(self):
        # Use the actual ear bones and their skin weights. A hat, tuft or
        # horn in the image must not create an extra joint.
        found=boxes('tips',2,self.input,self.dim)
        if not len(found):return
        if not {'earR','earL'}.issubset(self.actor.index):
            import long_ears
            long_ears.attach(self,found)
            return
        ears=sorted(('earR','earL'),key=lambda k:self.project(self.actor.at(k))[0])
        for k,name in enumerate(ears):
            joint=self.actor.index[name]
            base=self.actor.at(name)
            uv=self.project(base)
            left,top,right,bottom=found[k]
            width,height=right-left,bottom-top
            if top>self.anchors[k,1]-.422*self.gap or height<.286*self.gap:continue
            influence=((self.m['joints']==joint)*self.m['weights']).sum(1)
            ids=(influence>.68)&(self.x>left)&(self.x<right)&(self.y>top)&(self.y<bottom)
            if ids.sum()<17 or ids.sum()<.3*(influence>.68).sum():continue
            side=1 if k else -1
            if (uv[0]-self.pivot[0])*side<.37*self.gap:continue
            extent=uv[1]-np.quantile(self.y[ids],.027)
            if not .14<extent/self.gap<2.05:continue
            self.add(name,found[k],base,self.axes[:,2],None,.183,pivot_px=uv[:2].tolist(),lever=extent)

    def describe(self,f):
        return {k:np.asarray(v).tolist() for k,v in f.items() if k!='field'}

    def draw(self):
        m=dict(self.m)
        image=self.image.copy()
        layer=np.zeros_like(image)
        for f in self.features:
            p1,p2=f['box'].reshape(2,2).round().astype('i')
            cv2.rectangle(image,p1,p2,(174,255,75),1,cv2.LINE_AA)
            w=f['field']
            if w is None:
                w=((m['joints']==self.actor.index[f['name']])*m['weights']).sum(1)
            id=np.flatnonzero(w>.08)
            if not len(id):continue
            visible_cam=self.xyz[id]
            for j,(px,py,pz) in enumerate(visible_cam):
                x,y=round(px),round(py)
                if 1<=x<self.dim[0]-1 and 1<=y<self.dim[1]-1:
                    layer[y,x]=(21,round(223*w[id[j]]),251)
        layer=cv2.dilate(layer,np.ones((4,4),'u1'))
        alpha=.61*(layer[:,:,2:]>0)
        return np.clip(image*(1.-alpha)+layer*alpha,0,255).astype('u1')

if __name__=='__main__':
    import argparse
    cli=argparse.ArgumentParser()
    cli.add_argument('keys',nargs='+')
    for key in cli.parse_args().keys:
        a=faceview.actor(key)
        home=Path('Expressions')/key
        data=Portrait(a,home)
        faceview.write(home/'controls.json',dict(features=[data.describe(f) for f in data.features],photo=data.input['photo']))
        cv2.imwrite(str(home/'placement.jpg'),data.draw())
        print(key,[(f['name'],round(f['lever'],1)) for f in data.features],flush=True)
