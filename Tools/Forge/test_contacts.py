"""Locomotion calibration using measured joint lengths and known treadmill paths.
For commissioning only. No takes, actor bundles or film records are created.
"""
from pathlib import Path
from math import pi
import sys,json
import numpy as np
import pose,timing,feet,skitter,inspect_motion,pack

def run(a):
    assert a.kind=='crawler'
    clips={}
    count=len(a.aux['feet'])
    reports=[]
    for key in timing.GAITS:
        yaw={'left':-pi*.5,'right':pi*.5,'reverse':pi}.get(key,0.)
        fast=key in ('run','sprint')
        unit=pose.rz(yaw)[:,0]
        frames=[]
        for t in np.arange(64)/64:
            # Per-axis drift, bank, torso sway and a repeatable sensor ripple.
            u=t+.022*np.cos(pose.TAU*t)
            p=pose.sample(a,u,speed=1.95 if fast else 1.,direction=yaw,crouch=float(key=='crouch_walk'))
            p.p+=np.array([4.1,1.75,1.7+1.1*np.sin(t*pose.TAU)])
            p.r[0]=p.r[0]@pose.ry(.047*np.cos(u*pose.TAU))
            for j in range(4,len(p.r)):p.r[j]=p.r[j]@pose.rx(.021*np.cos(j+u*pose.TAU*5))
            p.fk()
            frames.append(p)
        motion=timing.Motion(a,key,frames,.562 if fast else .93,True,{})
        skitter.gait(motion,unit)
        clips[key]=motion.as_track()
        p,r=motion.matrices()
        metrics=inspect_motion.contact(a,motion,p,r)
        assert len(metrics)==count
        assert np.max(abs(np.linalg.det(r)-1.))<.0001
        lens=np.linalg.norm(p[:,1:]-p[:,a.parent[1:]],axis=-1)
        assert np.max(abs(lens-np.linalg.norm(a.rel[1:],axis=-1)))<.0001
        measurements=list(metrics.values())
        peak=lambda k:max(row[k]['p95'] for row in measurements)
        shift=max(row['integrated_slide_cm'] for row in measurements)
        hz=64/motion.duration
        vel=timing.vectors(np.roll(r,-1,axis=0)@r.swapaxes(2,3))
        speed=np.linalg.norm(vel,axis=-1)*hz*180/pi
        error=peak('gap_cm')
        miss=peak('grounded_step_cm')
        reports.append(dict(name=key,periods=motion.meta['contact'],step=miss,gap=error,slide=shift,speed=float(np.max(speed))))
        print('%7s %12s  %3d cm  slide %.3f  gap %.3f  step %.3f  %.1f deg/s'%(a.key,key,motion.stride,shift,error,miss,speed.max()),flush=True)
    pack.contact_data(a)
    data=pack.motion_data(a,clips)
    expected=4+sum(4+len(k)+20+(80 if count==10 else 64)+len(c['poses'])*(36+len(a.p)*8) for k,c in clips.items())
    if 'sockets' in a.aux.get('claws',{}):
        assert data[expected:expected+4]==b'JAW1'
        expected+=36
    assert len(data)==expected
    (a.folder/'treadmill.json').write_text(json.dumps(reports,indent=2))
    if a.key in ('walker6','walker8','walker10') and a.spec['name']=='Calibration':
        export_fixture(a,clips)
    assert all(t['gap']<1. and t['step']<.5 and t['slide']<1.5 for t in reports)

def export_fixture(a,clips):
        # Private Unreal importer fixture. Rehearsal tracks have no provenance
        # and cannot be installed by the forge or added to the house cast.
        from PIL import Image
        import trimesh
        out=Path('Fixtures')
        out.mkdir(exist_ok=True)
        m=a.surface()
        color=Image.fromarray(m['tex']).resize((1024,1024))
        material=trimesh.visual.material.PBRMaterial(baseColorTexture=color,
                   metallicRoughnessTexture=Image.new('RGB',(1024,1024),(220,101,112)))
        visual=trimesh.visual.texture.TextureVisuals(uv=m['uv'],material=material)
        mesh=trimesh.Trimesh(vertices=m['v'],faces=m['f'],visual=visual,process=False)
        path=Path('Art/Local')/(a.key+'.glb')
        path.parent.mkdir(parents=True,exist_ok=True)
        mesh.export(path)
        tracks=pack.rehearsal(a)
        tracks.update(clips)
        pack.bundle(a.folder,out,tracks)
if __name__=='__main__':
    for folder in sys.argv[1:] or ['Binds/Local/walker6','Binds/Local/walker8']:
        run(pose.Actor(Path(folder)))
