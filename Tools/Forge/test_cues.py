"""Dry-run the body, object and editor interfaces on isolated Sabin fixtures.
There is no recording or motion-library export. Only the Unreal dev importer
reads these diagnostic bundles from its private sandbox.
"""
from pathlib import Path
from unittest.mock import patch
from types import SimpleNamespace
import numpy as np
from scipy.interpolate import CubicSpline
import pose,timing,direct,camera,cut,grip,pack,arsenal,clearance,inspect_motion
from test_forms import FIXTURES

def sample(a,name,g):
    n=124
    t=np.arange(n)
    take=timing.Take.__new__(timing.Take)
    take.a=a
    take.role=a.key
    take.key=take.name=name
    take.N=n
    take.quality=np.full(n,2.)
    take.source=dict(film=None,reader=None,error=None)
    take.hz=24.
    take.t=t
    poses=[]
    for i in t:
        u=i/(n-1)
        kick=float(name in pose.WEAPONS)*np.exp(-((i-66.)/3.2)**2)
        load=float(name.startswith('reload'))*np.sin(u*np.pi)**4
        speed=float(name in timing.GAITS or name.startswith('carry_'))
        speed*=1.75 if name in ['run','sprint'] or name.startswith('carry_') else 1.
        airborne=float(name in ['jump','landing','fall','glide'])*np.sin(u*np.pi)**2
        period=22.3 if speed else 55.
        f=pose.sample(a,i/period+.03,speed=speed,direction=float(np.arctan2(*take.axis()[1::-1])),
               g=g,crouch=float(name.startswith('crouch')),idle=.3*np.sin(u*2.*np.pi),
               aim=np.sin(u*np.pi),air=airborne,kick=kick,reload=load)
        poses.append(f)
    take.p=np.stack([p.p for p in poses])
    take.r=np.stack([p.r for p in poses])
    take.channels=CubicSpline(t,np.hstack((take.p[:,0],take.r.reshape(n,-1))))
    props=None
    if g>=0:
        x=np.stack([p.weapon for p in poses])
        angle=np.array([-np.arcsin(p.weaponR[2,0]) for p in poses])
        hand=np.stack([grip.socket(p) for p in poses])
        props=(SimpleNamespace(gun=g),CubicSpline(t,np.column_stack([x,angle,hand])),poses[0].weaponS,np.ones((n,2)))
    return take,props

def stage(a):
    assert a.key in FIXTURES and a.spec['name']=='Calibration'
    L=camera.design(a)['layout']
    clips={}
    for name in direct.ACTIONS:
        cue=direct.cue(a.key,a.meta,name,0)
        g=pose.WEAPONS.index(cue['ref'][:-4]) if cue['ref']!='ref.png' else -1
        take,props=sample(a,name,g)
        with patch.object(grip,'prop_fit',return_value=props):
            for c in cut.edit(take):
                assert c.name not in clips
                track=c.as_track()
                clips[c.name]=track
                if g>=0:
                    gap=min(clearance.gap(p,g,p.weapon,p.weaponR,p.weaponS) for p in c.poses)
                    bottom=min(arsenal.equip(p)[0]['v'][:,2].min() for p in c.poses[::4])
                    if gap<0. or bottom<0.:print(a.key,c.name,'gap %.2f  floor %.2f'%(gap,bottom))
                p,r=c.matrices()
                assert np.isfinite(p).all() and np.isfinite(r).all()
                if a.aux.get('rigid'):assert np.max(abs(r-r[:,:1]))<1.e-5
    assert len(clips)==51
    out=Path('Full')
    out.mkdir(exist_ok=True)
    pack.bundle(a.folder,out,clips,keep_glb=True)
if __name__=='__main__':
    for name in FIXTURES:stage(pose.Actor(Path('Binds/Local')/name))
