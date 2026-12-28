"""Validate the camera selector and its last pair of retakes with a clean scratch tree."""
from pathlib import Path
import os, json, tempfile
import camera_check as cameras

def check():
    base=dict(action='reload_smg',take='reload_smg',reader='camera-a',front_px=19.1,
              side_px=12.,score=23.,suspect=True)
    cleaner=dict(base,score=22.,front_px=18.,take='reload_smg_v22',suspect=False)
    off=dict(base,front_px=16.,score=13.,take='reload_smg_v21')
    damaged=dict(base,score=17.,front_px=22.)
    choose=lambda x,*others:cameras.choose('sample',[x],list(others))[0]['selected']
    assert choose(base,off,cleaner)==cleaner
    assert choose(base,off)==off
    assert choose(base,damaged)==base
    assert choose(cleaner,dict(cleaner,score=4.))==cleaner
    assert choose(base,dict(cleaner,score=24.))==base
    try:choose(base,dict(cleaner,reader='camera-b'))
    except AssertionError:pass
    else:raise AssertionError('wrong reader')
    pwd=Path.cwd()
    with tempfile.TemporaryDirectory() as folder:
        try:
            os.chdir(folder)
            Path("assets/sample").mkdir(parents=True)
            Path("runs/sample/cues").mkdir(parents=True)
            Path("assets/sample/creature.json").write_text(json.dumps(dict(bind=".")))
            Path("rig.json").write_text(json.dumps(dict(spec=dict(prompt="Pink octopus",rig="radial"))))
            actions=[base,dict(cleaner,action="pistol"),dict(base,action="stop")]
            cues=[]
            for version in (23,24):
                first=cameras.prepare("sample",actions,version)
                assert first==cameras.prepare("sample",actions,version)
                assert len(first)==2
                cues.extend(cameras.read(Path(f)) for f in first)
            assert all(c['loop_pose'] for c in cues)
            assert len(set(c['seed'] for c in cues))==4
            assert len(set(c['prompt'] for c in cues))==4
            assert all('pistol' not in c['name'] for c in cues)
        finally:os.chdir(pwd)
    print('Camera selection, scope, endpoint and retry checks passed')

if __name__=='__main__':check()
