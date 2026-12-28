"""Prepare one temporary trial from a recorded local production for round.py."""
from pathlib import Path
import argparse
import json
import hashlib
import re
import shutil

ROOT=Path(__file__).resolve().parents[2]
QA=ROOT/'Saved/QA'

def prepare(alias,source,name):
    if not all(re.fullmatch('[a-z0-9_]{1,24}',word) for word in (alias,source,name)):
        raise ValueError('Expected a catalogue alias and two sandbox names')
    if alias=='spikecap':
        # Replay the measured fal trial on the existing guest sculpt.
        proof=json.loads((ROOT/'Proof/Validation/Timing/SpikeCap/Motion.json').read_text())
        key=proof['actor']
        request=json.loads((QA/'Live/boba/request.json').read_text())
        assert key==request['id'] and re.fullmatch('p[0-9a-f]{32}',key)
        metrics=proof['selected']['trial']
        assert proof['count']==42 and metrics['tracks']==51
        package=QA/source/'Skins'/(key+'.pns')
        assert hashlib.sha256(package.read_bytes()).hexdigest()==metrics['bundle']
        folder=QA/name
        folder.mkdir(exist_ok=False)
        skins=folder/'Skins'
        skins.mkdir()
        shutil.copyfile(package,skins/package.name)
        shutil.copyfile(QA/'Live/boba'/(key+'.png'),skins/(key+'.png'))
        study=dict(title=proof['title'],cache=name,rig='hover',prompt=request['prompt'],
                   bundle=metrics['bundle'],catalogue='boba',source=source,skin=key)
        (folder/'study.json').write_text(json.dumps(study,indent=2,ensure_ascii=False)+'\n')
        print(key,proof['title'])
        return
    entry=ROOT/'Proof/Validation/Live'/alias
    request=json.loads((entry/'request.json').read_text())
    key=json.loads((entry/'catalog.json').read_text())['source']
    assert request['id']==key and re.fullmatch('p[0-9a-f]{32}',key)
    manifest=json.loads((QA/source/'Skins'/(key+'.json')).read_text())
    assert manifest['id']==key and set(manifest['travel']['takes'])=={'skid','clamber','steer'}
    bundle=QA/source/'Skins'/(key+'.pns')
    assert bundle.stat().st_size==manifest['bytes']
    assert hashlib.sha256(bundle.read_bytes()).hexdigest()==manifest['sha256']
    # Use a fresh profile for each round so a won match cannot influence another trial.
    folder=QA/name
    folder.mkdir(exist_ok=False)
    skins=folder/'Skins'
    skins.mkdir()
    shutil.copyfile(bundle,skins/bundle.name)
    shutil.copyfile(entry/'portrait.png',skins/(key+'.png'))
    study=dict(title=manifest['title'],cache=name,rig=request['rig'],prompt=request['prompt'],
               bundle=manifest['sha256'],catalogue=alias,source=source,skin=key)
    (folder/'study.json').write_text(json.dumps(study,indent=2,ensure_ascii=False)+'\n')
    print(key,manifest['title'])

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('alias')
    parser.add_argument('source')
    parser.add_argument('name')
    args=parser.parse_args()
    prepare(args.alias,args.source,args.name)
