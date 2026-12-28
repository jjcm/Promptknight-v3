"""Compare the locked-camera study, reshoot weak actions and re-export a private skin."""
import argparse
import fcntl
import os
from pathlib import Path
import re
import shutil

import camera_check as review
import direct
import framing_study as studio
import footage
from courier import read,save,WORK
from produce import Production,REVISION


def stage(study,folder,record):
    key=record['key']
    origin=WORK/key
    info=read(origin/'state.json')
    before=read(study/'result.json')
    if (info['stage']!='ready' or info['tracked']!=37 or
            footage.digest(origin/'Export'/(key+'.pns'))!=info['result']):
        raise ValueError('Expected a complete original job')
    analysis=dict(backend=REVISION,study=study.name,key=key,source=info['result'],
                  manifest=footage.digest(study/'study.json'),result=footage.digest(study/'result.json'))
    if folder.exists():
        if read(folder/'camera-source.json')!=analysis:raise ValueError('Choose a fresh reshoot')
        return
    if any(p.is_symlink() for p in origin.rglob('*')):
        raise ValueError('Expected self-contained camera sources')
    root=Path('runs')/key
    for k,v in before.items():
        if (k not in direct.ACTIONS or record['entry'][k]!=v['original'] or
                v['original']['film']!=footage.digest(origin/root/'films'/(k+'.mp4'))):
            raise ValueError('The original footage changed')
    # The deformation solve writes refined influences back to surface.npz.
    # Match the immutable pre-film receipt, geometry and saved anchors.
    import numpy as np
    surface=Path('Binds/Local')/key/'surface.npz'
    if read(origin/'binding.json')['bind_sha256']!=record['files'][str(surface)]:
        raise ValueError("Wrong capture mesh")
    with (np.load(origin/surface) as finished, np.load(study/surface) as filmed,
          np.load(origin/surface.with_name("anchors.npz")) as saved):
        if set(finished)!=set(filmed):raise ValueError("Different vertex format")
        for k in filmed:
            old=saved if k in ('weights','joints') else finished
            if not np.array_equal(filmed[k],old[k]):raise ValueError(("Different capture input",k))
    for k,h in record['files'].items():
        if footage.digest(study/k)!=h or ('/cues/' not in k and k!=str(surface) and footage.digest(origin/k)!=h):
            raise ValueError('Different camera, reader or model')
    for ref,h in record['refs'].items():
        if footage.digest(study/root/'ref'/ref)!=h:raise ValueError('Study reference changed')
    if footage.digest(origin/root/'ref/ref.png')!=record['refs']['ref.png']:
        raise ValueError('Different reference image')
    pending=folder.with_name('.'+folder.name+'-'+str(os.getpid()))
    folder.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
    try:
        shutil.copytree(origin,pending,ignore=shutil.ignore_patterns('*.log','*.lock'))
        shutil.copy2(study/surface,pending/surface)
        if footage.digest(pending/surface)!=record['files'][str(surface)]:raise ValueError("Copy did not verify")
        history=pending/'Original'
        history.mkdir()
        for k in ['state.json','timeline.json','Export',root/'decision.json',root/'selected.json',root/'coverage.json']:
            src=pending/k
            if src.exists():src.rename(history/src.name)
        shutil.copy2(study/root/'ref/ruled.png',pending/root/'ref/ruled.png')
        for label in record['tests']:
            for k in ['clips/'+label,'variant/'+label,'cues/'+label+'.json','films/'+label+'.mp4','films/'+label+'.json']:
                src=study/root/k
                if src.is_symlink() or (pending/root/k).exists():raise ValueError('Ambiguous study take')
                dst=pending/root/k
                dst.parent.mkdir(exist_ok=True)
                if src.is_dir():shutil.copytree(src,dst)
                else:shutil.copy2(src,dst)
        save(pending/'camera-source.json',analysis)
        pending.rename(folder)
    finally:
        if pending.exists():shutil.rmtree(pending)


def finish(name,target):
    if not re.fullmatch('[a-z0-9_]{3,32}',target):raise ValueError('Choose a reshoot label')
    study=studio.protected(name)
    record=read(study/'study.json')
    key=studio.courier.validate(dict(id=record['key']))
    folder=studio.HOME/'studies/reshoots'/target
    stage(study,folder,record)
    if folder.resolve()!=folder or folder.is_symlink():raise ValueError('Expected a private folder')
    os.chdir(folder)
    task=Production(read(Path('request.json')))
    old=read(Path('Original/state.json'))
    task.name,task.kind=old['title'],old['rig']
    if task.key!=key or task.kind!='crawler':raise ValueError('Mismatched source')
    task.summary.update(films=old['films']+len(record['tests']),tracked=old['tracked'],
                        title=task.name,rig=task.kind,comparison=name)
    root=task.runfolder
    todo=root/'decision.json'
    if not todo.exists():
        task.update("track","Checking the new camera positions",.91)
        baseline=review.inspect(key)
        save(root/'coverage.json',baseline)
        versions=[review.evaluate(Path('.'),key,k)for k in record['tests']]
        decision=review.choose(key,baseline,versions)
        save(Path("comparison.json"),decision)
        print("Initial choices",[(v['selected']['take'],v['selected']['suspect'])for v in decision if v['changed']],flush=True)
        if any(v['selected']['suspect'] for v in decision):
            print("Waiting for the studio",flush=True)
            with (WORK/"production.lock").open('a') as guard,task.camera_stage():
                fcntl.flock(guard,fcntl.LOCK_EX)
                for attempt,batch in enumerate(((21,),(22,),(23,24)),1):
                    weak=[v['selected'] for v in decision if v['selected']['suspect']]
                    if not weak:break
                    paths=[c for n in batch for c in review.prepare(key,weak,n)]
                    orders=Path('correction-'+str(attempt)+'.list')
                    orders.write_text(''.join(k+'\n'for k in paths))
                    print('Retaking',paths,flush=True)
                    task.corrections(orders,attempt)
                    versions.extend(review.evaluate(Path('.'),key,Path(c).stem)for c in paths)
                    decision=review.choose(key,baseline,versions)
                    save(Path('recheck-'+str(attempt)+'.json'),decision)
        remaining=[v['action']for v in decision if v['selected']['suspect']]
        if remaining:raise ValueError(('Unresolved camera checks',remaining))
        save(todo,decision)
    choices=read(todo)
    for item in choices:
        name=item['selected']['take']
        if name not in record['tests']:continue
        ref=read(study/root/'cues'/(name+'.json'))['ref']
        identity=record['refs'][ref]
        if footage.digest(root/'ref'/ref)!=identity:raise ValueError("Mismatched study background")
        if item['selected']['framing'].setdefault('reference',identity)!=identity:
            raise ValueError("Different capture receipt")
    save(todo,choices)
    review.publish(key,choices)
    final=review.inspect(key)
    for row,item in zip(final,choices,strict=True):
        assert row['film']==item['selected']['film'] and not row['suspect']
        if item['changed']:assert item['selected']['score']<item['original']['score']
    save(root/'selected.json',final)
    task.summary['films']=old['films']+sum(len(v['candidates'])for v in choices)
    task.summary['retakes']=task.summary['films']-old['films']-len(record['tests'])
    task.finish()
    print('Updated',[(v['action'],v['selected']['take']) for v in choices if v['changed']])
    print('Verified',key,read(Path('state.json'))['result'],flush=True)


if __name__=='__main__':
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('name')
    p.add_argument('target')
    finish(**vars(p.parse_args()))
