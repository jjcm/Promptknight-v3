"""Repeat the paired-view training schedule with seedable AnyMove augmentation.

The order is chosen by the training sampler. A pass and view number determine
the image random stream independently of the number and speed of workers.
"""
import json
import numpy as np
import cv2
import torch
from mocap import layout
from mocap.train import Views,backdrop,photometric
from mocap.model import SIZE


class TrainingViews(Views):
    def __init__(self,paths,seed):
        super().__init__(paths,True)
        self.seed=seed
        # Persistent loader workers see updates between complete passes.
        self.epoch=torch.zeros((),dtype=torch.int64).share_memory_()

    def __getitem__(self,index):
        rng=np.random.default_rng([self.seed,int(self.epoch),int(index)])
        meta=self.metas[index//2]
        view=('front','side')[index%2]
        record=json.loads(meta.read_bytes())
        scale=record['scale']
        frame=meta.with_name(meta.name.replace('_meta.json','_'+view+'.png'))
        rgba=cv2.imread(str(frame),cv2.IMREAD_UNCHANGED)
        if rgba is None or rgba.ndim!=3 or rgba.shape[2]!=4:raise ValueError('Invalid training view '+str(frame))
        h,w=rgba.shape[:2]
        foreground=cv2.cvtColor(rgba,cv2.COLOR_BGRA2RGBA).astype('f')
        bg=backdrop(h,w,round(layout.GROUND_V*scale),rng)
        alpha=foreground[:,:,3:]/255.
        image=foreground[:,:,:3]*alpha+bg*(1.-alpha)
        if rng.random()<.7:
            if view=='front':image[:,-2:]=34.
            else:image[:,:2]=34.
        side=max(h,w)
        x,y=(side-w)//2,(side-h)//2
        factor=SIZE/side
        pad=np.array([[factor,0.,x*factor],[0.,factor,y*factor]],'f')
        zoom=rng.uniform(.85,1.15)
        rotation=cv2.getRotationMatrix2D((SIZE/2,SIZE/2),rng.uniform(-4.,4.),zoom)
        rotation[:,2]+=SIZE*rng.uniform(-.05,.05,2)
        transform=rotation@np.vstack((pad,[0.,0.,1.]))
        crop=cv2.warpAffine(image,transform.astype('f'),(SIZE,SIZE),
                            flags=cv2.INTER_AREA if factor<1 else cv2.INTER_LINEAR,
                            borderMode=cv2.BORDER_CONSTANT,borderValue=tuple(map(float,bg[0,0])))
        points=(np.array(record[view+'_uv'],'f')*scale)@transform[:,:2].T+transform[:,2]
        data=torch.from_numpy(np.ascontiguousarray(photometric(crop,rng))).permute(2,0,1).float()/255.
        return data,torch.from_numpy(points.astype('f')),torch.tensor([x,y,side,scale],dtype=torch.float32)
