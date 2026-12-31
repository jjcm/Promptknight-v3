"""Exercise a signed Windows update with the archived launcher in a disposable Wine prefix."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

from check import MOUNT_CHECK, SETUP, digest, player_command, require

RUN = SETUP + MOUNT_CHECK + r"""
import zipfile
install=drive/'Extracted Game/PromptKnight'
old,new=sys.argv[1:]
root=r'C:\Extracted Game\PromptKnight\Game'
key=hashlib.sha256(root.encode()).hexdigest()
cache=drive/'users/nonroot/AppData/Local/PromptKnight/Updates'/key
cache.mkdir(parents=True,exist_ok=False)
payload=drive/'TestInputs'
shutil.copytree('/fixtures',payload)
record=json.loads((payload/'delta.pkd.json').read_bytes())['release']
os.environ.update(PK_TEST_FROM=old,PK_TEST_BEFORE=root,PK_TEST_WINE_INSTALL='1',
                  PK_TEST_DELTA=r'C:\TestInputs\delta.pkd')

def run_test(name):
    args=['wine',r'C:\TestInputs\verify.exe','-test.run','^'+name+'$','-test.v','-test.timeout=3m']
    # Unreal can inherit the test process's output handles. Waiting for an
    # EOF on a pipe can hide the entire lifetime of the restarted game.
    log=Path(name+'.log')
    with log.open('wb') as stream:
        p=subprocess.run(args,timeout=205,stdout=stream,stderr=subprocess.STDOUT)
    text=log.read_text(errors='replace')
    print(text[:800],flush=True)
    if p.returncode!=0 or '--- PASS: '+name not in text:
        raise RuntimeError(name+' failed')

def file_hash(stream):
    value=hashlib.sha256()
    for block in iter(lambda:stream.read(2<<20),b''):
        value.update(block)
    return value.digest()

# Only Game/ is swapped. Preserve the exact outer launcher from the old ZIP
# even when the fresh installer now carries an Authenticode signature.
launcher=install/'PromptKnight.exe'
with launcher.open('rb') as stream:
    original_launcher=file_hash(stream)

try:
    # First fail a launch on a second copy and verify the original tree.
    run_test('TestStagedRollback')
    target=cache/(record['sha256']+'.pkd')
    shutil.copyfile(payload/'delta.pkd',target)
    shutil.copyfile(payload/'delta.pkd.json',cache/'ready.json')
    began=time.monotonic()
    # The child launcher waits for this simulated parent. It then launches
    # the actual Shipping game, which must acknowledge its first lobby frame.
    run_test('TestWindowsExitHandshake')
    paks=install/'Game/PromptsNight/Content/Paks'
    seen=set()
    while time.monotonic()-began<145:
        seen.update(open_game_files(paks))
        if any(cache.glob('failed-*')):
            raise RuntimeError('The new client failed to acknowledge the lobby')
        if not (cache/'ready.json').exists() and not target.exists() and seen:
            break
        time.sleep(.4)
    else:
        print('State',[(p.name,p.stat().st_size) for p in install.iterdir()],flush=True)
        print('Pending',[(p.name.split('-')[0],p.stat().st_size) for p in cache.iterdir()],flush=True)
        raise RuntimeError('The launcher did not finish the update')
    acknowledged=time.monotonic()
    seconds=round(acknowledged-began,2)
    if (install/'Game/Version.txt').read_text().strip()!=new:
        raise RuntimeError('Wrong installed version')
    if (install/'Game.previous').exists() or any(install.glob('.PromptKnight-*')):
        raise RuntimeError('Unclean swap')
    if not {'PromptsNight-Windows.'+ext for ext in ('pak','ucas','utoc')} <= seen:
        raise RuntimeError('Missing Windows containers '+str(sorted(seen)))
    with zipfile.ZipFile('/expected.zip') as archive:
        entries={str(f.relative_to(install.parent)):f for f in install.rglob('*') if f.is_file()}
        if set(entries)!=set(archive.namelist()):
            raise RuntimeError('Different file list '+str(set(entries)^set(archive.namelist())))
        with launcher.open('rb') as stream:
            if file_hash(stream)!=original_launcher:
                raise RuntimeError('Update changed the outer launcher')
        for path,f in entries.items():
            if path=='PromptKnight/PromptKnight.exe':
                continue
            with f.open('rb') as a,archive.open(path) as b:
                if file_hash(a)!=file_hash(b):
                    raise RuntimeError('Different bytes for '+path)
    # The archived launcher exits after the receipt. Check the actual
    # game again after both payload verification and ten seconds of play.
    time.sleep(max(0,10-(time.monotonic()-acknowledged)))
    profiles=[drive/'users/nonroot/AppData/Local/PromptsNight',Path('Saved')]
    check_survival(open_game_files(paks),profiles,Path('.'))
    result=dict(previous=old,version=new,bytes=record['bytes'],timingSeconds=seconds,
                platform='Windows x86_64',runtime='Wine with DXVK',nativeWindows=False,
                fixture='Signed staged patch in an offline cache',files=len(entries),
                restoredAfterFailedLaunch=True,archivedLauncher=True,launcherUnchanged=True,parentExit=True,
                reachedLobby=True,displayMode=True,liveAfterTenSeconds=True,verifiedBytes=True,loaded=sorted(seen))
    print(json.dumps(result),flush=True)
finally:
    subprocess.run(['wineserver','-k'],check=False)
"""


def main(args):
    os.umask(0o077)
    sidecar=args.patch.with_suffix('.pkd.json')
    meta=json.loads(sidecar.read_bytes())['release']
    old,new=meta['from'],meta['to']
    require(meta['platform']=='windows' and all(re.fullmatch(r'\d+\.\d+\.\d+',v) for v in [old,new]),
            'Expected a Windows release manifest')
    require(meta['sha256']==digest(args.patch),'Update digest mismatch')
    def archive(v):
        path=args.archives/f'PromptKnight-{v}-Windows-x86_64.zip'
        require(digest(path)==path.with_suffix('.zip.sha256').read_text().split()[0],'Archive digest mismatch')
        return path
    before,after=archive(old),archive(new)
    with tempfile.TemporaryDirectory(dir=args.archives,prefix='update-') as scratch:
        work=Path(scratch)
        qa=work/'player'
        qa.mkdir()
        fixtures=work/'fixtures'
        fixtures.mkdir()
        for path,name in [(args.verifier,'verify.exe'),(args.patch,'delta.pkd'),(sidecar,'delta.pkd.json')]:
            shutil.copyfile(path,fixtures/name)
        with zipfile.ZipFile(before) as bundle:
            for name in bundle.namelist():
                require((name=='PromptKnight/PromptKnight.exe' or name.startswith('PromptKnight/Game/'))
                        and '..' not in Path(name).parts and '\\' not in name and ':' not in name,'Unsafe ZIP member')
            bundle.extractall(work/'before')
        extra=[(after,'/expected.zip','ro'),(fixtures,'/fixtures','ro')]
        cmd=player_command(work/'before',qa,args.dxvk,RUN,old,new,extra=extra)
        result=subprocess.run(cmd,timeout=480)
        if result.returncode:
            raise SystemExit('Windows update test failed')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('archives',type=Path)
    cli.add_argument('patch',type=Path)
    cli.add_argument('verifier',type=Path)
    cli.add_argument('--dxvk',type=Path,default=Path.home()/'.local/share/Steam/steamapps/common/Proton Hotfix/files/lib/wine/dxvk/x86_64-windows')
    main(cli.parse_args())
