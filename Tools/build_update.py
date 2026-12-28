"""Build the self-contained PromptKnight desktop update helper for a release."""
import argparse
import hashlib
import secrets
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def build(platform, output):
    cfg = (ROOT/'Config/DefaultGame.ini').read_text(encoding='utf-8-sig')
    version = re.search(r'^ProjectVersion=(\d+\.\d+\.\d+)$',cfg,re.M).group(1)
    output = Path(output).resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    target = ('darwin','arm64') if platform=='mac' else ('linux','amd64')
    if platform=='linux' and os.environ.get('PK_LINUX_UPDATER'):
        shutil.copyfile(os.environ['PK_LINUX_UPDATER'],output)
    else:
        subprocess.run(['go','build','-buildvcs=false','-mod=readonly','-trimpath',
                        '-ldflags=-s -w -X main.version='+version,
                        '-o', output, './cmd/pkupdate'],check=True,cwd=ROOT/'Server',
                        env=dict(os.environ,GOOS=target[0],GOARCH=target[1],CGO_ENABLED='0'))
    output.chmod(0o755)
    if platform=='mac':
        subprocess.run(['lipo','-verify_arch','arm64',output],check=True)
        subprocess.run(['codesign','--force','--options','runtime','--sign','-',
                        '--identifier','fun.promptknight.update',output], check=True)
    else:
        with output.open('rb') as f:
            elf = f.read(20)
            if elf[:6]!=b'\x7fELF\x02\x01' or elf[18:]!=b'\x3e\x00':
                raise RuntimeError('Expected a Linux x86-64 release helper')
    if os.uname().sysname.lower()==target[0]:
        published = subprocess.check_output([output,'-version'],text=True,timeout=6).strip()
        if published!=version:
            raise RuntimeError('Update helper version mismatch')
    print('PromptKnightUpdate',version,platform,output.name)


def expect_lobby(root, version, env, args):
    """Ask the installed game to validate the same receipt as a real restart."""
    root = Path(root).resolve(strict=True)
    if os.uname().sysname == 'Darwin':
        cache = Path(env['HOME']) / 'Library/Caches'
        helper = root / 'Contents/Helpers/PromptKnightUpdate'
    else:
        cache = Path(env['XDG_CACHE_HOME'])
        helper = root / 'PromptKnightUpdate'
    actual = subprocess.check_output([helper, '-version'], env=env, text=True, timeout=6)
    if actual.strip() != version:
        raise RuntimeError('Packaged update helper has the wrong version')
    folder = cache / 'PromptKnight/Updates' / hashlib.sha256(os.fsencode(root)).hexdigest()
    folder.mkdir(parents=True, mode=0o700, exist_ok=True)
    key = secrets.token_hex(16)
    marker = folder / ('reached-' + key)
    marker.write_text('waiting:' + version)
    args.append('-NightUpdateReceipt=' + key)

    def verify():
        data = marker.read_text()
        if data == 'waiting:' + version:
            return False  # The render fence can lag initial profile creation on slow GPUs.
        if data != 'ok:' + version:
            raise RuntimeError('Unexpected response from the packaged update helper')
        marker.unlink()
        return True
    return verify


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('platform',choices=['mac','linux'])
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    build(args.platform,args.output)
