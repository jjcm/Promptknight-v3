"""Check horizontal framing and foot confidence for paired orthographic films.

Measure the original pixels, separately from the keypoint network. The
black divider, compression ringing and grey stage do not count as a limb.
All distances use the 1280 by 720 calibrated camera grid.
"""
import json
from pathlib import Path
import numpy as np

TRAVEL=('walk','run','sprint','left','right','reverse','start','stop')
def count_edge(rgb,width):
    # The foot and joint marks have strong chroma against a neutral stage.
    # Require at least four adjacent rows before declaring an edge occupied.
    x=round(rgb.shape[1]*width/1280)
    band=round(rgb.shape[1]*12/1280)
    clip=np.stack((rgb[:,2:band],rgb[:,x-band:x-2],rgb[:,x+2:x+band],rgb[:,-band:-2]),axis=0)
    rows=(np.ptp(clip,axis=3)>39).sum(axis=2)>=2
    active=(rows[:,3:]&rows[:,2:-1]&rows[:,1:-2]&rows[:,:-3]).any(axis=1)
    return active.reshape(2,2).any(axis=1)


def boundary(movie,width):
    import cv2
    cap=cv2.VideoCapture(str(movie))
    events=[]
    try:
        while cap.isOpened():
            ok,rgb=cap.read()
            if not ok:break
            events.append(count_edge(rgb,width))
    finally:cap.release()
    return np.asarray(events)


def observe(d,width,frames=None):
    keys=[i for i,k in enumerate(d['names']) if k.startswith('pad')]
    arms=len(keys)==4 and all('claw'+s in d['names'] for s in ('R','L'))
    if len(keys) not in (6,8,10) and not arms:
        raise ValueError('A walking pad for each foot is required')
    prob=np.stack([d[v+'_conf'][:,keys] for v in ('front','side')])
    uv=np.stack([d[v+'_uv'][:,keys] for v in ('front','side')])
    if not (np.isfinite(uv).all() and np.isfinite(prob).all()):raise ValueError('Nonfinite point')
    n=uv.shape[1]
    side=np.array([width,1280-width])[:,None,None]
    rim=np.minimum(uv[:,:,:,0],side-uv[:,:,:,0])
    near=(rim<12).any(axis=2)
    lost=(prob.max(axis=0)<.32)
    events=dict(frames=n,feet=len(keys),near=near.sum(axis=1).tolist(),
                quiet=(prob<.32).sum(axis=(1,2)).tolist(),both=int(lost.sum()),
                weak_frames=int(lost.any(axis=1).sum()),
                median=np.round(np.median(prob,axis=(1,2)),4).tolist(),
                weakest=np.round(np.median(prob,axis=1).min(axis=1),4).tolist())
    if frames is not None:
        if frames.shape!=(n,2):raise ValueError((frames.shape,n))
        events.update(clipped=frames.sum(axis=0).tolist(),edge_frames=int(frames.any(axis=1).sum()))
    return events


def read(p):return json.loads(p.read_text())


def check(root,key,take,pixels=True):
    target=root/'runs'/key
    width=read(root/'assets'/key/'creature.json')['layout']['W_FRONT']
    folder=target/'clips'/take
    events=boundary(target/'films'/(take+'.mp4'),width) if pixels else None
    with np.load(folder/'det.npz') as d:
        data=observe(d,width,events)
        data.update(film=str(d['film']),reader=str(d['reader']))
    with np.load(folder/'fit.npz') as fit:
        z=fit['zoom']
        data.update(at_limit=int((z>=1.46).sum()),z95=round(float(np.quantile(z,.95)),3))
    file=read(folder/'fit.json')
    if file['film']!=data['film']:raise ValueError('Different take')
    data.update(width=width,role=key,action=file['action'],height_gap=file['raw_height_gap'])
    return data


def travel_range(positions,feet,forward):
    """Typical foot excursion relative to the moving shell, in centimetres."""
    pts=np.asarray(positions)
    axis=np.asarray(forward)
    if (pts.ndim!=3 or pts.shape[0]<12 or pts.shape[2]!=3 or not np.isfinite(pts).all()
            or axis.shape!=(3,) or not np.isclose(np.linalg.norm(axis),1)):
        raise ValueError("Invalid recorded stride")
    rel=pts[:,feet]-pts[:,:1]
    def spread(v):
        lo,hi=np.quantile(v,[.06,.94],axis=0)
        return round(float(np.median(hi-lo)),4)
    return dict(sweep=spread(rel@axis),lift=spread(rel[...,2]))


def movement(folder,stage,rig,meta,report):
    """Separate the film's movement from the edited stride and foot planting."""
    feet=[rig['names'].index(k)for k in rig['aux']['feet']]
    if len(feet)!=report['feet']:raise ValueError("Tracker and rig leg counts differ")
    axis=meta['contact']['forward']
    loop=meta['period']
    with np.load(folder/'fit.npz',allow_pickle=False) as data:
        recorded=data['positions']
        if len(recorded)!=report['frames']:raise ValueError("Inconsistent number of solved frames")
        raw=travel_range(recorded[10:-4],feet,axis)
    with np.load(stage/(meta['name']+'.npz'),allow_pickle=False) as data:
        edited=travel_range(data['positions'],feet,axis)
    step=float(loop['error'])
    scale=float(rig['size'][2])
    if not np.isfinite([scale,step]).all() or scale<=0 or step<0:
        raise ValueError("Invalid motion scale or period")
    return dict(source_cm=raw,cut_cm=edited,cycle_error=round(step,5),height_cm=round(scale,4),
                footfalls=len(loop['contacts']),cycle_s=round(float(meta['length']),5))


def risk(report,flow):
    """Price cropping, obscured feet, weak motion and an irregular cadence separately."""
    n=report['frames']
    edge=report['edge_frames']/n
    zoom=report['at_limit']/n
    hidden=report['both']/(report['feet']*n)
    step=flow['cycle_error']
    scale=max(flow['height_cm'],1.)
    flat=min(flow['source_cm']['lift']/(.021*scale),flow['source_cm']['sweep']/(.04*scale))
    flags=[]
    if edge>.055:flags.append("edge")
    if zoom>.075:flags.append("scale")
    if hidden>.032:flags.append("lost")
    if step>.37:flags.append("irregular")
    if flat<.85:flags.append("still")
    cost=13.*min(1.,edge*2.1)+6.*min(1.,zoom*2.)+99.*min(.15,hidden)
    cost+=10.*min(.9,step)+12.*max(0.,1.-flat)
    return dict(issues=flags,penalty=round(cost,4),motion=flow,frame=report)


if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders',nargs='+',type=Path)
    parser.add_argument('--no-pixels',action='store_true')
    parser.add_argument('--actions',nargs='+',default=TRAVEL)
    args=parser.parse_args()
    table=[]
    for folder in args.folders:
        key=next((folder/'assets').glob('*/creature.json')).parent.name
        for take in args.actions:
            if not (folder/'runs'/key/'clips'/take/'fit.json').is_file():continue
            item=check(folder,key,take,not args.no_pixels)
            item['name']=take
            item['folder']=str(folder)
            table.append(item)
    print(json.dumps(table,indent=2))
