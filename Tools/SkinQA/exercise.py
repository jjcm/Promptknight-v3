"""Sweep one verified private skin with the installed Unreal editor. No build."""
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE=Path(__file__).resolve().parent
PROJECT=HERE.parents[1]
SAVED=PROJECT/'Saved'
sys.path.insert(0,str(HERE))
sys.path.insert(0,str(HERE.parent/'Art'))
import check_travel
import report
import study
from production_checkpoint import digest,write


def cache_options(cache):
    return ['-NoSaveConfig','-NoUserSettings','-DDC=(Local)','-DDC-NoDefaultGraph',
            '-DDC-ForceMemoryCache','-LocalDataCachePath='+str(cache/'DerivedDataCache')]


def cache_env(cache):
    env=dict(os.environ)
    env['UE-LocalDataCachePath']=str(cache/'DerivedDataCache')
    return env


def exercise(root,item,suffix):
    if not __debug__:raise ValueError('Enable check_travel assertions')
    run=study.slot(item,suffix)
    review=report.measure(root,item,suffix,include_travel=False)
    if review['status']!='ready':raise ValueError('Only a verified complete study may be played')
    folder=root/'cases'/run
    actor=study.request(item)['id']
    state=report.read(folder/'state.json')
    package=folder/'Export'/(actor+'.pns')
    base=study.private(root/'Unreal')
    (SAVED/'QA').mkdir(exist_ok=True,parents=True)
    with (base/'editor.lock').open('a') as guard, tempfile.TemporaryDirectory(prefix='skinlab_',dir=SAVED/'QA') as tmp:
        fcntl.flock(guard,fcntl.LOCK_EX)
        cache=Path(tmp)
        tag=cache.name
        dest=study.private(base/tag)
        # Use the same request receipt layout read by check_travel on private
        # prompts. Both the local request and bundle digest were just checked.
        request=study.private(cache/actor)
        write(request/'status.json',dict(state,id=actor))
        (request/'result.pns').symlink_to(package)
        local=study.private(cache/'Skins')/(actor+'.pns')
        shutil.copyfile(package,local)
        if digest(local)!=state['result']:raise ValueError('Copy differs from study')
        command=[PROJECT/'Tools/ue.sh','exercise','-nullrhi','-NightCheck','-NightStunts',*cache_options(cache),
                 '-NightSweepHz','-NightAllVertices','-NightRequireTakes','-NightCache='+tag,
                 '-NightCast='+actor,'-NightOut='+tag,'-abslog='+str(SAVED/(tag+'.log'))]
        print('Unreal check',run,'output',dest,flush=True)
        try:
            with (dest/'process.log').open('wb') as log:
                subprocess.run(command,cwd=PROJECT,env=cache_env(cache),stdin=subprocess.DEVNULL,stdout=log,
                               stderr=subprocess.STDOUT,check=True)
            data=check_travel.analyze(tag,request)
            data['run']=run
            data['tag']=tag
            write(dest/'checks.json',data)
            write(root/(run+'.travel.json'),data)
            if data['failures']:raise ValueError('Unreal reported invalid movement')
            return {k:data[k] for k in ('run','frames','surface_samples','contact')}
        finally:
            for ext in ('.log','.csv','-grippers.csv'):
                path=SAVED/(tag+ext)
                if path.is_file():shutil.move(path,dest/path.name)


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('name',choices=tuple(study.cases()))
    parser.add_argument('--suffix',default='')
    args=parser.parse_args()
    root=study.private(args.root.resolve(strict=True))
    data=exercise(root,study.cases()[args.name],args.suffix)
    print(json.dumps(data,indent=2))


if __name__=='__main__':main()
