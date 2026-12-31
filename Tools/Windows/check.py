"""Produce the Windows ZIP from the staged Win64 runtime and verify its exact extracted bytes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import check_linux as common
from check_linux import require, check_member, version_in, CONTENT, PAKS

BOOT = Path('PromptsNight.exe')
GAME = Path('PromptsNight/Binaries/Win64/PromptsNight-Win64-Shipping.exe')
REDIST = Path('Engine/Extras/Redist/en-us/vc_redist.x64.exe')
NATIVE = 'PromptsNight-Windows'
DRIVE = '/home/nonroot/.local/share/wineprefixes/prefix/drive_c'
IMAGE = 'promptknight/ue-autosdk:5.9-72777b0'
FLAGS = ['-stdout','-NoCore','-NoCrashReports','-NoSound','-NoSplash','-unattended']


def digest(path):
    h=hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda:stream.read(2<<20),b''):
            h.update(block)
    return h.hexdigest()


def pe(path):
    with path.open('rb') as stream:
        header=stream.read(64)
        require(header[:2]==b'MZ' and len(header)==64, f'Bad Windows header in {path.name}')
        stream.seek(struct.unpack_from('<I',header,60)[0])
        require(stream.read(6)==b'PE\x00\x00\x64\x86',f'Expected Win64 AMD64 program in {path.name}')


def container(jobs,mounts):
    command=['sudo','-n','docker'] if os.environ.get('PK_DOCKER_SUDO')=='1' else ['docker']
    command+=['run','--rm','--init','--network','none','--cap-drop=ALL','--security-opt=no-new-privileges',
              '--shm-size=768m','--memory=15g','--cpus='+str(jobs),'-e','WINEDEBUG=-all']
    for source,target,mode in mounts:
        host=source.resolve(strict=True)
        require(',' not in str(host),'Comma in mount path')
        command+=['--mount',f'type=bind,source={host},target={target}'+(',readonly' if mode=='ro' else '')]
    return command


def read_paks(stage,engine,audit):
    cmd=container(4,[(engine,DRIVE+'/UnrealEngine','ro'),(stage,DRIVE+'/stage','ro'),(audit,DRIVE+'/audit','rw')])
    commands=[]
    p='C:/stage/PromptsNight/Content/Paks/PromptsNight-Windows'
    for name,options in [('pak',[p+'.pak','-List']),('utoc',[p+'.utoc','-List']),
            ('config',[p+'.pak','-Extract','C:/audit/config','-Filter=PromptsNight/Config/DefaultGame.ini'])]:
        commands.append('wine C:/UnrealEngine/Engine/Binaries/Win64/UnrealPak.exe '+' '.join(options+FLAGS)+' > '+name+'.log 2>&1')
    subprocess.run(cmd+[IMAGE,'xvfb-run','-a','bash','-ec','cd '+DRIVE+'/audit\n'+'\n'.join(commands)],check=True,timeout=210)


def audit_assets(project,audit):
    expected={'pak':{common.CA_BUNDLE},'utoc':{'Engine/Content/Maps/Entry.umap'}}
    for lib in ('Global','PromptsNight'):
        expected['utoc'].add(str(CONTENT/f'ShaderArchive-{lib}-PCD3D_SM5-PCD3D_SM5.ushaderbytecode'))
    for path in (project/'Content').rglob('*'):
        if not path.is_file() or path.name.startswith('.'):
            continue
        item=path.relative_to(project/'Content')
        if path.suffix=='.uasset':
            expected['utoc'].add(str(CONTENT/item))
        elif item.parts[0] in ('Ink','Type','Wardrobe','Archipelago'):
            expected['pak'].add(str(CONTENT/item))
    counts={}
    for kind,required in expected.items():
        log=(audit/(kind+'.log')).read_text(encoding='utf-8-sig')
        names={s.removeprefix('../../../') for s in re.findall(r'"([^"\n]+)" offset:',log)}
        for name in names:
            check_member(name)
        missing=required-names
        require(not missing,f'{kind} missing {len(missing)} required assets: {sorted(missing)[:8]}')
        counts[kind]=len(names)
    require(version_in(audit/'config/PromptsNight/Config/DefaultGame.ini')==version_in(project/'Config/DefaultGame.ini'),
            'Wrong version in cooked Windows game')
    return counts


def archive_files(project,stage,development=False):
    files={}
    seen=set()
    for row in (stage/'Manifest_NonUFSFiles_Win64.txt').read_text(encoding='utf-8-sig').splitlines():
        name=row.split('\t',1)[0].replace('\\','/')
        path=Path(name)
        if name=='UECommandLine.txt':
            continue
        check_member(name)
        require(path.as_posix()==name and ':' not in name and name.casefold() not in seen and
                (path.parts[0] in ('Engine','PromptsNight') or name in ('NOTICES.txt','PromptsNight.exe')),
                f'Unexpected staged game file {name}')
        require(path.suffix.lower() in ('.exe','.dll','.json','.ini','.cur','.txt','.bin','.bmp','.png','.tiff'),
                f'Unexpected Windows extension {name}')
        files[path]=stage/path
        seen.add(name.casefold())
    main=GAME.with_name('PromptsNight.exe') if development else GAME
    require({main,BOOT,REDIST,Path('NOTICES.txt')}<=files.keys(),'Expected Win64 game executable, bootstrap, VC runtime and notices')
    require({p for p in files if p.suffix.lower()=='.exe'} <= {BOOT,main,REDIST,REDIST.with_name('vc_redist.arm64.exe')},
            'Unexpected runtime executable')
    for name in ('global.ucas','global.utoc',NATIVE+'.pak',NATIVE+'.utoc',NATIVE+'.ucas'):
        item=PAKS/name
        files[item]=stage/item
    for path,source in files.items():
        require(source.is_file() and not source.is_symlink() and source.stat().st_size>0 and
                source.resolve().is_relative_to(stage.resolve()),f'Bad staged file {path}')
    pe(files[main])
    pe(files[BOOT])
    for item in ['Splash/Splash.bmp','Credits/Type.txt']+[f'Pointers/{c}{s}' for c in ('Arrow','Press','Ready')
                                                           for s in ('.png','@2x.png','.tiff')]:
        key=CONTENT/item
        require(key in files and files[key].read_bytes()==(project/'Content'/item).read_bytes(),
                f'Outdated or missing file {item}')
    return files


def signed_programs(files, launcher, signed):
    """Match sealed programs against the exact local cook before packaging or launching."""
    from Windows import authenticode
    replacements = {}
    for rel, source in [(BOOT, files[BOOT]), (GAME, files[GAME]), (None, launcher)]:
        name = rel.name if rel else authenticode.LAUNCHER
        path = signed/name
        require(path.is_file() and not path.is_symlink(), f'Missing signed program {name}')
        authenticode.check_payload(authenticode.unsigned_bytes(name, source.read_bytes()), path.read_bytes())
        replacements[rel] = path
    launcher = replacements.pop(None)
    files.update(replacements)
    return launcher


def pack(files,launcher,version,archive):
    pe(launcher)
    with zipfile.ZipFile(archive,'x',compression=zipfile.ZIP_DEFLATED,compresslevel=3) as out:
        def put(name,source):
            info=zipfile.ZipInfo('PromptKnight/'+name)
            info.external_attr=0o100644<<16
            # Game containers are already compressed by Unreal.
            if Path(name).suffix not in ('.ucas','.pak','.utoc'):
                info.compress_type=zipfile.ZIP_DEFLATED
            with out.open(info,'w') as stream:
                if isinstance(source,bytes):
                    stream.write(source)
                else:
                    with source.open('rb') as data:
                        shutil.copyfileobj(data,stream,1<<20)
        put('PromptKnight.exe',launcher)
        put('Game/Version.txt',(version+'\n').encode())
        for name,path in sorted(files.items()):
            put('Game/'+str(name),path)


# Execute this check inside the isolated Wine PID namespace. Unreal can
# acknowledge its render queue before the desktop presents a frame. The
# bootstrap can also exit normally while a child is still starting.
MOUNT_CHECK = r"""
def open_game_files(paks, proc=Path('/proc')):
    mounted=set()
    for fd in proc.glob('[0-9]*/fd/*'):
        try:
            path=fd.readlink()
        except OSError:
            continue
        if path.parent==paks and path.name.startswith('PromptsNight-Windows.'):
            mounted.add(path.name)
    return mounted


def check_survival(mounted, profiles, logs):
    graphics=[p.read_text(errors='replace') for p in logs.glob('*_d3d11.log')]
    if any('Failed to query present modes' in text for text in graphics):
        raise RuntimeError('DXVK could not present to the test display')
    if not any('Present mode:' in text and 'NVIDIA' in text for text in graphics):
        raise RuntimeError('No hardware DXVK display mode for the game')
    for profile in profiles:
        if any(profile.rglob('CrashContext.runtime-xml')):
            raise RuntimeError('Crash report after the Windows launch')
        for log in profile.rglob('PromptKnight-Crash.log'):
            if '*** CRASH' in log.read_text(errors='replace'):
                raise RuntimeError('Windows client reported a crash')
    if not mounted:
        raise RuntimeError('No live Windows game containers after the lobby receipt')
"""


# Runs entirely inside the temporary Wine prefix. The receipt is written by
# the packaged launcher after the Shipping HUD's first rendered lobby frame.
SETUP = r"""
import hashlib, json, os
from pathlib import Path
import shutil, subprocess, sys, time

drive=Path(os.environ['WINEPREFIX'])/'drive_c'
os.chdir(drive/'qa')
# A bind mount inside C: is exposed as a reparse point by Wine. Install a
# normal writable copy, just as a player extracting the ZIP locally would.
shutil.copytree('/extracted',drive/'Extracted Game')
# This disposable image has an older runtime. Exercise the same bundled
# prerequisite offered by Epic's bootstrap on a fresh player installation.
subprocess.run(['wine',r'C:\Extracted Game\PromptKnight\Game\Engine\Extras\Redist\en-us\vc_redist.x64.exe',
                '/install','/quiet','/norestart','/log',r'C:\qa\vc.log'],check=True,timeout=80)
print('Installed packaged Visual C++ runtime in test prefix',flush=True)
for dll in ('dxgi.dll','d3d11.dll'):
    shutil.copyfile('/dxvk/'+dll,drive/'windows/system32'/dll)
os.environ.update(WINEDLLOVERRIDES='dxgi,d3d11=n;winemenubuilder.exe=d',
                  DXVK_FRAME_RATE='25',DXVK_LOG_LEVEL='info',DXVK_LOG_PATH='C:/qa',DXVK_STATE_CACHE_PATH='C:/qa')
"""

RUN = SETUP + MOUNT_CHECK + r"""
version,key,profile=sys.argv[1:]
root=r'C:\Extracted Game\PromptKnight\Game'
cache=drive/'users/nonroot/AppData/Local/PromptKnight/Updates'/hashlib.sha256(root.encode()).hexdigest()
cache.mkdir(parents=True,exist_ok=True)
marker=cache/('reached-'+key)
marker.write_text('waiting:'+version)
cmd=['wine',r'C:\Extracted Game\PromptKnight\PromptKnight.exe','-dx11','-sm5',
     '-windowed','-NoSound','-NoCrashReports','-NoSplash','-NoFocus','-unattended',
     '-ResX=960','-ResY=540','-corelimit=5','-NightProfile='+profile,'-UserDir=C:/qa/','-NightUpdateReceipt='+key]
t=time.monotonic()
launcher=subprocess.Popen(cmd)
arrived=lobby=None
paks=drive/'Extracted Game/PromptKnight/Game/PromptsNight/Content/Paks'
loaded=set()
try:
    while time.monotonic()-t<155:
        if launcher.poll() not in (0,None):
            raise RuntimeError('Windows bootstrap exited '+str(launcher.returncode))
        mounted=open_game_files(paks)
        loaded.update(mounted)
        now=time.monotonic()-t
        if not arrived and any(Path('Saved').rglob(profile+'.json')):
            arrived=now
            print('Created locker',round(now,2),flush=True)
        if not lobby and marker.exists() and marker.read_text()=='ok:'+version:
            lobby=now
            print('Verified rendered lobby',round(now,2),flush=True)
        if arrived and lobby and now>max(arrived,lobby)+10:
            check_survival(mounted,[Path('Saved')],Path('.'))
            Path('checked.json').write_text(json.dumps(dict(renderer='Direct3D 11',runtime='Wine with DXVK',
                update_receipt=True,display_mode=True,live_after_ten_seconds=True,ran_seconds=round(now,2),locker_seconds=round(arrived,2),
                lobby_seconds=round(lobby,2),loaded=sorted(loaded))))
            break
        time.sleep(.5)
    else:
        raise RuntimeError('No Windows lobby, mounted assets or first-run locker')
finally:
    subprocess.run(['wineserver','-k'],check=False)
"""


def player_command(install,qa,dxvk,script,*args,extra=()):
    # The lobby receipt can arrive before DXVK needs to present.
    # Both the fresh download and an update need a real display mode.
    icd=Path('/usr/share/vulkan/icd.d/nvidia_icd.json')
    mounts=[(install,'/extracted','ro'),(qa,DRIVE+'/qa','rw'),(dxvk,'/dxvk','ro'),
            (icd,'/etc/vulkan/icd.d/nvidia_icd.json','ro'),*extra]
    return container(6,mounts)+[
        '--gpus','device=0','-e','NVIDIA_DRIVER_CAPABILITIES=graphics,utility,compute,display',
        IMAGE,'xvfb-run','-a','python3','-I','-B','-c',script,*args]


def play(install,work,dxvk,version):
    qa=work/'player'
    qa.mkdir(mode=0o700)
    profile='release'+secrets.token_hex(6)
    command=player_command(install,qa,dxvk,RUN,version,secrets.token_hex(16),profile)
    try:
        subprocess.run(command,check=True,timeout=265)
        data=json.loads((qa/'checked.json').read_bytes())
        locker,=(qa/'Saved').rglob(profile+'.json')
        data['trial_count']=common.check_locker(json.loads(locker.read_text(encoding='utf-8-sig')))
        return data
    except Exception:
        dest=work.with_name('failed-'+work.name)
        qa.replace(dest)
        print('Disposable launch diagnostics',dest,flush=True)
        raise


def main(args):
    os.umask(0o077)
    project=args.project.resolve(strict=True)
    common.ROOT=project
    stage=project/'Saved'/('Development' if args.development else 'StagedBuilds')/'Windows'
    version=version_in(project/'Config/DefaultGame.ini')
    files=archive_files(project,stage,args.development)
    args.output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='qa-',dir=args.output) as tmp:
        work=Path(tmp)
        if not args.audit:
            read_paks(stage,args.engine,work)
        assets=audit_assets(project,args.audit or work)
        print('Verified Windows containers and runtime files',assets,len(files),'version',version,flush=True)
        if args.development:
            return
        require(not args.audit, 'Shipping checks must use the exact staged containers')
        archive=work/f'PromptKnight-{version}-Windows-x86_64.zip'
        launcher = args.launcher
        if args.signed_programs:
            launcher = signed_programs(files, launcher, args.signed_programs)
        pack(files,launcher,version,archive)
        print('Verifying extracted game',archive.name,archive.stat().st_size,flush=True)
        install=work/'Extracted Game'
        with zipfile.ZipFile(archive) as z:
            z.extractall(install)
        report=play(install,work,args.dxvk,version)
        sha=digest(archive)
        report.update(archive=archive.name,version=version,bytes=archive.stat().st_size,sha256=sha,
                      platform="Windows x86_64",build="Shipping",assets=assets,loose_files=len(files))
        dest=args.output/archive.name
        archive.replace(dest)
        dest.with_name(dest.name+'.sha256').write_text(sha+'  '+dest.name+'\n')
        dest.with_name(dest.name+'.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report),flush=True)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--project',type=Path,required=True)
    cli.add_argument('--engine',type=Path,required=True)
    cli.add_argument('--output',type=Path,required=True)
    cli.add_argument('--launcher',type=Path)
    cli.add_argument('--signed-programs',type=Path,
                     help='Signed copies from authenticode.py. Keep --launcher pointing at the unsigned input.')
    cli.add_argument('--development',action='store_true')
    cli.add_argument('--audit',type=Path)
    cli.add_argument('--dxvk',type=Path,default=Path.home()/'.local/share/Steam/steamapps/common/Proton Hotfix/files/lib/wine/dxvk/x86_64-windows')
    main(cli.parse_args())
