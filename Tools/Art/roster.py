"""Build the expected validation roster from the game's character catalogues."""
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[2]


def expected_cast(root=ROOT):
    gear=root/'Content/Wardrobe'
    leads=[r['id'] for r in json.loads((root/'Art/Briefs/cast.json').read_text())]
    guests=[line.split('\t',1)[0] for line in (gear/'Samples.pnt').read_text().splitlines() if line.strip()]
    keys=leads+[key+'_meshy' for key in leads]+guests
    expected=set(keys)
    if len(expected)!=len(keys) or not leads or not guests or not all(re.fullmatch(r'[a-z][a-z0-9_]*',k) for k in keys):
        raise ValueError('Invalid or duplicate character ID in cast.json or Samples.pnt')
    for where,pattern in [(gear,'*.pns'),(root/'Proof/Validation/Mallet','*.json')]:
        present={p.stem for p in where.glob(pattern) if p.is_file()}
        if present!=expected:
            raise ValueError(f'{where} missing {sorted(expected-present)}, unexpected {sorted(present-expected)}')
    return expected
