"""Synthetic cloth, split fingers, cheek and eyelid regression checks on Sabin."""
from types import SimpleNamespace
import cv2
import numpy as np
import finish,plush,renew,studio,visage

def panel():
    mesh=dict(v=np.array([[0,0,0],[12,0,0],[0,12,0], [0,0,3],[12,0,3],[0,12,3]],'f'),
              f=np.array([[0,1,2],[3,5,4],[1,1,1]],'i'))
    sample=np.array([[3,3,.125],[3,3,2.91],[-3,-4,3],[6,6,0],[7,7,0]],'f')
    d,f,w=plush.closest_surface(mesh,sample)
    np.testing.assert_allclose(d,[.125,.09,5.,0.,2**.5],atol=2e-6)
    np.testing.assert_allclose(w[0],[.5,.25,.25])
    assert f[0].max()<=2 and f[1].min()>=3
    for bad in [np.zeros((4,2)),np.ones((2,3))*np.inf]:
        try:plush.closest_surface(mesh,bad)
        except ValueError:pass
        else:raise AssertionError('Invalid coordinates')
    mesh.update(joints=np.zeros((6,4),'u1'),weights=np.zeros((6,4),'f'))
    mesh['joints'][:,0]=np.arange(6)
    mesh['weights'][:,0]=1.
    actor=SimpleNamespace(names=list('abcdef'),surface=lambda:mesh)
    # The first two target points are welded, with distinct chart entries.
    fitted=dict(v=np.vstack((sample[0],sample[:2],mesh['v'])))
    q=renew.inherit(actor,fitted)
    assert q[-1]==.125
    for field in ['weights','joints']:np.testing.assert_array_equal(fitted[field][0],fitted[field][1])
    np.testing.assert_allclose(fitted['weights'].sum(1),1.,atol=1e-6)
    np.testing.assert_array_equal(fitted['joints'][3:,0],np.arange(6))
    np.testing.assert_allclose(fitted['weights'][0,:3],[.5,.25,.25],atol=.027)
    assert np.all(fitted['weights'][3:,0]>.995)
    # Separated fingertips are close to one another in world coordinates.
    mesh['v'][3:,2]=.29
    folded=dict(v=np.array([[0,0,.01],[0,0,.28]],'f'))
    renew.inherit(actor,folded)
    np.testing.assert_array_equal(folded['joints'][:,0],[0,3])
    assert folded['weights'][:,0].min()>.96

def lining():
    raw=np.array([[0.,0.,0.],[12.,0.,0.],[12.,12.,0.],[0.,12.,0.]])
    t=np.array([[0,1,2],[0,2,3]],'i')
    src=dict(v=np.vstack([raw,raw+[0.,0.,150.]]).astype('f'),f=np.vstack([t,t+4]))
    actor=SimpleNamespace(surface=lambda:src,h=172.,at=lambda k:np.array([0.,0.,150.]))
    # Two charts share a diagonal. The forehead and any unsupported
    # gap stay fixed even when intact cloth at the same x/y contracts.
    points=np.vstack([raw[[0,1,2,0,2,3]]+[0.,0.,.243],
                      raw[:3]+[0.,0.,150.24],raw[:3]+[0.,0.,1.18]])
    shell=dict(v=points.copy(),f=np.arange(len(points)).reshape(-1,3))
    assert abs(renew.settle(actor,shell)-.058)<1.e-6
    np.testing.assert_array_equal(shell['v'][[0,2]],shell['v'][[3,4]])
    np.testing.assert_array_equal(shell['v'][6:],points[6:])
    np.testing.assert_allclose(shell['v'][:6,2],.243-.058,atol=1.e-6)
    def normals(v):
        tri=v[shell['f']]
        return np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
    assert np.all((normals(shell['v'])*normals(points)).sum(1)>0)

def field():
    import pigment
    pts=np.array([[.17,.31,-.19],[-.26,.11,.236],[-.182,.364,.12]])
    cfg=dict(rotation=[[0.,1.,0.],[-1.,0.,0.],[0.,0.,1.]],scale=181.74,offset_xy=[1.91,-1.55])
    lo=np.array([-.276,-.285,-.47])
    hi=np.array([.217,.38,.49])
    registered=(pts[:,[1,0,2]]*[-1.,-1.,1.]-(hi+lo)*.5)@np.array(cfg['rotation']).T*cfg['scale']
    registered[:,2]+=(hi[2]-lo[2])*.5*cfg['scale']
    registered[:,:2]-=np.array(cfg['offset_xy'])
    np.testing.assert_allclose(pigment.inverse(registered,cfg,(lo,hi)),pts,atol=1e-10)
    for error in [np.nan,106.]:
        try:pigment.inverse(registered+error,cfg,(lo,hi))
        except ValueError:pass
        else:raise AssertionError('Bad recovery coordinates accepted')

def brow():
    # Create an exaggerated bilateral lash ridge on a smooth face, with
    # another surface behind the eyes to catch back-facing changes.
    basis=studio.camera(0.,0.)
    w,h,n=450,475,360
    step=.059
    c=np.zeros(3)
    gap=106
    span=gap*step
    yy,xx=np.mgrid[-1.61:1.7:101j,-1.83:1.83:123j]
    ridge=np.exp(-((yy+.098)/.043)**2-((abs(xx)-.5)/.224)**2)
    points=np.stack((xx,yy,1.1-.038*(xx**2+yy**2)+ridge*.324),2).reshape(-1,3)*span
    nested=points.copy()
    nested[:,2]-=10.
    p=np.vstack([points,nested])@basis.T
    i=np.arange(len(points)).reshape(xx.shape)
    per=np.stack((i[:-1,:-1],i[1:,:-1],i[:-1,1:],i[1:,1:]),2).reshape(-1,4)
    faces=np.vstack([per[:,[0,1,2]],per[:,[2,1,3]]])
    direction=np.tile(basis[:,2],(len(p),1)).astype('f')
    tex=np.full((2048,2048,3),[156,87,73],'u1')
    uv=np.tile(np.stack((.12+xx*.04,.899+yy*.018),2).reshape(-1,2),(2,1))
    m=dict(v=p.copy().astype('f'),uv=uv.astype('f'),n=direction.copy(),tex=tex,
           f=np.vstack([faces,faces+len(points)]).astype('i'),
           joints=np.zeros((len(p),4),'u1'),weights=np.zeros((len(p),4),'f'))
    m['weights'][:,0]=1.
    m.update(finish.shading(m))
    _,depth=studio.project(m,w,h,basis,step,n*.5,c,flat=True)
    scene=SimpleNamespace(c=c,basis=basis,z=depth,valid=np.isfinite(depth),n=n,
                          w=w,h=h,step=step,origin=np.array([w*.5,n*.5]))
    centers=np.array([.5-gap/(2*n),.5+gap/(2*n)])
    windows=np.stack([centers-.064,[.48,.48],centers+.064,[.52,.52]],1)
    raw=m['v'].copy()
    report=visage.finish_profile(m,scene,windows,False)
    assert report['ear_tips']==0 and 1.<report['brow_depth_cm']<2.35,report
    np.testing.assert_array_equal(raw[len(points):],m['v'][len(points):])
    np.testing.assert_array_equal(raw@basis[:,:2],m['v']@basis[:,:2])
    actor=SimpleNamespace(index={'head':3},surface=lambda:m)
    mats=np.zeros((len(tex),len(tex),4),'u1')
    visage.orbits(actor,mats,report)
    assert report['new_orbit_vertices']==len(m['v'])-len(raw)>2900
    assert np.all(m['joints'][len(raw):,0]==3)
    assert np.all(m['weights'][len(raw):,0]==1.)
    assert m['uv'].min()>0 and m['uv'].max()<=1.
    assert m['f'].min()>=0 and m['f'].max()==len(m['v'])-1
    np.testing.assert_array_equal(raw[len(points):],m['v'][len(points):len(raw)])
    back=m['n'][len(points):len(raw)].copy()
    visage.harmonize(m,report)
    np.testing.assert_array_equal(back,m['n'][len(points):len(raw)])
    np.testing.assert_allclose(np.linalg.norm(m['n'],axis=1),1.,atol=1.e-5)
    np.testing.assert_allclose((m['n']*m['tan'][:,:3]).sum(1),0.,atol=1.e-5)
    assert (m['n'][len(raw):]@basis[:,2]).min()>.69
    # No chart space left. Keep both sides unchanged.
    m['uv'][0]=[.999,.945]
    saved=m['v'].copy()
    alternate=dict(camera=report['camera'])
    visage.orbits(actor,mats,alternate)
    assert 'new_orbit_vertices' not in alternate
    np.testing.assert_array_equal(saved,m['v'])

def views():
    import tempfile,json,reprint
    from pathlib import Path
    n=240
    y,x=np.mgrid[:n,:n]
    mid=np.array([[90.,103.],[150.,103.]])
    visible=np.ones_like(x,bool)
    tear=(x-93)**2+(y-104)**2<9**2
    assert not reprint.cover_zones(tear&False,visible,mid)['severe']
    damaged=reprint.cover_zones(tear,visible,mid)
    assert damaged['severe'] and damaged['fraction']['right']==0.
    assert not reprint.cover_zones(tear,x>97,mid)['severe']
    # A crest and chin strap do not warrant painting over a readable face.
    assert not reprint.cover_zones((y<61)|(y>173),visible,mid)['severe']
    try:reprint.cover_zones(tear,visible,mid[::-1])
    except ValueError:pass
    else:raise AssertionError('Unknown eye scale')
    scene=object.__new__(reprint.View)
    scene.n=scene.w=n
    scene.step=1.
    scene.x,scene.y=x,y
    scene.c=np.zeros(3)
    scene.basis=np.eye(3)
    scene.origin=np.full(2,n*.5)
    scene.valid=visible
    card=np.full((n,n,4),251,'u1')
    for a,b in mid:card[(x-a)**2+1.75*(y-b)**2<9.**2,:3]=14
    card[126:132,114:124,:3]=132
    scene.face=card
    scene.original=np.roll(card,6,axis=1)
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        def write(name,obj):(root/(name+'.json')).write_text(json.dumps(obj))
        def pair(dx=0):
            return dict(type='human',eyes=[[331+dx,396,419+dx,462],[581+dx,396,669+dx,462]])
        cam=dict(yaw=0.,size=n,mid=[0.,0.,0.],step=1.)
        write('target',pair())
        write('boxes',pair(25))
        write('camera',cam)
        uv,match=scene.landmark_alignment(root)
        assert match['periocular']>.98 and match['correlation']>.98
        np.testing.assert_allclose(uv[:,:,0],x+6,atol=.0001)
        write('boxes',pair(113))
        assert scene.landmark_alignment(root) is None
        write('boxes',dict(pair(25),type='hidden'))
        assert scene.landmark_alignment(root) is None
        write('boxes',pair(25))
        write('camera',dict(cam,yaw=23.))
        assert scene.landmark_alignment(root) is None
        write('camera',cam)
        scene.original[:,:,:3]=191
        assert scene.landmark_alignment(root) is None

if __name__=='__main__':
    cv2.setNumThreads(1)
    panel()
    lining()
    field()
    brow()
    views()
    print('Projection passed. Cloth, welds, fingertips, paired orbits, secondary surfaces and normal maps.')
