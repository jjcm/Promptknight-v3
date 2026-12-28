"""Verify actual chase cameras against the chassis, wheels and seat on recorded drives.
These are conservative points on the vehicle, not a visibility estimate for
the driver's particular skin. Negative margin puts a point outside the frame.
"""
import argparse,csv,json,re
from pathlib import Path
import numpy as np
ROOT=Path(__file__).resolve().parents[2]
def basis(pitch,yaw,roll):
    p,y,r=np.radians([pitch,yaw,roll])
    sp,sy,sr=np.sin([p,y,r]);cp,cy,cr=np.cos([p,y,r])
    return np.array([[cp*cy,cp*sy,sp],[sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp],
                     [-cr*sp*cy-sr*sy,sr*cy-cr*sp*sy,cr*cp]]).transpose(2,0,1)
def read(path):
    t=np.genfromtxt(path,delimiter=',',names=True)
    hz=round(1/float(np.median(np.diff(t['seconds']))))
    if not np.isfinite(t.view(float)).all() or not np.array_equal(t['frame'],np.arange(len(t))) or not np.allclose(t['seconds'],t['frame']/hz,atol=.0002):
        raise ValueError(f'Nonfinite or missed samples in {path}')
    t=t[t['seconds']>.35]
    def triplet(fields):
        return np.stack([t[col] for col in fields.split()],axis=-1)
    hub=triplet('x y z')
    eye=triplet('eye_x eye_y eye_z')
    rot=basis(t['angle'],t['yaw'],t['bank'])
    view=basis(t['pitch'],t['heading'],np.zeros(len(t)))
    body=[(x,y,z) for x in (-183,183) for y in (-97,97) for z in (29,129)]
    wheels=[(x,y,z) for x in (-122,122) for y in (-102,102) for z in (0,80)]
    sample=np.array([*body,*wheels,(0,0,94),(0,0,216)],float)
    arm=eye-hub
    rel=np.einsum('pi,nij->npj',sample,rot)-arm[:,None,:]
    x,y,z=np.moveaxis(np.einsum('npj,nij->npi',rel,view),2,0)
    assert x.min()>0,(path,x.min())
    d=x*np.tan(np.radians(.5*t['fov']))[:,None]
    u=.5+.5*y/d
    v=.5-.5*z/(d*9/16)
    margin=np.minimum.reduce([u,1-u,v,1-v])
    worst=np.unravel_index(margin.argmin(),margin.shape)
    dcam=np.linalg.norm(np.diff(arm,axis=0),axis=1)
    step=np.abs(np.diff(t['pitch']))
    q=np.argmax(step)
    return {'key':path.stem,'hz':hz,'ranCm':round(float(t['station'][-1]),2),'frames':len(t),'seconds':round(float(t['seconds'][-1]),2),
        'kmh':round(float(t['motor'].max())*.036,2),'hp':int(t['integrity'].min()),
        'rear':round(float(v[:,:16].max()),4),
        'inside':int((margin.min(axis=1)>=0).sum()),'minMargin':round(float(margin.min()),5),
        'worstSample':int(worst[1]),'worstFrame':int(t['frame'][worst[0]]),
        'pitchPeakFrame':int(t['frame'][q+1]),'maxPitchDeg':round(float(step.max()),4),
        'maxMotionCm':round(float(dcam.max()),3),'nearCm':round(float(np.linalg.norm(arm,axis=1).min()),1),
        'maxFov':round(float(t['fov'].max()),2)}
def measure(tag,strict=False):
    inp=ROOT/'Saved'/'Shots'/tag
    paths=sorted(inp.glob('peak*.csv')) or [inp/'travel.csv']
    rows=[read(f) for f in paths]
    hz={r['hz'] for r in rows}
    log=ROOT/'Saved'/(tag+'.log')
    text=log.read_text(errors='replace') if log.is_file() else ''
    plan=re.search(r'-NightTravelPlan=(uphills|downhills)\b',text)
    pitch=re.search(r'-NightDrivePitch=([\d.-]+)',text)
    course=plan.group(1) if plan else None
    if strict:
        if not course or len(hz)!=1 or f'-NightHz={rows[0]["hz"]}' not in text or '-NightAscent' not in text:
            raise ValueError(f'Unverified capture settings {tag}')
        with (ROOT/'Saved/Views'/(course+'.csv')).open() as file:
            target={r[0]:float(r[4]) for r in csv.reader(file)}
        if set(target)!={r['key'] for r in rows} or len(target)!=128:
            raise ValueError(f'Unexpected route list {tag}')
        for r in rows:
            length=target[r['key']]
            r['targetCm']=length
            if (r['ranCm']+.02<length or r['hp']!=460 or r['kmh']>81.4 or r['inside']!=r['frames']):
                raise ValueError(f'Failed drive in {tag}: {r}')
    data={'capture':tag,'plan':course,'hz':rows[0]['hz'],'inputPitch':float(pitch.group(1)) if pitch else -12,
          'warmupSeconds':.35,'strict':strict,'aspect':'16:9','pointCount':18,'positions':'Eight chassis corners, tire top and bottom centers at outer sidewalls, seat and point 216 cm above car origin. Neutral suspension.',
          'frames':sum(x['frames'] for x in rows),'inside':sum(x['inside'] for x in rows),
          'worst':min(rows,key=lambda x:x['minMargin']),'fastestPitch':max(rows,key=lambda x:x['maxPitchDeg']),
          'largestStep':max(rows,key=lambda x:x['maxMotionCm']),'drives':rows}
    print(tag,len(paths),'courses',data['frames'],'frames',data['frames']-data['inside'],'outside')
    print('worst',data['worst'])
    print('pitch',data['fastestPitch']['key'],data['fastestPitch']['maxPitchDeg'],'motion',data['largestStep']['key'],data['largestStep']['maxMotionCm'])
    return data
if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tags',nargs='+')
    cli.add_argument('--write',type=Path)
    cli.add_argument('--strict',action='store_true',help='Require the full set of 128 routes, complete travel, full vehicle health, normal speed and all samples in frame')
    args=cli.parse_args()
    result=[measure(t,args.strict) for t in args.tags]
    if args.write:
        args.write.write_text(json.dumps(result,indent=1)+'\n')
