"""Geometry fixtures for crawler threshold and contact tests on Sabin.

The simple solids here are calibration jigs, never included as player assets.
"""
from pathlib import Path
import argparse
import json
import numpy as np

def prepare(pairs,name,yaw):
    from skimage.measure import marching_cubes
    from scipy.ndimage import gaussian_filter
    X,Y,Z=np.ogrid[-1.14:1.14:142j,-1.22:1.22:152j,-.13:1.21:85j]
    field=np.full((142,152,85),10,np.float32)
    def tube(p,q,r):
        delta=np.array(q)-p
        x,y,z=X-p[0],Y-p[1],Z-p[2]
        t=np.clip((x*delta[0]+y*delta[1]+z*delta[2])/(delta@delta),0,1)
        value=np.sqrt((x-t*delta[0])**2+(y-t*delta[1])**2+(z-t*delta[2])**2)-r
        np.minimum(value,field,out=field)
    def ball(x,y,z,a,b,c):
        np.minimum(field,(np.sqrt(((X-x)/a)**2+((Y-y)/b)**2+((Z-z)/c)**2)-1)*min(a,b,c),out=field)
    ball(-.207,0,.575,.485,.368,.347)
    ball(.156,0,.494,.413,.308,.242)
    ball(.514,0,.586,.222,.279,.224)
    for s in (1,-1):
        ball(.683,.129*s,.617,.092,.087,.102)
        tube([.433,s*.12,.742],[.576,.242*s,1.],.026)
        ball(.576,.242*s,1.,.042,.048,.046)
        for i in np.linspace(1,-1,pairs):
            pad=np.array([.844*i+.011,(.985-.269*i*i)*s,.059+.019*(i+1)])
            knee=np.array([.563*i+.052,(.707-.156*i*i)*s,.627+.029*i])
            root=np.array([.274*i+.058,.207*s,.405])
            r=.0715 if pairs==3 else .0625
            tube(root,knee,r)
            tube(knee,pad,r*.864)
            ball(*knee,.102,.101,.106)
            ball(*pad,.095,.11,.065)
            ball(*(pad*.557+knee*.443),.097,.101,.122)
    grid=np.array([-1.14,-1.22,-.13])
    step=np.array([2.28,2.44,1.34])/(np.array(field.shape)-1)
    v,f,n,_=marching_cubes(gaussian_filter(field,.64),level=0,spacing=step,step_size=2)
    v+=grid
    c,s=np.cos(np.radians(yaw)),np.sin(np.radians(yaw))
    rotation=np.array([[c,-s,0],[s,c,0],[0,0,1]])
    rgb=np.full((256,256,3),[38,177,173],np.uint8)
    rgb[175:]=[236,172,52]
    rgb[:40]=[89,102,199]
    texcoord=np.column_stack([np.clip(.5+v[:,0]*.5,0.,1.),np.clip(v[:,2],0.,1.)])
    np.savez(name+'.npz',v=v@rotation.T,f=f,n=n@rotation.T,uv=texcoord,tex=rgb)

def check(pairs,name,yaw):
    from anatomy import Rig,save
    m=dict(np.load(name+'.npz'))
    spec=dict(id=name,rig='crawler',pairs=pairs,name='Calibration',prompt='A mechanical walking frame.',height=106)
    rig=Rig(spec,m)
    rig.weights(m)
    dest=Path('Binds/Local')/name
    save(m,rig,dest)
    angle=np.degrees(np.arctan2(*np.array(rig.conversion['rotation'])[1,:2]))
    error=abs(yaw+angle)
    print(name,round(error,3),'degrees, floor',round(rig.aux['separation'],3),'head',rig.p['head'].round(1))
    assert error<3.1
    assert rig.p['head'][0]>rig.p['pelvis'][0]+18
    feet=rig.aux['feet']
    assert len(feet)==pairs*2 and max(abs(rig.p[k][2]) for k in feet)<15
    for side,sign in [('R',1),('L',-1)]:
        prior=1e5
        for j in range(pairs):
            leg=np.stack([rig.p[k+str(j)+side] for k in ['coxa','knee','pad']])
            assert np.all(leg[:,1]*sign>6) and leg[1,2]>leg[2,2]+21
            assert leg[2,0]<prior-15
            prior=leg[2,0]
    return dict(side_pairs=pairs,joint_count=len(rig.names),orientation_error=round(error,4))
if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--prepare',action='store_true')
    mode=parser.parse_args()
    reports=[]
    for pair,name,rot in [(3,'walker6',27),(4,'walker8',-36)]:
        if mode.prepare:prepare(pair,name,rot)
        else:reports.append(check(pair,name,rot))
    if reports:Path('fixtures.json').write_text(json.dumps(reports,indent=2)+'\n')
