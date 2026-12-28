"""Build an offline, orbitable reviewer from measured Unreal poses.

No generated motion or animation files here. This is a player for the
meshes and realized transforms logged by the same two contact runs.
"""
import argparse
import base64
import json
from pathlib import Path

from material_rings import candidates
from practice_reel import roster
from skin_motion import Skin, SAVED, ROOT, ACTIONS, np

PROOF=ROOT/'Proof'
HERE=Path(__file__).resolve().parent
ACTIONS_UI=['Sidearm slide','SMG slide','Rifle slide','Shotgun slide','Sniper slide','Mallet slide',
            'Climb 1.62 m','Climb 2.30 m','Climb 1.02 m','Steering']
assert len(ACTIONS_UI)==len(ACTIONS)


def pack(a,kind='f4'):
    return base64.b64encode(np.asarray(a,dtype='<'+kind).tobytes()).decode()


def records(tag,key,s):
    # File stores each point's influence in the same UE local space as the mesh.
    mats=np.concatenate([s.spin,s.off[...,None]],axis=-1)
    with np.load(SAVED/tag/(key+'-load.npz'))as f:
        assert list(f['bones'])==s.bones
        assert np.array_equal(f['info'],s.info)
        areas=f['areas'][:,-1]
        assert (areas[:,0]>0).all() and np.allclose(areas[:,0],areas[0,0])
        strain=areas[:,1:4]/areas[:,:1]*100.
        assert np.isfinite(strain).all() and (strain>=0).all()
    return dict(mats=pack(mats),rates=pack(strain),pin_error=s.delta)


def slices(tag,key,s):
    p=SAVED/tag/(key+'-rings.npz')
    if not p.exists():return [],np.empty((0,len(s.info),5))
    with np.load(p)as file:
        assert np.array_equal(file['info'],s.info)
        return json.loads(str(file['labels'])),file['results']


def loops(s,labels):
    from material_rings import weld
    weld(s)
    mapping=[]
    for row in labels:
        j,k=[s.bones.index(row[n])for n in ('start','end')]
        ring=max(candidates(s,j,k,row['fraction']),key=lambda x:x[0])
        _,area,a,b,mix,uv,arcs=ring
        assert len(a)==row['count']and abs(area-row['area_cm2'])<1.e-5
        assert (mix>=0.).all() and (mix<=1.).all()
        mapping.append(dict(**row,j=k,edge=pack(np.stack([a,b],axis=1),'u4'),mix=pack(mix),
                            uv=pack(uv),arc=pack(arcs)))
    return mapping


def actor(key,earlier,current):
    left,right=Skin(earlier,key),Skin(current,key)
    assert left.bones==right.bones and left.parent==right.parent
    for field in ('rest','p','tri','links','weights','info'):
        assert np.array_equal(getattr(left,field),getattr(right,field)),(key,field)
    assert set(left.rate)=={30} and all(np.any(left.test==i)for i in range(len(ACTIONS)))
    seq=[np.where(left.test==i)[0]for i in range(len(ACTIONS))]
    assert np.array_equal(np.concatenate(seq),np.arange(len(left.info)))
    cuts=[dict(start=int(index[0]),frames=len(index))for index in seq]
    old=records(earlier,key,left)
    new=records(current,key,right)
    names,x=slices(earlier,key,left)
    labels,y=slices(current,key,right)
    assert labels==names and x.shape==y.shape,(key,len(labels),len(names))
    for record,values in ((old,x),(new,y)):
        record['bands']=pack(values)
    exact=bool(old['mats']==new['mats'])
    if exact:assert old['bands']==new['bands'] and old['rates']==new['rates']
    # The same source positions, order and weights on both sides.
    result=dict(key=key,p=pack(left.p),tri=pack(left.tri,'u4'),joint=pack(left.links,'u1'),
        weight=pack(np.rint(left.weights*255),'u1'),rest=pack(left.rest),parent=left.parent,
        bones=left.bones,cuts=cuts,labels=loops(left,names),n=left.frames,old=old,new=None if exact else new)
    return result


def emit(key,earlier,current,dest):
    result=actor(key,earlier,current)
    p=dest/'Sections'/(key+'.js')
    p.parent.mkdir(exist_ok=True,parents=True)
    payload=json.dumps(result,separators=(',',':'),allow_nan=False)
    replacement=p.with_suffix('.tmp')
    replacement.write_text('receiveSkin('+payload+');\n')
    replacement.replace(p)
    same=result['new'] is None
    meta=dict(same=same,frames=result['n'],slices=len(result['labels']),bones=len(result['bones']))
    print(key,meta,round(p.stat().st_size/1024/1024,1),'MiB',flush=True)
    return meta


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('current')
    ap.add_argument('keys',nargs='*')
    ap.add_argument('--earlier',default='bands01')
    ap.add_argument('--also',nargs='+',default=[],help='Other candidate runs in order, first matching file wins')
    ap.add_argument('--dest',type=Path,default=PROOF)
    ap.add_argument('--page',action='store_true',help='Rebuild the index around existing data scripts')
    args=ap.parse_args()
    keys=roster()
    selection=args.keys or list(keys)
    path=args.dest/'Sections'/'index.json'
    if args.page:
        info=json.loads(path.read_text())
    else:
        info={}
        for key in selection:
            tag=next(tag for tag in [args.current,*args.also] if (SAVED/tag/(key+'.nsb')).is_file())
            info[key]=dict(keys[key],**emit(key,args.earlier,tag,args.dest))
        path.write_text(json.dumps(info,indent=2,ensure_ascii=False)+'\n')
    for key in info:assert (path.parent/(key+'.js')).is_file()
    file=HERE/'sections.html'
    if file.exists():
        raw=file.read_text()
        raw=raw.replace('/*ACTORS*/',json.dumps(info,ensure_ascii=False))
        raw=raw.replace('/*ACTIONS*/',json.dumps(ACTIONS_UI))
        raw=raw.replace('/*STAGE*/',(HERE/'sections.js').read_text())
        (args.dest/'Sections.html').write_text(raw)
        print(args.dest/'Sections.html')


if __name__=='__main__':main()
