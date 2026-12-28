"""Run the local AnyMove heatmap network. Save both untouched detections and an audit overlay.
Uses the AnyMove interpreter on Sabin. Labels are ordered according to each rig's own camera file.
"""
import argparse,hashlib,json,os,sys
from pathlib import Path
import cv2
import numpy as np
import torch
cv2.setNumThreads(1)

import readers
def load_json(file):return json.loads(file.read_text())
def sha(file):return hashlib.file_digest(file.open('rb'),'sha256').hexdigest()
def skeleton(keys,rig,cfg):
    joints=rig['names']
    links=[]
    for n in keys:
        i=joints.index(n) if n in joints else -1
        if i<0:
            p=cfg['markers'][n][0]
        elif i>0:
            i=rig['parent'][i]
            while i>0 and joints[i] not in keys:i=rig['parent'][i]
            p=joints[i]
        else:continue
        links.append((keys.index(p),keys.index(n)))
    return links

def overlay(path,fps,frames,uv,conf,offsets,names,links):
    # Dark outlines let the labels read on both light and dark costumes.
    height,width=frames.shape[1:3]
    writer=cv2.VideoWriter(str(path),cv2.VideoWriter_fourcc(*'mp4v'),fps,(width,height))
    if not writer.isOpened():raise IOError(path)
    cols=[(19,226,253),(240,205,15),(236,95,241),(158,250,96),(255,171,35),
          (106,90,255),(191,244,236),(214,141,199)]
    def color(n):
        if n.endswith('L') or n.startswith('finL'):return cols[2]
        if n.endswith('R') or n.startswith('finR'):return cols[1]
        if n.startswith('t') and '_' in n:return cols[int(n[1:n.index('_')])%8]
        return cols[0]
    for t,frame in enumerate(frames):
        bgr=np.ascontiguousarray(frame[...,::-1])
        for u,s,offset in zip(uv,conf,offsets):
            pts=np.rint(u[t]+[offset,0]).astype('i4')
            for a,b in links:
                cv2.line(bgr,pts[a],pts[b],(12,12,12),4,cv2.LINE_AA)
                cv2.line(bgr,pts[a],pts[b],color(names[b]),2,cv2.LINE_AA)
            for i,p in enumerate(pts):
                c=(255,255,255) if s[t,i]>.26 else (20,65,250)
                cv2.circle(bgr,p,4,(12,12,12),-1,cv2.LINE_AA)
                cv2.circle(bgr,p,3,c,-1,cv2.LINE_AA)
        cv2.putText(bgr,'%03d'%t,(12,31),cv2.FONT_HERSHEY_SIMPLEX,.68,(255,255,255),2,cv2.LINE_AA)
        writer.write(bgr)
    writer.release()

def track(role,args):
    root=Path('runs')/role
    assets=Path('assets')/role
    cfg=load_json(assets/'creature.json')
    rig=load_json(Path(cfg['bind'])/'rig.json')
    folder='pilot' if args.pilot else 'clips'
    jobs=[]
    if getattr(args,'stream',False):
        import footage
        if not args.actions:raise ValueError('Streaming inference requires a finite shot list')
        cues=[root/'cues'/(name+'.json') for name in args.actions]
        jobs=((root/'films'/cue.with_suffix('.mp4').name,root/folder/cue.stem)
              for cue in footage.deliveries(cues,args.timeout))
    for movie in ([] if getattr(args,'stream',False) else sorted((root/'films').glob('*.mp4'))):
        if movie.stem.endswith('.partial') or movie.stat().st_size<8192:continue
        if args.actions and movie.stem not in args.actions:continue
        dest=root/folder/movie.stem
        if (dest/'det.npz').exists() and not args.force:continue
        jobs.append((movie,dest))
    if not jobs:return
    family=readers.family(rig['spec'])
    reader=Path(args.readers)/(family+('.partial' if args.pilot else '.pt'))
    if args.reader:reader=Path(args.reader)
    if not reader.is_file():raise FileNotFoundError(reader)
    # AnyMove's calibration works in a 1280 x 720 coordinate space common to
    # all our rigs. The divider, floor, scale and parentage vary by subject.
    os.environ['MOCAP_CREATURE']=str(assets)
    from mocap import detect
    if torch.cuda.mem_get_info()[0] < 6*1024**3:raise RuntimeError('Insufficient GPU headroom for joint inference')
    model,names=detect.load(reader)
    assert names==[v['name'] for v in cfg['keypoints']],(names,cfg['keypoints'])
    digest=sha(reader)
    links=skeleton(names,rig,cfg)
    wf=cfg['layout']['W_FRONT']
    ws=cfg['layout']['W_SIDE']
    print('Reading',role,len(args.actions) if getattr(args,'stream',False) else len(jobs),reader,digest[:12],flush=True)
    if getattr(args,'stream',False):
        import filmstream
        filmstream.stream(root,jobs,model,digest,names,links,wf,ws,rig,cfg,overlay if args.overlay else None,sha)
        return
    for movie,dest in jobs:
        cue=load_json(root/'cues'/(movie.stem+'.json'))
        ref=cv2.imread(str(root/'ref'/cue['ref']))[...,::-1]
        data,fps=detect.read_frames(str(movie))
        if len(data)!=cue['frames'] or abs(fps-24)>.01:
            raise RuntimeError(f'Invalid film {movie} length {len(data)}, {fps} fps')
        A=detect.calibrate(data[0],ref)
        if np.max(np.abs(A[:,:2]-np.eye(2)*1.25))>.125 or np.max(np.abs(A[:,2]))>30:
            raise RuntimeError(f'Invalid calibration for {movie}: {A}')
        frames=np.stack([cv2.warpAffine(f,A,(wf+ws,720),flags=cv2.INTER_AREA) for f in data])
        fuv,fc=detect.run(model,frames[:,:,:wf],bs=12)
        suv,sc=detect.run(model,frames[:,:,wf:],bs=12)
        dest.mkdir(exist_ok=True,parents=True)
        if args.overlay:
            overlay(dest/'overlay.mp4',fps,frames,[fuv,suv],[fc,sc],[0,wf],names,links)
        extra={}
        if rig['spec']['rig']=='serpent':
            import lenspair
            framing=lenspair.sample(frames,wf,cfg['layout']['GROUND_V'])
            if framing[:,0].max()>1.001:extra["framing"]=framing
        np.savez_compressed(dest/'det.tmp.npz',front_uv=fuv,front_conf=fc,side_uv=suv,side_conf=sc,
                            fps=fps,names=np.array(names),calib=A,reader=digest,film=sha(movie),**extra)
        (dest/'det.tmp.npz').replace(dest/'det.npz')
        print(f'{movie}  mean confidence {fc.mean():.3f} {sc.mean():.3f}  height difference {np.mean(abs(fuv[:,:,1]-suv[:,:,1])):.1f} px',flush=True)
        del frames,data
    del model
    torch.cuda.empty_cache()

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('roles',nargs='+')
    parser.add_argument('--actions',nargs='+')
    parser.add_argument('--readers',default='Readers')
    parser.add_argument('--reader')
    parser.add_argument('--overlay',action='store_true')
    parser.add_argument('--pilot',action='store_true')
    parser.add_argument('--stream',action='store_true')
    parser.add_argument('--timeout',type=float,default=3600.)
    parser.add_argument('--force',action='store_true')
    args=parser.parse_args()
    for role in args.roles:track(role,args)
