"""Decode the actual cooked rig for cross-engine checks and frame inspection."""
import io,struct,zlib
import numpy as np

def bundle(path,xyz=tuple,*,mesh=None,hammer=None,swing=None,sockets=None,travel=None,portrait=None):
    data=path.read_bytes()
    slots={b"PNS5":4,b"PNS6":8,b"PNS7":10}[data[:4]]
    crawler=slots>4
    f=io.BytesIO(zlib.decompress(data[8:]))
    def unpack(fmt):
        n=struct.calcsize("<"+fmt)
        return struct.unpack("<"+fmt,f.read(n))
    def u():return unpack("I")[0]
    def text():return f.read(u()).decode("utf-8")
    def skip(n):f.seek(n,1)
    key,title,kind,origin=[text() for _ in range(4)]
    size=unpack("3f")
    bones=[(text(),unpack('i')[0],xyz(unpack("3f"))) for _ in range(u())]
    n,i=u(),u()
    if portrait is not None and mesh is None:mesh={}
    if mesh is None:skip(n*56+4*i)
    else:
        surface=f.read(n*56)
        mesh.update(points=np.ndarray((n,3),'<f',surface,0,(56,4)),
                    joints=np.ndarray((n,4),'u1',surface,48,(56,1)),
                    weights=np.ndarray((n,4),'u1',surface,52,(56,1)).astype(float)/255.,
                    triangles=np.frombuffer(f.read(i*4),'<u4').reshape(-1,3))
    if portrait is not None:
        import cv2
        tex=cv2.imdecode(np.frombuffer(f.read(u()),"u1"),cv2.IMREAD_COLOR)
        if tex is None:raise ValueError("No character colour map")
        portrait.update(kind=kind,size=size,surface=dict(v=mesh["points"],f=mesh["triangles"],
                    joints=mesh["joints"],weights=mesh["weights"],
                    n=np.ndarray((n,3),'<f',surface,12,(56,4)),
                    uv=np.ndarray((n,2),'<f',surface,40,(56,4)),tex=np.ascontiguousarray(tex[:,:,::-1])))
        skip(u())
    else:
        for _ in range(2):skip(u())
    skip(12 if crawler else 8)
    for _ in range(u()):
        skip(4)
        skip(u()*12)
    tracks={}
    for _ in range(u()):
        name=text()
        count,seconds,stride,gun,loop=unpack("Iffii")
        skip(8*slots)
        size=len(bones)*8+12+12+8+4
        tracks[name]=(seconds,gun,loop,[f.read(size) for _ in range(count)])
    events={}
    gaze=np.empty((0,3))
    marker=f.read(4)
    drives={}
    if marker in (b'MAL1',b'MAL2'):
        # Read the same interleaved anchor-relative tool data and bone
        # mask as Wardrobe. Body and motive drives follow this channel.
        start=f.tell()-4
        count,reps,samples,scale=unpack('IIIf')
        assert 0<count<=len(bones) and .28<=scale<=2.75 and reps in (1,2) and samples==61
        names={r[0] for r in bones}
        anchor=text()
        assert anchor in names
        mask=[(text(),*unpack("ff")) for _ in range(count)]
        assert len({b for b,*_ in mask})==count
        assert all(b in names and 0<=carry<=1 and 0<=drive<=1 for b,carry,drive in mask)
        stride=(24 if marker==b'MAL2' else 12)+8*(count+1)
        buf=f.read(stride*reps*samples)
        assert len(buf)==stride*reps*samples
        turns=np.ndarray((reps,samples,count+1,4),'<i2',buf,stride-(count+1)*8,(samples*stride,stride,8,2))
        assert np.max(np.abs(np.linalg.norm(turns.astype(float)/32767.,axis=-1)-1.))<.002
        if swing is not None:swing.extend(f.getvalue()[start:f.tell()])
        if hammer is not None:
            import hashlib
            packet=f.getvalue()[start:f.tell()]
            hammer.update(anchor=anchor,scale=scale,mask=mask,reps=reps,samples=samples,
                          performance=hashlib.sha256(packet).hexdigest())
        marker=f.read(4)
    if marker==b'ACT1':
        for _ in range(u()):
            label=text()
            count=u()
            assert count==len(tracks[label][3]) and label not in drives
            drives[label]=np.frombuffer(f.read(count*4),dtype='<u2').reshape(count,2).astype(float)/65535.
            assert np.max(drives[label])>.72 and not drives[label][[0,-1]].any()
        marker=f.read(4)
    if marker==b'JAW1':
        assert crawler and (len(bones)==40 if slots==10 else len(bones) in (22,28,34))
        for i,s in enumerate("RL"):
            assert bones[len(bones)-4+i*3][0]=='claw'+s
            x,y,z,r=unpack("4f")
            assert np.isfinite([x,y,z,r]).all() and .1<r<=24.
            if sockets is not None:sockets[s]=(x,y,z,r)
        marker=f.read(4)
    if marker==b'MOV1':
        # New skins carry the three travel performances inside the packet.
        # Mirror ReadTravel before decoding the optional expression channel.
        start=f.tell()-4
        j,samples=unpack('II')
        assert 0<j<=len(bones) and samples==61
        names=[text() for _ in range(j)]
        assert names[0]==bones[0][0] and len(set(names))==j and set(names)<={b[0] for b in bones}
        frame=3+4*j
        buf=f.read(3*samples*frame*2)
        values=np.frombuffer(buf,dtype='<i2').astype(float).reshape(3,samples,frame)/32767.
        turns=values[:,:,3:].reshape(3,samples,j,4)
        assert np.linalg.norm(values[:,:,:3],axis=-1).max()<=.501
        assert abs(np.linalg.norm(turns,axis=-1)-1.).max()<.002 and turns[:,:,:,3].min()>=.77
        if travel is not None:
            import hashlib
            raw=f.getvalue()[start:f.tell()]
            travel.update(names=names,samples=samples,sha256=hashlib.sha256(raw).hexdigest(),size=len(raw))
        marker=f.read(4)
    if marker:
        assert marker in (b'EYE1',b'EYE2')
        if portrait is None:skip(14)
        else:portrait["profile"]=np.asarray(unpack("6B2f"))
        frames=u()
        assert frames<=2400
        if portrait is None:
            skip(2*(16+49*(14+25*14)))
        else:
            eyes=portrait["eyes"]=[]
            for _ in range(2):
                width,*forward=unpack("4f")
                edges=np.frombuffer(f.read(49*8),dtype="<f4").reshape(49,2)
                tone=np.frombuffer(f.read(49*6),dtype="u1").reshape(49,2,3)
                pts=np.frombuffer(f.read(49*25*12),dtype="<f4").reshape(49,25,3)
                index=np.frombuffer(f.read(49*25),dtype="u1").reshape(49,25)
                weight=np.frombuffer(f.read(49*25),dtype="u1").reshape(49,25)
                eyes.append(dict(width=width,forward=forward,lid=pts,tb=edges,tone=tone,
                                 joints=index,weights=weight.astype(float)/255.))
        gaze=np.frombuffer(f.read(frames*6),dtype='<i2').reshape(frames,3).astype(float)/32767.
        if marker==b'EYE2':
            seen=set()
            count=u()
            assert 0<count<=len(tracks)
            for _ in range(count):
                keyname=text()
                samples=u()
                assert keyname not in seen and len(tracks[keyname][3])==samples
                seen.add(keyname)
                events[keyname]=np.frombuffer(f.read(samples*2),dtype='<u2').astype(float)/65535.
                assert len(events[keyname])==samples
        assert not f.read()
    return key,n,bones,tracks,events,gaze,drives

