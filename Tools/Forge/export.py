"""Export only completed motion edits. Diagnostic mode is explicit, never used by the forge."""
from pathlib import Path
import argparse,hashlib,json
import numpy as np
import pose,review,pack
from timing import Motion

def load_clip(a,folder,key):
    d=json.loads((folder/(key+'.json')).read_text())
    data=dict(np.load(folder/(key+'.npz'),allow_pickle=False))
    frames=d.pop('frames')
    assert data['positions'].shape==(frames,len(a.names),3)
    poses=[review.get(a,data,i) for i in range(frames)]
    return Motion(a,d.pop('name'),poses,d.pop('length'),d.pop('loop'),d,d.pop('stride'),d.pop('weapon'))

def convert(role,folder,out,debug=False,glb=False,cache=False,keys=None,*,private=False):
    cfg=json.loads((Path('assets')/role/'creature.json').read_text())
    a=pose.Actor(cfg['bind'])
    base=Path('runs')/role/folder
    movie={}
    if keys is None:keys=sorted(j.stem for j in base.glob('*.json'))
    for key in keys:movie[key]=load_clip(a,base,key)
    clips=pack.rehearsal(a) if debug else {}
    clips.update({k:v.as_track() for k,v in movie.items()})
    for k,c in movie.items():
        clips[k]["origin"]=dict(filmSHA256=c.meta["film"],take=c.meta["source"],readerSHA256=c.meta["reader"])
    if not debug:
        from provenance import verify
        capture=verify(role,folder,True)
        import facial_sources
        face=facial_sources.verify(role,capture,folder)
        if face:capture['face']=face
    assert 'idle' in clips
    swing=b''
    performance=None
    if not debug and (Path('runs')/role/'hammer.json').is_file():
        import hammer_review
        swing,performance=hammer_review.selected(role,private=private)
        capture['mallet']=performance
    travel=b''
    extra=None
    take=Path('Stunts')/(role+'.pnv')
    if not debug and take.is_file():
        import stunts
        extra=json.loads(take.with_suffix('.json').read_bytes())
        travel=take.read_bytes()
        if (extra.get('role')!=role or set(extra.get('takes',{}))!=set(stunts.TAKES) or
            not travel.startswith(b'MOV1') or extra.get('sha256')!=hashlib.sha256(travel).hexdigest()):
            raise ValueError('Travel capture belongs to a different actor')
        capture['travel']=extra
    bones=pack.bundle(a.folder,out,clips,glb,cache,role,swing=swing,swing_record=performance,travel=travel)
    if extra:
        import zlib
        raw=zlib.decompress((out/(role+'.pns')).read_bytes()[8:])
        if not raw.endswith(travel) and not (travel+b'EYE1' in raw or travel+b'EYE2' in raw):
            raise ValueError('Travel capture was not packed')
        (out/(role+'.travel.json')).write_text(json.dumps(extra,indent=2,allow_nan=False)+'\n')
    if performance:
        review_record=json.loads((Path('runs')/role/'hammer.json').read_bytes())
        review_record['selected']=performance
        (out/(role+'.mallet.json')).write_text(json.dumps(review_record,indent=2,allow_nan=False)+'\n')
        hammer_review.packed(role,out,private=private)
    sources={key:dict(take=c.meta['source'],digest=c.meta['film'],frames=len(c.poses),length=round(c.duration,4),stride=round(c.stride,3))
             for key,c in movie.items()}
    path=out/(role+'.pns')
    if not debug:
        capture['bundle_sha256']=hashlib.file_digest(path.open('rb'),'sha256').hexdigest()
        (out/(role+'.sources.json')).write_text(json.dumps(capture,indent=2))
    (out/(role+'.json')).write_text(json.dumps(dict(id=role,title=a.spec['name'],form=a.kind,bones=bones,
           fallback=sorted(set(clips)-set(movie)),tracks=sources,mallet=performance,travel=extra,bytes=path.stat().st_size,
           sha256=hashlib.file_digest(path.open('rb'),'sha256').hexdigest()),indent=2))
    return movie
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('roles',nargs='+')
    p.add_argument('--debug',action='store_true')
    p.add_argument('--private-trial',action='store_true')
    p.add_argument('--glb',action='store_true')
    p.add_argument('--cache',action='store_true')
    p.add_argument('--folder',default='cut')
    p.add_argument('--out',type=Path,default=Path('Export'))
    args=p.parse_args()
    for key in args.roles:convert(key,args.folder,args.out,args.debug,args.glb,args.cache,private=args.private_trial)
