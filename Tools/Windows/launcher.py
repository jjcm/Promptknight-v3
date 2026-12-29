"""Build the stable GUI launcher, outside the versioned Windows game tree."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def llvm(tool):
    path = shutil.which(tool)
    if path:
        return path
    for root in ('/opt/homebrew/opt/llvm/bin','/usr/local/opt/llvm/bin'):
        if (Path(root)/tool).is_file():
            return str(Path(root)/tool)
    raise RuntimeError(f'Install LLVM with {tool} on PATH')


def build(output):
    # Embed the original knight icon in a private module copy, never leaving a
    # machine-specific COFF file in the public checkout.
    output = output.resolve()
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        work=Path(temp)
        shutil.copyfile(ROOT/'Build/Windows/Application.ico',work/'knight.ico')
        (work/'icon.rc').write_text('1 ICON "knight.ico"\n')
        subprocess.run([llvm('llvm-rc'),'/no-preprocess','/FO','icon.res','icon.rc'],cwd=work,check=True)
        subprocess.run([llvm('llvm-cvtres'),'/machine:x64','/timestamp:0','/out:ico.syso','icon.res'],cwd=work,check=True)
        for path in ('go.mod','go.sum'):
            shutil.copyfile(ROOT/'Server'/path,work/path)
        for package in ('cmd/pkupdate','internal/pkpatch'):
            (work/package).mkdir(parents=True)
            for file in (ROOT/'Server'/package).glob('*.go'):
                if not file.name.endswith('_test.go'):
                    shutil.copyfile(file,work/package/file.name)
        (work/'ico.syso').replace(work/'cmd/pkupdate/icon_windows_amd64.syso')
        subprocess.run(['go','build','-buildvcs=false','-mod=readonly','-trimpath',
                        '-ldflags=-s -w -H windowsgui','-o', output, './cmd/pkupdate'],
                       check=True, cwd=work,
                       env=dict(os.environ,GOOS='windows',GOARCH='amd64',CGO_ENABLED='0'))
    raw=output.read_bytes()
    if raw[:2]!=b'MZ' or b'.rsrc' not in raw or (ROOT/'Build/Windows/Application.ico').read_bytes()[-1024:] not in raw:
        raise RuntimeError('Expected an x64 PE file with the PromptKnight icon')
    print('Windows launcher',output.name,len(raw),'bytes')


if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('output',type=Path)
    build(args.parse_args().output)
