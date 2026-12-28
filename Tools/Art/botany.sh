#!/usr/bin/env bash
# The source art already has five LODs, UV charts and measured normals.
# Only read it. Compact our copies for a desktop arena.
set -euo pipefail
cd "$(dirname "$0")/../.."
python3 - <<'PY'
import json,shutil,os
from pathlib import Path
root=Path(os.environ.get('PETALWAKE','../demoBuild/petalwake2'))/'Content'/'Woodland'
target=Path("Content/Woodland")
target.mkdir(parents=True,exist_ok=True)
for name in json.loads(Path('Tools/Art/Tropics.json').read_text()):
    for art in ['SM_'+name,name+'_Paint',name+'_Relief',name+'_Irradiance']:
        file=art+'.uasset'
        if not (target/file).exists():
            assert (root/file).is_file() and (root/file).stat().st_size>100000
            shutil.copy(root/file,target/(file+'.tmp'))
            (target/(file+'.tmp')).replace(target/file)
PY
export NIGHT_ART=Art/greenery.py
exec bash Tools/ue.sh assets -NightBakeTropics
