"""Install only clean copies from the editor after validating every source hash."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / 'Saved/PublicAssets'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def review():
    receipts = json.loads((OUTPUT / 'receipts.json').read_text())
    assert receipts['original'].keys() == receipts['verified'].keys()
    assert int((OUTPUT / 'verified.txt').read_text()) == len(receipts['verified']) > 0
    ready = []
    for name, clean in receipts['verified'].items():
        p = Path(name)
        if p.parts[0] != 'Content' or '..' in p.parts or p.suffix != '.uasset':
            raise ValueError('Unexpected package')
        src, dst = OUTPUT / p, ROOT / p
        assert dst.resolve() == dst and src.resolve() == src
        assert digest(src) == clean
        if digest(dst) == clean:
            continue
        original = receipts['original'][name]
        if digest(dst) != original:
            raise ValueError('Package changed after export: ' + name)
        backup = OUTPUT / 'Originals' / p
        backup.parent.mkdir(parents=True, exist_ok=True)
        if not backup.exists():
            shutil.copy2(dst, backup)
        assert digest(backup) == original
        ready.append((src, dst, original))
    return ready


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    pending = review()
    if args.apply:
        for src, dst, expected in pending:
            with tempfile.NamedTemporaryFile(dir=dst.parent, delete=False) as temp:
                new = Path(temp.name)
            shutil.copy2(src, new)
            if digest(dst) != expected:
                raise ValueError('Package changed during export')
            new.replace(dst)
        assert not review()
    print('Installed' if args.apply else 'Ready', len(pending), 'texture packages.')
