"""Compare the two Sabin surface extractions with seed, views and UV budget held fixed."""
import json,sys,hashlib,os,shutil,subprocess
from pathlib import Path
import numpy as np
from scipy.sparse import coo_matrix,csgraph
from scipy import ndimage as ndi
import cv2
import studio,anatomy
from provenance import read,digest

CODE=Path(__file__).resolve().parent
STAGE=CODE.parents[1]
def stats(mesh):
    v=mesh['v']
    f=mesh['f'].astype(int)
    p,index=np.unique(np.round(v,5),axis=0,return_inverse=True)
    n=len(p)
    f=index.reshape(-1)[f]
    edges=np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]])
    pairs,count=np.unique(np.sort(edges,1),axis=0,return_counts=True)
    span=np.linalg.norm(p[pairs[:,0]]-p[pairs[:,1]],axis=1)
    graph=coo_matrix((np.ones(len(pairs)),pairs.T),shape=(n,n))
    islands,labels=csgraph.connected_components(graph,directed=False)
    tri=p[f]
    surface=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)*.5
    area=np.bincount(labels[f[:,0]],weights=surface,minlength=islands)
    return dict(points=n,vertices=len(v),faces=len(f),components=islands,edges=len(pairs),
                boundary_edges=int(np.sum(count==1)),nonmanifold=int(np.sum(count>2)),
                outside_main_percent=round(100.-100.*float(area.max()/area.sum()),4),
                open_cm=round(float(span[count==1].sum()),2),surface_cm2=round(float(area.sum()),1))
def panel(m,size,angle,elev,center,scale):
    img,z=studio.project(m,size,size,studio.camera(angle,elev),scale/size,size/2,center)
    keep=img[:,:,3]>0
    img[~keep,:3]=[42,49,69]
    return img[:,:,0:3].copy(),keep,z
def compare(tag,name):
    home=STAGE.parent/'topology'/tag/name
    rec=read(home/'receipt.json')
    source=Path.home()/'demoBuild/sabin-assets'/rec['input']
    key=read(source/'job.json')['name']
    files=[source/'result/Bake'/(key+'.glb'),home/'Bake'/(name+'.glb')]
    assert [digest(f) for f in files]==[rec['baseline'],rec['model']]
    spec=(read(STAGE.parent/'jobs'/key/'spec.json') if key.startswith('p') and len(key)==33 else
          next(x for x in read(STAGE/'Art/Briefs/cast.json') if x['id']==key))
    meshes=[studio.load(str(f)) for f in files]
    for m in meshes:anatomy.orient(m,spec)
    data=[stats(m) for m in meshes]
    xyz=np.vstack([m['v'] for m in meshes])
    mid=.5*(np.max(xyz,axis=0)+np.min(xyz,axis=0))
    scale=float(np.ptp(xyz,axis=0).max()*1.065)
    metrics=[]
    rows=[[],[]]
    for angle,elev in ((0,0),(41,7),(90,0),(150,13),(180,0),(-59,19),(-100,-17),(25,50)):
        shots=[panel(m,936,angle,elev,mid,scale) for m in meshes]
        (_,a,x),(_,b,y)=shots
        common=a&b
        bits=dict(view=[angle,elev],iou=round(float(common.sum()/(a|b).sum()),5),
             depth_error_cm=np.percentile(np.abs(x[common]-y[common]),[50,95,99]).round(3).tolist())
        light=[]
        for j,(im,mask,z) in enumerate(shots):
            if len(rows[j])<4:rows[j].append(im)
            gray=cv2.cvtColor(im,cv2.COLOR_RGB2GRAY).astype('f')
            core=ndi.binary_erosion(mask,iterations=3)
            grad=np.abs(cv2.Laplacian(gray,cv2.CV_32F))[core]
            light.append(round(float(np.percentile(grad,80)),2))
        bits['top_detail']=light
        metrics.append(bits)
    rec=dict(name=name,input=rec['input'],seed=rec['seed'],same_concept=rec['source'],
             native=data[0],rebuild=data[1],views=metrics)
    (home/'comparison.json').write_text(json.dumps(rec,indent=2)+'\n')
    cv2.imwrite(str(home/'grid.jpg'),np.vstack([np.hstack(x) for x in rows])[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,96])
    print(name,[(d['faces'],d['components'],d['boundary_edges'],d['open_cm']) for d in data],
          'overlap',round(float(np.mean([s['iou'] for s in metrics])),4),
          'detail',np.mean([s['top_detail'] for s in metrics],0).round(2),flush=True)
    test=home/'test'
    test.mkdir(exist_ok=True)
    os.chdir(test)
    for folder in ['Art/Local','Art/Briefs']:Path(folder).mkdir(parents=True,exist_ok=True)
    Path('Art/Briefs/cast.json').write_text(json.dumps([spec]))
    dest=Path('Art/Local')/(key+'.glb')
    if not dest.exists():dest.symlink_to(files[1])
    anatomy.prepare(spec,dest,Path('Binds/Local')/key)
    subprocess.run([sys.executable,CODE/'fitcheck.py',key],check=True)
if __name__=='__main__':
    for name in sys.argv[2:]:compare(sys.argv[1],name)
