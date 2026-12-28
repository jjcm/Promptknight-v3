"""Publish the matched Sabin camera study with per-frame source evidence."""
import hashlib
import json
from pathlib import Path
import shutil
import sys

import cv2
import numpy as np

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
sys.path.insert(0,str(HERE.parent/'Forge'))
import shotroom as sr
from stage_lines import MOVES,direction

PROOF=ROOT/'Proof'
FOLDER=PROOF/'Studio'/'Framing'
REPORT=PROOF/'Validation'/'Framing.json'
BASE=ROOT/'Saved/QA/Framing'
GROUPS=[('wide68a','Shellseek',8),('wide68d','Starclaw I',6),('wide68e','Starclaw II',6)]
ARMS=['original','fixed','ruled']


def sha(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def stage(src,dst,digest):
    if not dst.exists() or sha(dst)!=digest:
        dst.parent.mkdir(exist_ok=True,parents=True)
        temp=dst.with_suffix('.partial')
        shutil.copyfile(src,temp)
        assert sha(temp)==digest
        temp.replace(dst)


def measure(root,key,label,record,rig):
    file=root/'runs'/key
    clip=file/'clips'/label
    source=file/'films'/(label+'.mp4')
    name=label.split('_v')[0]
    edits=file/('variant/'+label if label!=name else 'cut')
    meta=sr.read(edits/(name+'.json'))
    fact=sr.read(file/'films'/(label+'.json'))
    assert fact['name']==label and fact['action']==name and fact['role']==key
    assert meta['source']==label and meta['film']==record['film']==sha(source)
    assert meta['reader']==record['reader']
    assert rig['aux']['pairs']*2==record['feet']
    width=record['width']
    rate=cv2.VideoCapture(str(source))
    try:
        assert (rate.get(cv2.CAP_PROP_FPS),rate.get(cv2.CAP_PROP_FRAME_COUNT))==(24,124)
    finally:rate.release()
    edge=sr.boundary(source,width)
    with np.load(clip/'det.npz',allow_pickle=False) as d:
        q=sr.observe(d,width,edge)
        assert str(d['reader'])==record['reader'] and str(d['film'])==record['film']
        assert all(q[v]==record[v]for v in ('frames','feet','both','quiet','clipped','edge_frames','near'))
        indices=[i for i,k in enumerate(d['names']) if k.startswith('pad')]
        weak=(np.maximum(d['front_conf'][:,indices],d['side_conf'][:,indices])<.32)
    assert int(weak.sum())==record['both']
    motion=sr.movement(clip,edits,rig,meta,record)
    severity=sr.risk(record,motion)
    assert np.isfinite(severity['penalty'])
    ids=edge[:,0].astype(int)+2*edge[:,1].astype(int)
    data=dict(sha256=record['film'],frame_edges=''.join(str(x)for x in ids),lost=weak.sum(1).tolist(),
              border=record['edge_frames'],weak=record['both'],disagreement=round(record['height_gap'],2),
              timing=motion['cycle_error'],duration=motion['cycle_s'],recorded=motion['source_cm'],edited=motion['cut_cm'],
              issues=severity['issues'],zoom=record['at_limit'])
    return fact,source,data


def collect():
    cast=[]
    all_films=set()
    for index,(study,title,feet) in enumerate(GROUPS):
        folder=BASE/study
        before=BASE/(study+'base')
        stamp=sr.read(folder/'study.json')
        key=stamp['key']
        rig=sr.read(folder/'Binds/Local'/key/'rig.json')
        views=sr.read(folder/'result.json')
        assert set(views)==set(MOVES)
        assert rig['spec']['id']==key and 2*rig['aux']['pairs']==feet
        assert sha(before/'Binds/Local'/key/'rig.json')==sha(folder/'Binds/Local'/key/'rig.json')
        for ref,identity in stamp['refs'].items():
            assert sha(folder/'runs'/key/'ref'/ref)==identity
        group=dict(title=title,feet=feet,rig_sha256=sha(folder/'Binds/Local'/key/'rig.json'),
                   split=views['walk']['original']['width'],moves={},plates=stamp['refs'])
        for action in MOVES:
            versions=views[action]
            assert versions['original']==stamp['entry'][action]
            takes=[]
            facts=[]
            for slot,arm in enumerate(ARMS):
                label=action+['','_v31','_v32'][slot]
                record=versions[arm]
                assert record['reader']==versions['original']['reader']
                assert record['width']==group['split']
                fact,source,row=measure(folder if slot else before,key,label,record,rig)
                assert row['sha256'] not in all_films
                all_films.add(row['sha256'])
                dest=FOLDER/(str(index+1)+'-'+action+'-'+arm+'.mp4')
                stage(source,dest,row['sha256'])
                row['file']=dest.relative_to(PROOF).as_posix()
                takes.append(row)
                facts.append(fact)
            for field in ('role','seed','frames','width','height','loop_pose','steps','action'):
                assert len({v[field]for v in facts})==1,(title,action,field)
            assert [v['ref']for v in facts]==['ref.png','ref.png','ruled.png']
            assert facts[1]['prompt']==facts[2]['prompt']==direction(rig,action)
            group['moves'][action]=dict(seed=facts[0]['seed'],reader=versions['original']['reader'],
                                          instruction=MOVES[action],takes=takes)
        cast.append(group)
        print(title,'verified',len(group['moves'])*len(ARMS),'takes',flush=True)
    assert len(all_films)==len(MOVES)*len(GROUPS)*len(ARMS)
    runs=[v['takes'] for hero in cast for v in hero['moves'].values()]
    totals=[dict(frames=len(lines)*124,border=sum(r['border']for r in lines),
                 weak=sum(r['weak']for r in lines),zoom=sum(r['zoom']for r in lines),
                 flags=sum(bool(r['issues'])for r in lines))for lines in zip(*runs,strict=True)]
    return dict(actors=cast,actions=list(MOVES),modes=ARMS,totals=totals,hz=24,frames=124,clips=len(all_films),
                observations=sum(row['feet'] for row in cast)*len(MOVES)*124)


def build(save=True):
    if save:
        doc=collect()
        REPORT.write_text(json.dumps(doc,indent=2,allow_nan=False)+'\n')
    else:doc=sr.read(REPORT)
    html=(HERE/'framing.html').read_text()
    assert html.count('@@PAYLOAD@@')==1
    page=html.replace('@@PAYLOAD@@',json.dumps(doc,separators=(',',':'),allow_nan=False).replace('<',r'\u003c'))
    (PROOF/'Framing.html').write_text(page)
    print(doc['clips'],'recordings',doc['totals'])


if __name__=='__main__':
    if '--data' in sys.argv:REPORT.write_text(json.dumps(collect(),indent=2,allow_nan=False)+'\n')
    else:build('--quick' not in sys.argv)
