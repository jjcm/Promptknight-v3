#!/usr/bin/env bash
# Final fit and export of a solved character in the Sabin capture tree.
set -euo pipefail
cd "$(dirname "$0")/../.."
export PYTHONDONTWRITEBYTECODE=1 OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
export TRANSFORMERS_OFFLINE=1 HF_HUB_OFFLINE=1
python="$HOME/code/TRELLIS.2/.venv/bin/python"
(( $#>0 )) || { echo 'Specify one or more solved roles'; exit 1; }
mkdir -p logs Export
for role in "$@"; do
    [[ "$role" =~ ^[a-z0-9_]+$ ]] || exit 1
    "$python" Tools/Forge/provenance.py "$role"
    "$python" Tools/Forge/cut.py "$role" --force
    "$python" Tools/Forge/stretch.py "$role" --write
    "$python" Tools/Forge/cut.py "$role" --force
    "$python" Tools/Forge/fitcheck.py "$role"
    "$python" Tools/Forge/inspect_motion.py "$role"
    "$python" Tools/Forge/test_touch.py "$role"
    if [[ -s runs/$role/cut_grips.json ]]; then
        cp "runs/$role/cut_grips.json" "Export/$role.grips.json"
    fi
    "$python" Tools/Forge/export.py "$role" --glb
    cp "runs/$role/cut_audit.json" "Export/$role.motion.json"
    "$python" - "$role" <<'PY'
from pathlib import Path
from shutil import copyfile
import sys,json
key=sys.argv[1]
info=json.loads((Path("assets")/key/"creature.json").read_text())
copyfile(Path(info['bind'])/"fitcheck.json",Path('Export')/(key+'.surface.json'))
PY
    echo "Accepted $role"
done
