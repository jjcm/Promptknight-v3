"""Package Sabin's source films with observations and both projections of a 3D fit.

The originals stay byte-identical. Store optional overlays in source-image
coordinates with 1/16 pixel resolution. No network or Python in the viewer.
"""
from pathlib import Path
import argparse,json,hashlib,base64,subprocess
import numpy as np
import cv2

def digest(file):
    with file.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()

def read(path):return json.loads(path.read_text())
def encode(a,dtype):return base64.b64encode(np.asarray(a,dtype=dtype).tobytes()).decode('ascii')

def edges(rig,cfg,keys):
    names=rig['names']
    links=[]
    for i,name in enumerate(keys):
        if name not in names:
            target=cfg['markers'][name][0]
        else:
            j=names.index(name)
            if j==0:continue
            j=rig['parent'][j]
            while j>0 and names[j] not in keys:j=rig['parent'][j]
            target=names[j]
        links.append([keys.index(target),i])
    return links

def overlay(cfg,rig,folder,proof):
    with np.load(folder/'det.npz') as det,np.load(folder/'fit.npz') as fit:
        assert str(det['film'])==proof['film'] and str(det['reader'])==proof['reader']
        names=fit['keys'].tolist()
        assert det['names'].tolist()==names==[p['name'] for p in cfg['keypoints']]
        L=cfg['layout']
        n=int(proof['frames'])
        zoom=fit['zoom'] if 'zoom' in fit else np.ones(n)
        side,front=L['W_SIDE'],L['W_FRONT']
        assert side+front==1280 and n==124
        # The profile is the master clock. Re-sample the 3D fit onto the
        # front camera's clock before drawing it on the unmodified footage.
        grid=np.arange(n,dtype=float)
        t=fit['timeline']
        assert np.all(np.diff(t)>=-1e-4)
        inverse=np.interp(grid,t,grid)
        pos=fit['points']/(L['M_PER_PX']*100)*[1,-1,-1]
        pos=pos*zoom[:,None,None]+[side*.5,front*.5,L['GROUND_V']]
        a=cv2.invertAffineTransform(det['calib'].astype('d'))
        data=[];weights=[];drift=[]
        for j,eye in enumerate(('front','side')):
            predict=pos[:,:,[1-j,2]]
            if j==0:
                if 'framing' in fit:
                    framing=fit['framing']
                    pivot=np.array([front*.5,L['GROUND_V']])
                    predict=(predict-pivot)*framing[:,None,:1]+pivot
                    predict[:,:,1]+=framing[:,None,1]
                i=np.minimum(n-2,inverse.astype(int))
                predict=predict[i]+(predict[i+1]-predict[i])*(inverse-i)[:,None,None]
            offset=np.array([front*j,0])
            def project(v):return (v+offset)@a[:,:2].T+a[:,2]
            raw=project(det[eye+'_uv'])
            fit_uv=project(predict)
            error=np.linalg.norm(raw-fit_uv,axis=2)
            drift.append(float(np.median(error)))
            data.append(np.concatenate((raw,fit_uv),axis=-1))
            weights.append(det[eye+'_conf'])
        points=np.stack(data,axis=1)
        assert np.isfinite(points).all() and abs(points).max()<2047, (folder,drift)
        conf=np.rint(255*np.clip(np.stack(weights,axis=1),0.,1.))
        return dict(keys=names,edges=edges(rig,cfg,names),
            uv=encode(np.rint(points*16),'<i2'),confidence=encode(conf,'u1'),
            median_residual=np.round(drift,3).tolist(),max_retime=round(float(np.max(abs(t-grid))),2))

def pack(movie):
    # Use the byte ranges in the original AVC stream for frame-exact
    # scrubbing on file://. No re-encode or separate web server.
    data=movie.read_bytes()
    index=data.index(b'avcC')
    size=int.from_bytes(data[index-4:index],'big')
    assert 15<size<4096 and data[index+4]==1
    report=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v',
        '-show_entries','packet=pts,pos,size,flags','-of','json',movie]))
    packets=report['packets']
    order=sorted(int(p['pts']) for p in packets)
    assert len(packets)==124 and len(set(np.diff(order)))==1 and order[0]==0
    pieces=[[order.index(int(p['pts'])),int(p['pos']),int(p['size']),int('K' in p['flags'])] for p in packets]
    assert all(offset>=0 and offset+length<=len(data) for i,offset,length,k in pieces)
    return dict(movie=base64.b64encode(data).decode('ascii'),packet=pieces,config=[index+4,size-8])

def publish(actor,diagnose=False,alias=None,out=Path('Dailies')):
    src=Path('runs')/actor
    target=out/(alias or actor)
    target.mkdir(exist_ok=True,parents=True)
    receipt=read(Path('Export')/(actor+'.sources.json'))
    cfg=read(Path('assets')/actor/'creature.json')
    rig=read(Path(cfg['bind'])/'rig.json')
    assert receipt['key']==actor and receipt['takes']==36 and receipt['tracks']==51
    index={};record={}
    for key,c in receipt['library'].items():
        meta=read(src/'cut'/(key+'.json'))
        take=meta['source']
        assert len(meta['clock']['frames'])==c['frames'] and take==c['source']
        assert meta['film']==receipt['films'][take]['film']
        index[key]=dict(source=take,seconds=meta['length'],loop=meta['loop'],**meta['clock'])
    diagnostics=[]
    for key,info in receipt['films'].items():
        movie=src/'films'/(key+'.mp4')
        assert digest(movie)==info['film']
        decoder=cv2.VideoCapture(str(movie),cv2.CAP_FFMPEG)
        assert [int(decoder.get(i)) for i in (3,4,5,7)]==[1024,576,24,124]
        decoder.release()
        clip=overlay(cfg,rig,src/'clips'/key,info)
        diagnostics.append(dict(skin=actor,source=key,front=clip['median_residual'][0],side=clip['median_residual'][1],weighted=info['weighted_projection_error_px']))
        if diagnose:continue
        if max(clip['median_residual'])>=55:raise ValueError((actor,key,clip['median_residual']))
        data=dict(skin=alias or actor,source=key,**clip,**pack(movie))
        body='window.NightCapture('+json.dumps(data,separators=(',',':'))+')\n'
        (target/(key+'.js')).write_text(body)
        record[key]=dict(data=digest(target/(key+'.js')),video=info['film'],seed=info['seed'],
                         error=clip['median_residual'],retime=clip['max_retime'])
    if diagnose:
        (target/'diagnostics.json').write_text(json.dumps(diagnostics,indent=2))
        print(actor,len(diagnostics),'readings',flush=True)
        return
    info=dict(actor=alias or actor,bundle=receipt['bundle_sha256'],cuts=index,takes=record)
    (target/'index.json').write_text(json.dumps(info,separators=(',',':'))+'\n')
    print(actor,len(record),'sources',len(index),'edits, max median offsets',
          np.max([q['error'] for q in record.values()],axis=0),flush=True)
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('actors',nargs='+')
    p.add_argument('--diagnose',action='store_true')
    settings=p.parse_args()
    for actor in settings.actors:publish(actor,settings.diagnose)
