"""Run valid and malformed four-foot crawler packets through Unreal's reader.

The source is a bundled six-foot character. Relabeling its last pair is
only a parser fixture. No clip or mesh from this test is ever published.
"""
import argparse
import csv
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE=Path(__file__).resolve().parent
PROJECT=HERE.parents[1]
SAVED=PROJECT/'Saved'
sys.path.insert(0,str(HERE))
import study


def uint(n):
    return struct.pack('<I',n)


def string(text):
    blob=text.encode()
    return uint(len(blob))+blob


def fixture(full,case):
    raw=zlib.decompress(full[8:])
    if full[:8]!=b'PNS6'+uint(len(raw)):raise ValueError('Use guest_scarab')
    f=io.BytesIO(raw)
    def read():return struct.unpack('<I',f.read(4))[0]
    def name():return f.read(read()).decode()
    if name()!='guest_scarab':raise ValueError('Choose the bundled scarab')
    result=bytearray(string('qa_'+case))
    if case=='legacy':
        result+=f.read()
        return b'PNS6'+uint(len(result))+zlib.compress(result,1)
    for _ in range(3):result+=string(name())
    result+=f.read(12)
    if read()!=22:raise ValueError('Expected six chains')
    result+=uint(22)
    names=['clawBaseR','clawElbowR','clawR','clawBaseL','clawElbowL','clawL']
    if case=='missing_left':names[-1]='clawSpare'
    if case=='missing_right':names[2]='clawSpare'
    if case=='wrong_order':names[0],names[1]=names[1],names[0]
    for j in range(22):
        field=name()
        parent=read()
        if j>=16:field=names[j-16]
        if case=='wrong_parent' and j==20:parent=1
        if case=='wrong_sole' and j==15:field='pad4L'
        result+=string(field)+uint(parent)+f.read(12)
    n,k=read(),read()
    result+=uint(n)+uint(k)+f.read(n*56+4*k)
    for _ in range(2):
        size=read()
        result+=uint(size)+f.read(size)
    result+=f.read(12)
    if read()!=6:raise ValueError('Wrong support layout')
    soles=6 if case=='six_soles' else 4
    result+=uint(soles)
    for j in range(6):
        bone,m=read(),read()
        cloud=f.read(m*12)
        if j<soles:result+=uint(bone)+uint(m)+cloud
    n=read()
    result+=uint(n)
    for j in range(n):
        result+=string(name())
        frames=read()
        result+=uint(frames)+f.read(16)+f.read(4*8)
        f.read(4*8)
        result+=struct.pack('<f',.5 if case=='false_stance' and j==0 else 0.)+bytes(28)
        result+=f.read((22*8+36)*frames)
    # The scarab is unarmed at rest and contains no jaw table. Insert
    # the two optional sockets before its existing portrait layer.
    extra=f.read()
    if not extra.startswith(b'ACT1'):raise ValueError('Unknown scarab tail')
    marker=extra.rfind(b'EYE2')
    if marker<=0:raise ValueError('Missing eye packet')
    if case in ('jaws','bad_radius','truncated_jaw'):
        jaw=b'JAW1'+struct.pack('<8f',0,0,0,36 if case=='bad_radius' else 3,0,0,0,3)
        if case=='truncated_jaw':extra=extra[:marker]+jaw[:18]
        else:extra=extra[:marker]+jaw+extra[marker:]
    result+=extra
    magic=b'PNS7' if case=='wrong_version' else b'PNS6'
    return magic+uint(len(result))+zlib.compress(result,1)


GOOD=('legacy','forearms','jaws')
BAD=('six_soles','missing_left','missing_right','wrong_parent','wrong_order','wrong_sole',
     'false_stance','bad_radius','truncated_jaw','wrong_version')


def trial(folder,source,cases,fail):
    with tempfile.TemporaryDirectory(prefix='reader_',dir=SAVED/'QA') as root:
        cache=Path(root)
        tag=cache.name
        dest=study.private(folder/tag)
        skins=study.private(cache/'Skins')
        keys=[]
        for case in cases:
            key='qa_'+case
            keys.append(key)
            (skins/(key+'.pns')).write_bytes(fixture(source,case))
        command=[PROJECT/'Tools/ue.sh','exercise','-nullrhi','-NightCheck',
                 '-NightCache='+tag,'-NightCast='+'+'.join(keys),
                 '-NightOut='+tag,'-abslog='+str(SAVED/(tag+'.log'))]
        try:
            with (dest/'process.log').open('wb') as log:
                result=subprocess.run(command,cwd=PROJECT,stdin=subprocess.DEVNULL,stdout=log,
                                      stderr=subprocess.STDOUT,timeout=480)
        finally:
            for ext in ('.log','.csv'):
                path=SAVED/(tag+ext)
                if path.is_file():shutil.move(path,dest/path.name)
        with (dest/(tag+'.csv')).open(encoding='utf-8-sig') as f:
            rows=list(csv.DictReader(f))
        appeared={row['skin'] for row in rows}
        expected={'qa_'+case for case in cases if case in GOOD}
        # The Mac editor may exit successfully after a failed check. Require
        # the check's own status and all requested cases in the log as well.
        log=(dest/(tag+'.log')).read_text(errors='replace')
        verdict='Night drive checks '+('failed' if fail else 'completed')
        if (appeared!=expected or verdict not in log or '+'.join(keys) not in log
                or result.returncode not in ((0,1) if fail else (0,))):
            raise RuntimeError(f'Inspect {dest} exit {result.returncode}, accepted {sorted(appeared)}')
        for key in expected:
            if sum(row['skin']==key for row in rows)!=5:
                raise RuntimeError('Missing weapon checks for '+key)
        return dict(accepted=sorted(appeared),rejected=sorted(set(keys)-appeared),weapon_checks=len(rows))


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    args=parser.parse_args()
    root=study.private(args.root.resolve(strict=True))
    (SAVED/'QA').mkdir(parents=True,exist_ok=True)
    folder=study.private(root/'Reader')
    source=(PROJECT/'Content/Wardrobe/guest_scarab.pns').read_bytes()
    # Keep valid controls on either end of the malformed batch. A crash,
    # missing files, or early exit cannot be counted as successful rejection.
    evidence=dict(source='guest_scarab',sha256=hashlib.sha256(source).hexdigest(),
        valid=trial(folder,source,GOOD,False),
        malformed=trial(folder,source,('forearms',*BAD,'jaws'),True))
    text=json.dumps(evidence,indent=2)
    (folder/'reader.json').write_text(text+'\n')
    print(text)


if __name__=='__main__':main()
