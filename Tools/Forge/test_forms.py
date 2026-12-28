"""Round-trip fixtures for rigid, suspended and serpentine performers.
Run in a private test directory on Sabin. These have no source films and
are deliberately excluded from all production packages.
"""
from pathlib import Path
import json,sys
import numpy as np

FIXTURES={'case01':('hover',0.,'Metal cabinet'),
          'float01':('hover',0.,'A tiny yellow fish with floppy fins'),
          'snake01':('serpent',36.,'A viper with a long tail')}

def prepare():
    from skimage.measure import marching_cubes
    from scipy.ndimage import gaussian_filter
    start=np.array([-1.39,-.943,-.129])
    stop=np.array([1.39,.943,1.345])
    dims=(177,121,97)
    x,y,z=np.ogrid[tuple(slice(a,b,n*1j) for a,b,n in zip(start,stop,dims))]
    step=(stop-start)/(np.array(dims)-1)
    def ball(cx,cy,cz,l,w,h,p=2):
        value=(np.abs((x-cx)/l)**p+np.abs((y-cy)/w)**p+np.abs((z-cz)/h)**p)**(1/p)
        np.minimum(f,(value-1)*min(l,w,h),out=f)
    for name,(kind,yaw,text) in FIXTURES.items():
        f=np.full(dims,10.,np.float32)
        if kind=='serpent':
            for t in np.linspace(0.,1.,67):
                r=.132-.074*t*t
                ball(.61-1.67*t,.227*np.sin(2*np.pi*t),r,r*1.09,r,r)
            for t in np.linspace(.04,1.,19):
                ball(.61+.12*t*t-.074*np.sin(t*np.pi),.02*t,.13+.704*t,.122,.129+.088*t*t,.16)
            ball(.777,.02,.856,.264,.213,.184)
        elif name=='case01':
            ball(.0,.0,.524,.296,.406,.523,12)
            ball(.29,.0,.649,.049,.312,.246,9)
        else:
            ball(.048,0.,.48,.507,.398,.476)
            ball(-.48,0.,.48,.202,.123,.193)
            for sign in (-1,1):
                ball(.0,.39*sign,.501,.158,.195,.073)
                ball(.416,.199*sign,.63,.086,.083,.085)
        v,f,n,_=marching_cubes(gaussian_filter(f,.59),level=0,spacing=step,step_size=2)
        v+=start
        c,s=np.cos(np.radians(yaw)),np.sin(np.radians(yaw))
        R=np.array([[c,-s,0],[s,c,0],[0,0,1]])
        rgb=np.full((256,256,3),[38,177,173],np.uint8)
        rgb[175:]=[236,172,52];rgb[:40]=[89,102,199]
        rgb[:,2::29]=[19,83,102];rgb[2::29]=[19,83,102]
        uv=np.column_stack([np.clip(.5+v[:,0]*.42,0.,1.),np.clip(v[:,2]*.94,0.,1.)])
        np.savez(name+'.npz',v=v@R.T,f=f,n=n@R.T,uv=uv,tex=rgb)
def bind():
    import anatomy
    for name,(kind,yaw,text) in FIXTURES.items():
        m=dict(np.load(name+'.npz'))
        spec=dict(id=name,rig=kind,name='Calibration',prompt=text,height=126 if kind=='serpent' else 108)
        rig=anatomy.Rig(spec,m)
        rig.weights(m)
        path=Path('Binds/Local')/name
        anatomy.save(m,rig,path)
        R=np.array(rig.conversion['rotation'])
        angle=np.degrees(np.arctan2(R[1,0],R[0,0]))
        print(name,'cm',rig.size.round(1),'angle',round(angle,1),'head',rig.p['head'].round(1),flush=True)
        assert len(rig.names)==(20 if kind=='serpent' else 14)
        if kind=='serpent':
            assert abs(angle+yaw)<13 and rig.p['head'][2]>.695*rig.size[2]
            assert rig.p['tail12'][0]<-.345*rig.size[0]
        else:
            assert rig.aux['rigid']==(name=='case01')

def treadmill(a):
    import pose,timing,feet,inspect_motion,pack,envelope
    import floatrig,serpent
    clips={}
    reports=[]
    for key in timing.GAITS:
        yaw={'left':-.5*np.pi,'right':.5*np.pi,'reverse':np.pi}.get(key,0.)
        fast=key in ('run','sprint')
        frames=[]
        for t in np.arange(64)/64:
            u=t+.022*np.cos(pose.TAU*t)
            p=pose.sample(a,u,speed=1.85 if fast else 1.,direction=yaw,crouch=float(key=='crouch_walk'))
            p.p+=np.array([4.1,1.75,1.7+1.1*np.sin(t*pose.TAU)])
            p.r[0]=p.r[0]@pose.ry(.047*np.cos(u*pose.TAU))
            for j in range(4,len(p.r)):p.r[j]=p.r[j]@pose.rx(.021*np.cos(j+u*pose.TAU*5))
            p.fk()
            frames.append(p)
        motion=timing.Motion(a,key,frames,.683 if fast else 1.01,True,{})
        (serpent.slither if a.kind=='serpent' else floatrig.suspend)(motion,key)
        clips[key]=motion.as_track()
        p,r=motion.matrices()
        assert np.max(abs(np.linalg.det(r)-1.))<.0001
        lens=np.linalg.norm(p[:,1:]-p[:,a.parent[1:]],axis=-1)
        assert np.max(abs(lens-np.linalg.norm(a.rel[1:],axis=-1)))<.0001
        if a.aux.get('rigid'):assert np.max(abs(r-r[:,:1]))<1.e-5
        hz=64/motion.duration
        vel=timing.vectors(np.roll(r,-1,axis=0)@r.swapaxes(2,3))
        speed=np.linalg.norm(vel,axis=-1)*hz*180/np.pi
        bounds=envelope.measure(motion)
        low=bounds[:,2]
        print('%7s %12s  %3d cm  min %.3f  max %.3f  %.1f deg/s'%(a.key,key,motion.stride,low.min(),low.max(),speed.max()),flush=True)
        assert low.min()>-.05
        if a.kind=='serpent': assert low.max()<1.75
        else: assert low.min()>7.2
        reports.append(dict(name=key,stride=motion.stride,low=float(low.min()),high=float(low.max()),speed=float(np.max(speed))))
    (a.folder/'treadmill.json').write_text(json.dumps(reports,indent=2))
    if a.key in FIXTURES and a.spec['name']=='Calibration':
        from test_contacts import export_fixture
        export_fixture(a,clips)
def diagnostics():
    import pose,test_lenses
    records=[]
    for name in FIXTURES:
        a=pose.Actor(Path('Binds/Local')/name)
        treadmill(a)
        for lag in [0,2]:
            records.append(test_lenses.evaluate(a.folder,lag))
    Path('optics.json').write_text(json.dumps(records,indent=2)+'\n')
    for item in records:
        assert item['fit_p95_cm']<4.3 and item['fit_p95_cm']<item['raw_p95_cm']
        assert abs(item['stride_period']-22)<1.2
if __name__=='__main__':
    if '--prepare' in sys.argv:prepare()
    else:
        bind()
        diagnostics()
