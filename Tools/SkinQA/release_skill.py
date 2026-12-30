"""Build a reproducible, self-contained CPU workshop with optional local GPU adapters."""
import argparse
import hashlib
import json
import io
import tokenize
from pathlib import Path
import re
import sys
import zipfile

BASE = Path(__file__).resolve().parents[2]
SOURCE = BASE / 'Skills' / 'prompt-to-rig'
sys.path.insert(0, str(SOURCE/'scripts'))
sys.dont_write_bytecode = True
import engine
import rig

TEXT = (
    'SKILL.md', 'requirements.txt', 'agents/openai.yaml',
    'references/pipeline.md', 'references/observations.md', 'references/recovery.md',
    'scripts/compare_pair.py', 'scripts/design.py', 'scripts/engine.py', 'scripts/glb_io.py',
    'scripts/recovery_demo.py', 'scripts/recovery.html',
    'scripts/inspect_rig.py', 'scripts/read_pair.py', 'scripts/rehearsal.py', 'scripts/rig.py',
    'scripts/sculpt.py', 'scripts/showcase.py', 'scripts/workshop.py', 'scripts/test_workshop.py',
)
UNSAFE = (r'/(?:Users|home)/[^/\s]+/|BEGIN [A-Z ]*PRIVATE KEY|(?:sk|rk)_(?:test|live)_[a-zA-Z0-9]{6,}'
          r'|gh[pousr]_[a-zA-Z0-9]{12,}|AKIA[A-Z0-9]{16}|[a-zA-Z0-9.-]+@[a-zA-Z0-9.-]+\.[a-z]{2,}'
          r'|(?:[0-9]{1,3}\.){3}[0-9]{1,3}[:/]|(?i:bearer) [A-Za-z0-9_.-]{18,}')


def checked(path):
    if not path.is_file() or path.is_symlink() or not path.resolve().is_relative_to(SOURCE):
        raise ValueError(f'Unexpected input {path.name}')
    return path.read_bytes()


def bundle():
    data = {k: checked(SOURCE/k) for k in TEXT}
    forge = engine.sources(BASE / 'Tools' / 'Forge')
    for name, value in forge.items():
        if not re.fullmatch('[A-Za-z0-9_]+[.](py|cpp)', name):
            raise ValueError('Unexpected native dependency')
        data['scripts/forge/'+name] = value
    for key, value in data.items():
        raw = value.decode('utf8')
        content = raw
        if key.endswith('.py'):
            # A@B.transpose is Python matrix multiplication.
            content = '\n'.join(token.string for token in tokenize.generate_tokens(io.StringIO(raw).readline)
                                if token.type in (tokenize.STRING, tokenize.COMMENT))
        if re.search(UNSAFE, content) or '\x00' in raw or '[TODO' in raw:
            raise ValueError(f'Check public text in {key}')
        if key.endswith('.py'):
            compile(raw, key, 'exec')
    # Never select a user's latest drawing, registration or model by wildcard.
    for path in rig.example() + rig.example(rig.REPAIR_MODEL):
        data['assets/'+path.name] = checked(path)
    data['SHA256SUMS'] = ''.join(f'{hashlib.sha256(v).hexdigest()}  {k}\n'
                                  for k,v in sorted(data.items())).encode()
    return data


def archive(data, dest):
    dest.parent.mkdir(exist_ok=True, parents=True)
    if dest.exists() or dest.is_symlink():
        raise FileExistsError(dest)
    with zipfile.ZipFile(dest, mode='x') as z:
        for k, v in sorted(data.items()):
            item = zipfile.ZipInfo('prompt-to-rig/'+k, date_time=(2026, 12, 1, 0, 0, 0))
            item.create_system = 3
            item.external_attr = 0o100644 << 16
            z.writestr(item, v, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    with zipfile.ZipFile(dest) as z:
        if len(z.infolist()) != len(data) or z.testzip():
            raise ValueError('Invalid package')
        for name, expected in data.items():
            if z.read('prompt-to-rig/'+name) != expected:
                raise ValueError('Digest mismatch in '+name)
    return dict(entries=len(data), bytes=dest.stat().st_size, sha256=hashlib.sha256(dest.read_bytes()).hexdigest())


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('output', type=Path, help='New ZIP file')
    args = p.parse_args()
    print(json.dumps(archive(bundle(), args.output), indent=2))
