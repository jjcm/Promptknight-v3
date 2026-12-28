"""Exercise paired hard-surface hinges without a filmed character."""
from pathlib import Path
import json
import tempfile

import numpy as np
import pose
import armour
import socket_plate as sp
import influences


def dummy(folder):
    a=object.__new__(pose.Actor)
    a.kind='biped'
    a.folder=folder
    a.h=190.
    a.names=[]
    store=[]
    parents=[]
    def joint(name,xyz,parent=None):
        a.names.append(name)
        parents.append(a.names.index(parent) if parent else 0)
        store.append(xyz)
    joint('pelvis',[0,0,90])
    joint('waist',[0,0,110],'pelvis')
    joint('chest',[0,0,131],'waist')
    joint('head',[0,0,172],'chest')
    for side,sign in [('R',1),('L',-1)]:
        joint('clavicle'+side,[0,6*sign,139],'chest')
        joint('shoulder'+side,[0,40*sign,140],'clavicle'+side)
        joint('elbow'+side,[0,50*sign,110],'shoulder'+side)
        joint('wrist'+side,[0,64*sign,79],'elbow'+side)
        joint('roll'+side+'0',[0,57*sign,94],'elbow'+side)
    a.index={k:i for i,k in enumerate(a.names)}
    a.p=np.asarray(store,float)
    a.parent=np.asarray(parents)
    h=dict(front=0.,out=40.,up=140.,plane=[0.,.23],radius=15.,
           observations=[110,127])
    a.aux=dict(torso=dict(collar=172.,pit=115.,hinges=h))

    parts=[]
    N=128
    for sign in [-1,1]:
        axis=sp.unit(np.array([0.,sign,-.23]))
        up=np.cross([float(sign),0.,0.],axis)
        side='R' if sign>0 else 'L'
        stages=[(1.42,-.53,.31),(1.27,-.42,.44),(1.16,-.36,.52),
                (1.08,-.297,.59),(1.05,-.22,.62),(1.,-.07,.71),
                (.97,.15,.78),(.89,.29,.87),(.74,.34,.92)]
        part=sp.lathe(a.at('shoulder'+side),axis,up,sign,15.,np.arange(N)*2*np.pi/N,(.12,.73),
                      a.index['chest'],stages,1.)
        part['joints'][4*N:,0]=a.index['shoulder'+side]
        part['joints'][N:2*N,1]=a.index['head']
        part['weights'][N:2*N,:2]=[.977,.023]
        parts.append(part)
    m={k:np.vstack([p[k] for p in parts]) for k in ('v','n','uv','tan','joints','weights')}
    m['f']=np.vstack([parts[0]['f'],parts[1]['f']+len(parts[0]['v'])])
    m['tex']=np.ones((512,512,3),'u1')*45
    a.m,rows=armour.bearing(a,m)
    (folder/'undercoat.json').write_text(json.dumps(dict(bearing=dict(offset=512-rows,height=rows))))
    influences.preserve(a)
    return a


def tests(folder):
    a=dummy(folder)
    input_mesh=a.m
    rows=len(input_mesh['v'])
    before={k:x.copy() for k,x in input_mesh.items()}
    faces=before['bind_vital']
    got=sp.apply(a)
    assert got and got['split_vertices']>0 and got['added_triangles']>=9000,got
    assert all(np.array_equal(input_mesh[k],v) for k,v in before.items())
    m=a.m
    assert len(m['v'])==len(m['joints'])==len(m['bind_vital'])
    assert (m['uv']>=0).all() and (m['uv']<=1).all()
    assert m['f'].min()>=0 and m['f'].max()<len(m['v'])
    new=m['f'][len(before['f']):]
    u,v,w=m['v'][new].transpose(1,0,2)
    n=np.cross(w-u,v-u)
    assert np.all(np.linalg.norm(n,axis=1)>.000001)
    assert np.mean((n*m['n'][new].mean(1)).sum(1)>0)>.995
    mass=(m['weights']*sp.owners(a)[m['joints']]).sum(1)
    # Every endpoint of a newly separated triangle follows the same part.
    # A high rotation should expose a hard lip, never an elongated bridge.
    # The yoke carries part of the trim. No facet may connect the arm
    # across the new seam to the fixed chest wall.
    margin=mass[m['f']]
    assert not ((margin.min(1)<.002)&(margin.max(1)>.65)).any()
    assert np.max(np.ptp(margin,axis=1))<=sp.HINGE_SHARE+.0001
    byte=influences.quantize(a)
    assert np.array_equal((influences.face(a)*byte).sum(1)[:rows],faces)
    assert np.all(byte.sum(1)==255)
    assert np.allclose(m['weights'].sum(1),1.)
    assert sp.apply(a) is None
    assert a.m is m
    b=dummy(folder)
    surface=b.m
    b.m['uv'][b.m['v'][:,1]<0,1]=.04
    assert sp.apply(b) is None and surface is b.m
    b.aux.clear()
    assert sp.apply(b) is None


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as root:tests(Path(root))
    print('Verified two mechanical sockets, front winding, closed caps, vital labels and missing-ring rejection')
