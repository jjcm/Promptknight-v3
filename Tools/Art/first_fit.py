"""Publish measurements of the sculpt selection replay.

Use only immutable mesh receipts. Distinct sculpt IDs, repeat attempts and
actual CPU time are different quantities. Keep them separate. Reruns do not
include generating motion or renting a GPU.
"""
from pathlib import Path
import argparse
import json
import hashlib
import re
import shutil

ROOT=Path(__file__).resolve().parents[2]
DATA=ROOT/'Proof/Validation/Timing'
QA=ROOT/'Saved/QA'


def read(p):return json.loads(p.read_bytes())
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()


def brief(src,tag):
    record=read(src)
    sidecar=src.parent/'studies'/tag/src.stem
    assert re.fullmatch(r'p[a-f0-9]{32}',src.stem) and record['actor']==src.stem
    assert read(sidecar/'result.json')==record
    if record.get('reason')=='Archived candidate unavailable':
        return dict(unavailable=True)
    assert 'rejected' not in record and record['revision']>=56
    binding=read(sidecar/'binding.json')
    assert binding['id']==src.stem and binding['verified'] and binding['generator']=='TRELLIS.2'
    assert record['mesh']==binding['mesh_sha256'] and record['bind']==binding['bind_sha256']
    assert record['portrait']==sha(sidecar/'preview.png')
    audit=read(sidecar/'Binds'/'Local'/src.stem/'fitcheck.json')
    assert audit['accepted'] and len(audit['tests'])==record['checked']==8
    assert max(t['crack_cm'] for t in audit['tests'])==record['crack_cm'] and record['crack_cm']<1.
    assert max(t['p99'] for t in audit['tests'])==record['strain_p99'] and record['strain_p99']<3.25
    actions=record['calls']
    assert actions[-1]['attempt']==record['chosen']==binding['attempt']
    sculpts={}
    for x in actions:
        pair=x['index'],x['seed']
        if x['attempt'] in sculpts:assert sculpts[x['attempt']]==pair
        else:sculpts[x['attempt']]=pair
    times=record['archived_mesh_seconds']
    info=dict(calls=actions,sculpts=len(sculpts),unique=list(sculpts),elapsed=record['elapsed'],
              bind=record['bind'],mesh=record['mesh'],portrait=record['portrait'],
              checked=record['checked'],strain=round(record['strain_p99'],4),
              gap=round(record['crack_cm'],6),handles=len(audit.get('sockets_cm') or []))
    if len(times)==record['archived_sculpts']:
        assert all(t>0. for t in times)
        info['sculptS']=[times[i]for i in sculpts]
        info['totalS']=round(sum(info['sculptS']),4)
    return info


def publish(candidate,baseline):
    for tag in (candidate,baseline):assert re.fullmatch('[a-z0-9]{1,32}',tag)
    works=[]
    revision=None
    for src in sorted((QA/candidate).glob('*.json')):
        actor=read(src)
        assert actor['order']=='candidate' and actor['rig'] in ('crawler','radial')
        if revision is None:revision=actor['revision']
        assert revision==actor['revision']
        current=brief(src,candidate)
        slug=re.sub('[^a-z0-9]','',actor['title'].lower())
        portrait=DATA/'Fits'/(slug+'.png')
        portrait.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src.parent/'studies'/candidate/src.stem/'preview.png',portrait)
        row=dict(title=actor['title'],rig=actor['rig'],image=portrait.relative_to(DATA.parents[1]).as_posix(),
                 sample=src.stem,selected=current,receipt=sha(src))
        if actor['rig']=='crawler':
            previous=QA/baseline/src.name
            control=brief(previous,baseline)
            old=read(previous)
            assert old['order']=='control'
            row.update(control=control,controlReceipt=sha(previous))
            if not control.get('unavailable'):
                assert old['revision']==revision and old['archived_mesh_seconds']==actor['archived_mesh_seconds']
                row['same']=all(control[k]==current[k] for k in ('mesh','bind','portrait'))
                if 'totalS' in current:
                    row['skippedS']=round(control['totalS']-current['totalS'],4)
        works.append(row)
    works.sort(key=lambda x:(-x['selected']['handles'],x['rig'],x['title']))
    assert len(works)==7 and sum(t['selected']['checked'] for t in works)==56
    hero=works[0]
    assert hero['selected']['handles']==2 and hero['same'] and hero['skippedS']>0.
    assert len({t['sample']for t in works})==7
    result=dict(revision=revision,rows=works,hero=hero['sample'],method=(
        'Sabin CPU-only replays of archived, hash-verified TRELLIS.2 meshes. Both orders use the same fit checks. '
        'Sculpt seconds are the original elapsed mesh-stage intervals for distinct attempts. '
        'The comparison excludes binding, queue, camera, training and transfer. '
        'Only the crawler branch changed order. Radial rigs retain a preference for complete natural arms.'))
    (DATA/'Fits.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
    print('First fit',revision,len(works),'actors',hero['title'],hero['skippedS'],'seconds of archived sculpts avoided')
    return result


def payload():
    report=read(DATA/'Fits.json')
    assert len(report['rows'])==7
    for row in report['rows']:
        assert row['selected']['checked']==8
        assert sha(DATA.parents[1]/row['image'])==row['selected']['portrait']
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('candidate')
    p.add_argument('control')
    args=p.parse_args()
    publish(args.candidate,args.control)
    payload()
