"""Capture an optional, local TRELLIS.2 colour plate before simplification.

Only the verified biped job needs this. Its dense master and sparse volume
come from the same mesh and stay beside one another on Sabin. The installed
worker, the shared modelling scripts and old jobs are never edited. The
compatibility path still replays a seed if this optional pass isn't available.
"""
from pathlib import Path
import hashlib, json, time


def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def stage(folder,worker,sculpt):
    # Select the extended script only in this job's own worker. Both extra
    # inputs are part of Sabin's normal verified staging manifest.
    source=worker.read_text()
    code=sculpt.read_text()
    select='SCULPT="sculpt.py"'
    mark='    print("Source", count, "faces", mesh.voxel_size)'
    saved='args.master/(label+".pt"))'
    if (source.count(select)!=1 or code.count(mark)!=1 or code.count(saved)!=1 or
        code.index(saved)>code.index(mark) or '    mesh.simplify(' not in code.split(mark)[1]):
        return {}
    addition='''    if args.master:
        from material_plate import capture
        capture(mesh, args.master/(label+".pt"), Path("source.png"))
'''
    local=code.replace(mark,addition+mark)
    launch=source.replace(select,'SCULPT="keep_material.py"')
    compile(local,'keep_material.py','exec')
    compile(launch,'worker.py','exec')
    (folder/'keep_material.py').write_text(local)
    (folder/'material_plate.py').write_bytes(Path(__file__).read_bytes())
    (folder/'worker.py').write_text(launch)
    return {name:sha(folder/name) for name in ('keep_material.py','material_plate.py')}


def store(mesh,master,photo,out,deviation):
    import numpy as np
    xyz=mesh.coords.detach().cpu().numpy()
    ink=mesh.attrs.detach().cpu().float().numpy()
    layout=[mesh.layout[k] for k in ('base_color','roughness','metallic','alpha')]
    columns=[i for s in layout for i in range(*s.indices(6))]
    origin=np.asarray(mesh.origin.tolist(),dtype=np.float64)
    spacing=float(mesh.voxel_size)
    if (not np.isfinite(ink).all() or xyz.ndim!=2 or xyz.shape[1]!=3 or len(xyz)<1 or
        not np.issubdtype(xyz.dtype,np.integer) or np.min(xyz)<0 or np.max(xyz)>=4096 or
        ink.shape!=(len(xyz),6) or sorted(columns)!=list(range(6)) or
        origin.shape!=(3,) or not np.isfinite(origin).all() or not 0<spacing<1):
        raise ValueError('Unexpected TRELLIS.2 material volume')
    # Quantize in blocks. Converting a 12M x 6 field with a column stack and
    # several full-size temporaries can exceed a gigabyte of peak CPU memory.
    values=np.empty_like(ink,dtype='u1')
    for i in range(0,len(ink),196608):
        b=ink[i:i+196608,:][:,columns]
        np.rint(b*255.,out=b)
        np.clip(b,0.,255.,out=b)
        values[i:i+len(b)]=b
    tmp=out.with_suffix('.partial')
    with tmp.open('xb') as stream:
        np.savez(stream,master=sha(master),concept=sha(photo),coords=xyz.astype('u2'),
                 values=values,voxel=spacing,origin=origin,deviation=deviation)
    tmp.replace(out)
    return len(xyz)


def capture(mesh,master,photo):
    import numpy as np
    started=time.monotonic()
    # A sidecar failure must not discard a valid sculpt. A consumer accepts
    # a sidecar only when the atomic receipt, master, field and concept agree.
    try:
        out=master.with_suffix('.pbr.npz')
        count=store(mesh,master,photo,out,np.zeros(5))
        record=dict(method='source_volume',master=sha(master),concept=sha(photo),
                    field=sha(out),cells=count,bytes=out.stat().st_size,
                    seconds=round(time.monotonic()-started,3))
        receipt=out.with_suffix('.json')
        tmp=receipt.with_suffix('.writing')
        with tmp.open('x') as f:json.dump(record,f,sort_keys=True)
        tmp.replace(receipt)
        print('Original volume',record['cells'],record['seconds'],'seconds',flush=True)
    except (OSError,TypeError,KeyError,RuntimeError,ValueError,AttributeError) as exc:
        print('Volume unavailable. Using verified replay if necessary.',type(exc).__name__,flush=True)


def lookup(master,photo):
    field=master.with_suffix('.pbr.npz')
    receipt=field.with_suffix('.json')
    try:
        m=json.loads(receipt.read_bytes())
        if (m['method']=='source_volume' and m['master']==sha(master) and m['concept']==sha(photo) and
            m['bytes']==field.stat().st_size and m['field']==sha(field) and m['cells']>0):
            return field
    except (OSError,KeyError,TypeError,ValueError):pass
    return None
