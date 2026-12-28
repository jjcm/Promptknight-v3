"""Synthetic camera, soft body, eye, cut and skeleton regression checks."""
from pathlib import Path
from types import SimpleNamespace
import cv2
import json
import numpy as np
import tempfile
import portrait_act,human_read,mouth_read,mouth_surface,pinna_fit,palpebral,recovery
import ocular,pose,expression_bake,influences


def painting(opened=False,rest=False):
    photo=np.full((380,480,3),[61,92,146],'u1')
    for cx in [178,302]:
        cv2.ellipse(photo,(cx,116),(33,16 if not opened else 1),0,0,360,
                    (203,205,210) if not opened else (8,14,17),-1)
        if not opened:
            cv2.circle(photo,(cx,116),13,(16,23,31),-1)
            cv2.circle(photo,(cx-4,112),4,(252,253,254),-1)
    cv2.ellipse(photo,(240,179),(19,6),0,12,168,(30,48,71),3)
    cv2.line(photo,(240,154),(247,174),(82,113,156),7)
    cv2.ellipse(photo,(240,223),(72 if opened else 60,22 if opened else 3),
                0,0,360,(15,9,19),-1)
    if rest or opened:
        cv2.ellipse(photo,(240,214 if opened else 220),(52,6),
                    0,0,360,(182,183,190),-1)
        if rest:
            cv2.ellipse(photo,(240,229),(57,3),0,0,360,(9,11,15),-1)
    return photo

def camera():
    f=dict(name='mandible',box=[180.,204.,300.,239.])
    eye=np.array([[145.,100.,211.,132.],[269.,100.,335.,132.]])
    obj=SimpleNamespace(image=painting(),features=[f],tag='human',eyes=eye,
         anchors=(eye[:,:2]+eye[:,2:])*.5,axes=np.eye(3),dim=[480,380],
         step=.061,mid=np.zeros(3))
    obj.project=lambda v:np.asarray(v)/obj.step+[240.,190.,0.]
    obj.unproject=lambda v:(np.asarray(v)-[240.,190.,0.])*obj.step
    return obj

def perform():
    doc=camera()
    box=doc.features[0]['box']
    assert mouth_read.line(np.zeros_like(doc.image),box) is None
    assert mouth_read.line(doc.image,[1,3,12,11]) is None
    seam=mouth_read.line(doc.image,box)
    assert len(seam)==121 and np.median(abs(seam[:,1]-223.))<2.
    assert not human_read.Stage(doc,doc.features[0],seam).bared
    doc.image=painting(rest=True)
    assert human_read.Stage(doc,doc.features[0],seam).bared
    doc.image=painting()
    quiet=[doc.image]*124
    assert not human_read.measure(doc,quiet)[1]
    shot=portrait_act.Shot(doc,quiet[:24]+[painting(True)]*72+quiet[:28])
    read=shot.info['smile']
    values=shot.curves['smile']
    assert read['wide']>55 and read['teeth']['visible']>57 and read['closure_frames']>58,read
    assert values.shape==(124,6) and np.isfinite(values).all()
    assert values[60,0]>.145 and values[60,4]>.97 and values[0].max()==0
    for loop in (False,True):
        take=dict(poses=[None]*141,length=2.6,loop=loop)
        edits=portrait_act.clock({'smile_cheer':values},'cheer',take)
        mapped=portrait_act.evaluate(values,edits,take['length'],loop)
        assert np.all(np.diff(edits)>0) and edits[0]<24 and edits[-1]>=96
        assert mapped.max()>.95 and mapped[0].max()==0 and mapped[-1].max()<.07
        actor=SimpleNamespace(_smiles=(doc,{'win':{'smile':mapped}}))
        clips={'win':take}
        body=np.linspace(0.,.28,len(mapped))
        mask=expression_bake.lids(actor,{'win':body},clips)['win']
        np.testing.assert_allclose(mask,np.maximum(body,mapped[:,4]))
        assert expression_bake.lids(actor,{}, {})=={}

def shell():
    # A tessellated, curved mask whose lip crosses triangles and a UV
    # seam. Two rendered points can represent the same point in space.
    cam=camera()
    y,x=np.mgrid[-141.:149.:61j,-125.:125.:57j]
    p=np.stack([x+240.,y+223.,31.-x*x*.00127-y*y*.0007],2).reshape(-1,3)
    xyz=cam.unproject(p).astype('f')
    j=np.arange(len(p)).reshape(x.shape)
    faces=np.stack([j[:-1,:-1],j[:-1,1:],j[1:,:-1],j[1:,1:]],2).reshape(-1,4)
    tri=faces[:,[0,2,1,2,3,1]].reshape(-1,3)
    remap=tri.ravel()
    v=xyz[remap]
    n=len(v)
    a=object.__new__(pose.Actor)
    a.p=np.array([[0.,-6.,-6.],[0.,0.,-4.],[0.,0.,-1.]])
    a.parent=np.array([-1,0,1]);a.names=['root','head','mandible']
    a.index={k:i for i,k in enumerate(a.names)}
    a.m=dict(v=v,n=np.tile([0.,0.,1.],(n,1)),tan=np.tile([1.,0.,0.,1.],(n,1)),
            f=np.arange(n,dtype='i').reshape(-1,3),uv=p[remap,:2]/[480,380],
            tex=cam.image[:,:,::-1].copy(),joints=np.tile([1,0,0,0],(n,1)),
            weights=np.tile([1.,0.,0.,0.],(n,1)),bind_vital=np.full(n,255))
    base=pose.Pose(a)
    q=mouth_surface.Mouth(a,cam)
    q.bind()
    q.rig()
    a.m=q.mesh
    assert len(q.trace)>26
    assert (influences.quantize(a).sum(1)==255).all()
    assert (influences.face(a)[:,0]).all()
    for open_value in [0.,.15,.39,0.]:
        q.set_pose(base,open_value,.085,0.,.26*open_value,.48*open_value)
        v=a.deform(base)['v']
        assert np.isfinite(v).all()
        top,bottom=v[q.lips].transpose(1,0,2)
        d=np.linalg.norm(top-bottom,axis=1)
        assert d[0]<1.e-5 and d[-1]<1.e-5
        if open_value:assert d.max()>2.8*open_value
        else:assert d.max()<1.e-5
    assert not np.shares_memory(v,a.m['v'])

def ear():
    f=dict(joints=[[0.,0.,0.],[0.,-1.,0.],[0.,-3.,0.]],tip=[0.,-4.,0.],
           axis=np.array([0.,0.,1.]),center=[0.,0.,0.])
    m=dict(v=np.stack([np.zeros(40),np.linspace(0.,-4.,40),np.zeros(40)],1))
    signals=np.array([[0.,0.,0.],[0.,1.1,.776],[0.,2.394,-.364]])
    xy,t=pinna_fit.driver(f,m,signals,np.eye(3),1)
    np.testing.assert_allclose(xy[0],m['v'][:,:2],atol=1.e-6)
    np.testing.assert_allclose(xy[:,0],0.,atol=1.e-6)
    wt=pinna_fit.weights(t)
    np.testing.assert_allclose(wt.sum(1),1.,atol=1.e-7)
    assert (wt>=0.).all() and np.max((wt>0.).sum(1))<=4
    assert xy[2,-1,1]>-2.4 and xy[1,-1,0]>.63

def amber(intensity):
    # A warm cheek can be brighter than shaded sclera. The lower margin
    # has little luminance contrast while the red pigment ends sharply.
    img=np.full((300,552,3),[194,132,106],dtype='u1')
    boxes=np.array([[92.,104.,256.,192.],[296.,104.,460.,192.]])
    t=np.linspace(0.,1.,200)
    for i,box in enumerate(boxes):
        c,w,s=palpebral.image_band(box,i)
        coeff=np.array([-.027,-.033,.71,.214,.034,.012,.036])
        xyz=palpebral.margins(coeff,t)*w*[s,1.,1.]+c[[0,1,1]]
        upper=xyz[:,[0,1]]
        lower=xyz[:,[0,2]]
        cv2.fillPoly(img,[np.rint(np.vstack((upper,lower[::-1]))).astype('i')],
                     (intensity+4,intensity,intensity-3))
        cv2.circle(img,tuple(np.rint(c+[0.,-7.]).astype('i')),16,(61,41,24),-1)
        cv2.polylines(img,[np.rint(upper).astype('i')],False,(42,29,19),6,cv2.LINE_AA)
    return cv2.GaussianBlur(img,(0,0),2.45),boxes

def material_choice():
    import subprocess
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder)
        job=SimpleNamespace(bind=root/'bind',gpu=lambda x:None,update=lambda *a:None)
        calls=[]
        def run(*cmd,**kwargs):
            if cmd[2].name=='findeyes.py':calls.append(cmd[3].name)
            else:
                calls.append((cmd[3],cmd[-1]))
                if cmd[-1]=='Ink' and cmd[3]=='verify':
                    raise subprocess.CalledProcessError(1,['camera'])
        P=SimpleNamespace(PY='py',IDEA='idea',HERE=root,run=run)
        assert recovery.photograph(P,job,'ref',root,'Ink')=='Contour'
        assert calls==[item for style in ('Ink','Contour') for item in
                       [('prepare',style),'Calibration',('apply',style),'Portrait',('verify',style)]]
        assert (root/'ink-rejected.json').is_file()
        assert not (job.bind/'surface.npz').exists()
        calls.clear()
        P.run=lambda *args,**kw:(_ for _ in ()).throw(ValueError('Unresolved eyes'))
        try:recovery.photograph(P,job,'ref',root,'Ink')
        except ValueError:pass
        else:raise AssertionError('Released a failed calibration')

def torn_shell():
    import contextlib
    with tempfile.TemporaryDirectory() as folder,contextlib.chdir(folder):
        key="p"+"b"*32
        home=Path("Expressions")/key
        job=SimpleNamespace(kind="hover",key=key,bind=Path("Binds/Local")/key,runfolder=Path("runs")/key)
        for p in [home,job.bind,job.runfolder/'ref']:p.mkdir(parents=True)
        rig=dict(spec=dict(rig='hover'),names=['pelvis','chest','head'])
        cover=dict(stitch=dict(open_edges=4562,remaining=2123,affected=[1670,1350,875]))
        boxes=dict(type='creature',eyes=[[128,134,395,367],[605,134,872,367]])
        failure=dict(enabled=False,reason='open depth, open depth, width, open depth')
        assert recovery.torn_eyes(cover,rig,boxes,failure)
        assert not recovery.torn_eyes(cover,rig,dict(boxes,type='robot'),failure)
        assert not recovery.torn_eyes(cover,rig,dict(boxes,eyes=[]),failure)
        assert not recovery.torn_eyes(cover,rig,dict(boxes,eyes=[None,None]),failure)
        assert not recovery.torn_eyes(cover,rig,boxes,dict(failure,enabled=True))
        assert not recovery.torn_eyes({},rig,boxes,failure)
        assert not recovery.torn_eyes(cover,rig,boxes,dict(enabled=False,reason='open depth'))
        recovery.save(job.bind/'rig.json',rig)
        recovery.save(job.bind/'undercoat.json',cover)
        recovery.save(home/'boxes.json',boxes)
        recovery.save(home/'socket.json',failure)
        recovery.save(Path("binding.json"),dict(attempt=0,id=key,verified=True))
        try:recovery.attempt(None,job,home)
        except recovery.Resculpt:pass
        else:raise AssertionError("Missed a torn shell over a visible eye pair")
        recovery.retire(job)
        assert recovery.rejected(job)=={0}
        assert (Path("PortraitRetries/0")/home/'socket.json').is_file()
        assert not Path('binding.json').exists()

def second_sculpt():
    import contextlib
    from unittest.mock import patch
    with tempfile.TemporaryDirectory() as folder,contextlib.chdir(folder):
        key="p"+"a"*32
        home=Path("Expressions")/key
        stage=Path("Restoration")
        job=SimpleNamespace(kind="biped",key=key,bind=Path("Binds/Local")/key,runfolder=Path("runs")/key)
        for p in [home,stage/'Calibration',job.bind,job.runfolder/'ref']:p.mkdir(parents=True)
        recovery.save(home/'boxes.json',dict(type="human",eyes=[]))
        recovery.save(home/'socket.json',dict(enabled=False))
        recovery.save(stage/'done.json',dict(verified=False))
        calibration=stage/'Calibration/boxes.json'
        recovery.save(home/'boxes.json',dict(type="human",eyes=[[200,250,360,360],[640,250,800,360]]))
        # The contour pass can fail before a calibration has been produced.
        # A low-contrast detected pair must not suppress a new candidate.
        recovery.save(home/'socket.json',dict(enabled=False,reason='no contrast, '*4))
        assert recovery.missing(stage,home)
        recovery.save(calibration,dict(type='hidden',eyes=[]))
        assert not recovery.missing(stage,home)
        calibration.unlink()
        recovery.save(home/'socket.json',dict(enabled=False,reason='no contrast'))
        assert not recovery.missing(stage,home)
        recovery.save(home/'socket.json',dict(enabled=True))
        assert not recovery.missing(stage,home)
        recovery.save(home/'socket.json',dict(enabled=False,reason='depth, depth'))
        assert recovery.missing(stage,home)
        recovery.save(calibration,dict(type='hidden',eyes=[]))
        assert not recovery.missing(stage,home)
        recovery.save(calibration,dict(type='human',eyes=[[355,487,462,556],[543,484,648,550]]))
        assert recovery.missing(stage,home)
        try:recovery.attempt(None,job,home)
        except recovery.Resculpt:pass
        else:raise AssertionError("Lost visible human eyes")
        raw=b'private source'
        (job.bind/'surface.npz').write_bytes(raw)
        record=dict(attempt=1,id=key,verified=True)
        recovery.save(Path("binding.json"),record)
        for p in [Path('tracking.json'),job.runfolder/'films',Path('working.json'),Path('fitting.pnf')]:
            p.touch()
            assert not recovery.editable(job,home)
            recovery.attempt(None,job,home)
            p.unlink()
        # Simulate losing power after the first file has already moved.
        rename=Path.rename
        def stop(src,dest):
            if src==home:raise InterruptedError()
            return rename(src,dest)
        with patch.object(Path,'rename',stop):
            try:recovery.retire(job)
            except InterruptedError:pass
            else:raise AssertionError("Expected an interrupted job")
        assert not stage.exists() and home.exists()
        recovery.resume_archive(job)
        root=Path("PortraitRetries/1")
        assert (root/stage/'done.json').is_file() and (root/home/'socket.json').is_file()
        assert (root/job.bind/'surface.npz').read_bytes()==raw
        assert recovery.rejected(job)=={1}
        assert not Path("binding.json").exists() and not job.bind.exists()
        recovery.resume_archive(job)
        assert recovery.rejected(job)=={1}

def eyes():
    spec={'spec':{'rig':'biped'},'names':['root','head']}
    hit={'stitch':{'affected':[0,13]}}
    human=dict(type='human')
    assert recovery.eligible(hit,human,spec)
    assert not recovery.eligible(hit,dict(type='creature'),spec)
    assert not recovery.eligible({},human,spec)
    params=np.array([0.,.1,1.,.35,.06,.046,.1])
    x,a,b=palpebral.margins(params,np.linspace(0.,1.,66)).T
    assert (b>=a).all() and np.max(b-a)>.34 and np.min(np.diff(x))>0
    y,x=np.mgrid[-.5:.5:63j,-.18:.18:22j][::-1]
    raw=.37-.75*x*x-.954*y*y
    top=palpebral.cornea(np.stack([x,y],2),raw)
    assert np.max(abs(top-raw))<.04 and np.median(top-raw)>0.
    image,pair=amber(124)
    assert palpebral.search(image,pair,33) is None
    lines,scores=palpebral.fit(image,pair,33)
    assert np.min(scores)>.37 and np.shape(lines)==(2,33,3)
    assert palpebral.fit(np.full_like(image,137),pair,33) is None
    with tempfile.TemporaryDirectory() as root:
        f=Path(root)
        t=np.zeros((51,3));t[22]=[1.,.124,-.13]
        np.save(f/'performance.npy',t)
        (f/'socket.json').write_text(json.dumps({'gaze_range':[.088,.079]}))
        pupil=ocular.performance(f)
        assert pupil[22,0]==1. and .057<pupil[22,1]<.088 and -.079<pupil[22,2]<-.045
        np.testing.assert_equal(t,np.load(f/'performance.npy'))

def test_iris_color():
    import iris
    x=np.linspace(32.,288.,49)
    y=np.sqrt(np.clip(1.-((x-160.)/128.)**2,0.,1.))*104.
    band=np.stack([x,160.-y,160.+y],axis=1)
    def eye(color):
        img=np.full((320,320,3),(163,61,28),'u1')
        cv2.ellipse(img,(160,160),(128,104),0,0,360,(230,237,241),-1)
        cv2.circle(img,(172,158),81,(14,26,52),-1)
        cv2.circle(img,(172,158),74,color,-1)
        cv2.circle(img,(172,158),43,(11,13,15),-1)
        cv2.circle(img,(152,141),10,(241,255,255),-1)
        return iris.sample(img,band)
    teal=eye((19,197,214))
    gold=eye((223,156,23))
    assert teal and gold and abs(teal['radius']-.317)<.029
    assert not eye((77,81,93))
    profile=np.zeros(8)
    assert not iris.apply(profile,[gold,teal]) and not profile.any()
    assert not iris.apply(profile,[None,teal])
    assert iris.apply(profile,[teal,teal])
    assert profile[0]<36. and profile[1]>168. and profile[2]>188.
    assert .481<profile[7]<.615


def test_arms():
    from webbing import collar
    rig=SimpleNamespace(size=[230,226,100],aux={})
    points=np.array([[23.,11.,35.],[25.,0.,4.],[-19.,105.,39.],[-36.,0.,26.]])
    assert not collar(rig,points).any()
    rig.aux['sightline']=dict(offset=[.1,.072,-.197])
    np.testing.assert_allclose(collar(rig,points),[1.,0.,0.,0.])


if __name__=='__main__':
    test_iris_color()
    test_arms()
    cv2.setNumThreads(1)
    perform()
    shell()
    ear()
    eyes()
    second_sculpt()
    torn_shell()
    material_choice()
    print('Face rig passed. Crease, welded edges, critical weights, smile clock, ears, lid fit, recovery and gaze.')
