"""Examine material changes at fitted seams using the source bones on Sabin."""
from pathlib import Path
import json,cv2,sys
import numpy as np
import review,studio,pose,pack,finish

def plate(key,clip,frame,x,y,scale=78.,angle=5.,pitch=4.,pixels=612):
    a=pose.Actor(Path('Binds/Local')/key)
    finish.prepare(a)
    p=review.get(a,dict(np.load(Path('runs')/key/'cut'/(clip+'.npz'))),frame)
    m=a.deform(p)
    center=p.at('neck')+np.array([.0,x,y])
    data=json.loads((a.folder/'undercoat.json').read_text())
    tex,sur=pack.textures(a,Path('Art/Local')/(key+'.glb'))
    def project(t,mark=None):
        rgba,_=studio.project(dict(m,tex=t),pixels,pixels,studio.camera(angle,pitch),scale/pixels,pixels*.5,center,mark,flat=True)
        return (np.where(rgba[:,:,3:]!=0,rgba[:,:,:3],np.array([39,49,84],np.uint8)))
    n=data.get('stitch',{}).get('triangles',0)
    patch=np.zeros((len(m['v']),4))
    if n:patch[-3*n:]=[255,65,39,.9]
    sides=np.einsum('vij,vi->vj',p.r[m['joints'][:,0]],m['n'])
    encoded=np.array([97,129,186])+np.clip(sides,-1,1)*78
    colors=np.array([[159,156,232],[86,105,136],[219,221,255],[177,164,123],[255,213,19],[63,227,178],[56,143,255],[73,57,198]])
    fields=np.column_stack([colors[m['joints'][:,0]%len(colors)],np.ones(len(m['v']))*.83])
    return np.hstack([project(tex),project(tex,patch),project(np.stack([sur[:,:,2],sur[:,:,3],sur[:,:,0]],2)),project(tex,fields)])

if __name__=='__main__':
    role=sys.argv[1]
    images=np.vstack([plate(role,c,0,-17,-6,61,7,5,446) for c in ('idle','fire_rifle','aim_rifle')])
    cv2.imwrite(sys.argv[2],images[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,97])
