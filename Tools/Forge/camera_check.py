"""Check front and profile separately after tracking on Sabin.

Detect sustained changes of camera scale, which can otherwise be hidden by
a low-confidence camera getting almost no influence in the least squares fit.
Preserve every capture and its receipt when choosing a better take.
"""
import argparse,json,hashlib,os,re,shutil,subprocess,sys
from pathlib import Path
import numpy as np
from dailies import read,digest,overlay
import direct,shotroom,stage_lines

HERE=Path(__file__).resolve().parent

def save(path,data):
    temp=path.with_suffix('.tmp')
    temp.write_text(json.dumps(data,indent=2)+'\n')
    temp.replace(path)

def evaluate(cast,actor,label):
    path=cast/'runs'/actor
    files=path/'films'
    folder=path/'clips'/label
    fit=read(folder/'fit.json')
    film=read(files/(label+'.json'))
    action=label.partition('_v')[0]
    assert film['role']==fit['role']==actor and film['action']==fit['action']==action
    assert fit['film']==digest(files/(label+'.mp4'))
    cfg=read(cast/'assets'/actor/'creature.json')
    rig=read(cast/cfg['bind']/'rig.json')
    stage=path/'variant'/label if '_v' in label else path/'cut'
    meta=read(stage/(action+'.json'))
    assert meta['film']==fit['film'] and meta['reader']==fit['reader'] and meta['source']==label
    tracking=overlay(cfg,rig,folder,fit)
    front,side=tracking['median_residual']
    # The residual is reported at full 1024x576 source resolution, before
    # confidence weighting. Also check the calibrated fit in 1280x720 space.
    d=fit['error']
    error=np.mean([v['weighted'] for v in d.values() if isinstance(v,dict) and 'weighted' in v])
    with np.load(folder/'det.npz') as detections:
        trust=np.array([np.median(detections[v+'_conf'],axis=1) for v in ('front','side')])
    lost=float(np.mean(np.min(trust,axis=0)<.16))
    score=.61*max(front,side)+.19*(front+side)+error*.68+lost*33
    suspect=max(front,side)>19 or error>12 or lost>.38
    extra={}
    if stage_lines.paired(rig,action):
        # A good reprojection alone can hide cropped legs. Use the source
        # frames and the solved pads before the gait editor plants them.
        check=shotroom.check(cast,actor,label)
        if check['film']!=fit['film'] or check['reader']!=fit['reader']:
            raise ValueError("Mismatched take or tracker")
        flow=shotroom.movement(folder,stage,rig,meta,check)
        framing=shotroom.risk(check,flow)
        score+=framing['penalty']
        suspect=suspect or framing['issues']
        if film['ref'] not in ('ref.png','ruled.png'):raise ValueError("Unexpected gait reference")
        framing['reference']=digest(path/'ref'/film['ref'])
        extra['framing']=framing
    return dict(take=label,action=action,film=fit['film'],reader=fit['reader'],seed=film['seed'],
                front_px=front,side_px=side,weighted=round(error,4),low_confidence=round(lost,4),
                score=round(score,4),suspect=bool(suspect),**extra)

def inspect(actor):
    return [evaluate(Path('.'),actor,n) for n in direct.ACTIONS]

def prepare(actor,review,version):
    assert 0<version<100
    cfg=read(Path('assets')/actor/'creature.json')
    obj=read(Path(cfg['bind'])/'rig.json')
    jobs=[]
    for take in review:
        if not take['suspect']:continue
        cue=direct.cue(actor,obj,take['action'],version)
        if cue['ref']=='ruled.png':stage_lines.ensure_plate(Path('runs')/actor/'ref',cfg)
        # Keep anatomy-specific endpoint requests in direct.cue, even on
        # braking shots. Other moving shots can also use the opening pose.
        cue['loop_pose'] |= take['action'] not in ('down','fall','glide','stop')
        path=Path('runs')/actor/'cues'/(cue['name']+'.json')
        if path.exists():assert read(path)==cue
        else:save(path,cue)
        jobs.append(str(path))
    return jobs

def choose(actor,baseline,alternates):
    # Select only a material improvement and use the same per-skin reader.
    result=[]
    for old in baseline:
        options=[new for new in alternates if new['action']==old['action']]
        assert all(new['reader']==old['reader'] for new in options)
        # Prefer a clean take to a slightly cheaper fit with persistent
        # occlusion in one view. Never trade a green take for another take.
        # Marginal changes are useful if they clear the camera warning.
        eligible=[r for r in options if r['score']<old['score']*(.84 if r['suspect'] else 1.) and
                  max(r['front_px'],r['side_px'])<max(19.001,old['front_px'],old['side_px'])]
        best=min(eligible,key=lambda r:(r['suspect'],r['score']),default=old)
        accept=old['suspect'] and best is not old
        result.append(dict(action=old['action'],original=old,candidates=options,
                           selected=(best if accept else old),changed=bool(accept)))
    return result

def publish(actor,decision,alternate=Path('.')):
    # Save original poses as well as the source movies. A partially completed
    # remaster can be repeated since each write has an independent staging path.
    path=Path('runs')/actor
    other=alternate/'runs'/actor
    staged=[]
    for item in decision:
        if not item['changed']:continue
        selected=item['selected']
        name=selected['take']
        action=item['action']
        if read(other/'cues'/(name+'.json'))['ref']=='ruled.png':
            # Compare against the actual capture plate. A study made
            # with a different stage renderer still has its own receipt.
            plate=path/'ref/ruled.png'
            if not plate.exists():stage_lines.ensure_plate(path/'ref',read(Path('assets')/actor/'creature.json'))
            expected=selected['framing'].get('reference')
            if not expected or digest(other/'ref/ruled.png')!=expected or digest(plate)!=expected:
                raise ValueError("Recovery uses a different subject or stage")
        assert name.partition('_v')[0]==action in direct.ACTIONS and '_v' in name
        archive=path/'originals'/item['original']['film']
        if not (archive/'receipt.json').exists():
            for sub in ['films','cues','clips','cut']:(archive/sub).mkdir(parents=True,exist_ok=True)
            for src in [(path/'films'/(action+'.mp4')),(path/'films'/(action+'.json')),(path/'cues'/(action+'.json'))]:
                shutil.copyfile(src,archive/src.relative_to(path))
            shutil.copytree(path/'clips'/action,archive/'clips'/action,dirs_exist_ok=True)
            for c in (path/'cut').glob('*.json'):
                if read(c)['source']==action:
                    for src in (c,c.with_suffix('.npz')):shutil.copyfile(src,archive/'cut'/src.name)
            assert digest(archive/'films'/(action+'.mp4'))==item['original']['film']
            save(archive/'receipt.json',item)
        assert digest(other/'films'/(name+'.mp4'))==selected['film']
        for folder in ['films','cues']:
            rec=read(other/folder/(name+'.json'))
            assert rec['role']==actor and rec['action']==action and rec['name']==name
            rec['name']=action
            rec['capture_label']=name
            save(path/folder/(action+'.json'),rec)
        movie=path/'films'/(action+'.mp4')
        tmp=movie.with_suffix('.in')
        shutil.copyfile(other/'films'/(name+'.mp4'),tmp)
        tmp.replace(movie)
        if os.environ.get('NIGHT_IMPORTED_PLATES'):
            # A winning take changes the label, which changes the canonical
            # cue hash. Keep the unedited provider receipt for the alternate.
            book=Path(os.environ["NIGHT_IMPORTED_PLATES"])
            known=read(book)
            source=other/'cues'/(name+'.json')
            cue=path/'cues'/(action+'.json')
            base=known[str(source)]
            if base['cue']!=digest(source) or base['movie']!=digest(movie):
                raise ValueError('Unverified camera replacement')
            replaced={**base,'cue':digest(cue),'selected':name}
            save(movie.with_suffix('.json'),{**read(cue),'imported':replaced})
            save(book,{**known,str(cue):replaced})
        target=path/'clips'/action
        for f in (other/'clips'/name).iterdir():
            if not f.is_file():continue
            tmp=target/(f.name+'.in')
            shutil.copyfile(f,tmp)
            tmp.replace(target/f.name)
        aligned=read(target/'fit.json')
        assert aligned['film']==selected['film'] and aligned['reader']==selected['reader']
        aligned['capture_label']=name
        aligned['take']=action
        save(target/'fit.json',aligned)
        staged.append(action)
    if staged:
        subprocess.run([sys.executable,HERE/'cut.py',actor,'--force','--actions',*staged],check=True)
    return staged

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('actor')
    ap.add_argument('--plan',type=Path)
    ap.add_argument('--version',type=int,default=21)
    ap.add_argument('--refine',type=Path,help='List only remaining bad angles after comparing earlier takes')
    ap.add_argument('--pair',action='store_true',help='Film two alternate directions in one pass for persistent problems')
    ap.add_argument('--alternate',type=Path,default=Path('.'))
    ap.add_argument('--versions',nargs='+',type=int)
    ap.add_argument('--apply',action='store_true')
    args=ap.parse_args()
    actor=args.actor
    assert re.fullmatch('[a-z0-9_]{1,40}',actor)
    root=Path('runs')/actor
    initial=root/'coverage.json'
    if args.plan or not initial.exists():
        base=inspect(actor)
        save(initial,base)
    else:base=read(initial)
    risky=[r['action'] for r in base if r['suspect']]
    print(actor,'flagged',len(risky),*risky,flush=True)
    if args.plan:
        jobs=prepare(actor,base,args.version)
        args.plan.write_text(''.join(s+'\n' for s in jobs))
    if args.versions or args.apply or args.refine:
        more=[]
        for r in risky:
            for n in args.versions or [args.version]:
                take=r+'_v'+str(n)
                if (args.alternate/'runs'/actor/'clips'/take/'fit.json').exists():
                    more.append(evaluate(args.alternate,actor,take))
        decisions=choose(actor,base,more)
        for d in decisions:
            if d['original']['suspect']:
                print(d['action'],d['original']['score'],'->',d['selected']['take'],d['selected']['score'],flush=True)
        if args.refine:
            assert args.versions and args.version>max(args.versions) and not args.apply
            for d in decisions:
                assert not d['original']['suspect'] or d['candidates'], 'Incomplete first pass'
            selected=[d['selected'] for d in decisions]
            jobs=prepare(actor,selected,args.version)
            if args.pair:
                jobs.extend(prepare(actor,selected,args.version+1))
            args.refine.write_text(''.join(s+'\n' for s in jobs))
        if args.apply:
            todo=root/'decision.json'
            save(todo,decisions)
            publish(actor,decisions,args.alternate)
            current=inspect(actor)
            assert all(a['film']==b['selected']['film'] for a,b in zip(current,decisions))
            save(root/'selected.json',current)
        else:save(root/'review.json',decisions)
if __name__=='__main__':main()
