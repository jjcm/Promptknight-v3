#!/usr/bin/env bash
# Run on Sabin in the isolated capture directory, one batch per GPU lease.
set -euo pipefail
list="${1:?pass cue list}"
export HF_HUB_OFFLINE=1 TRANSFORMERS_OFFLINE=1 OMP_NUM_THREADS=6 OPENBLAS_NUM_THREADS=1 PYTHONDONTWRITEBYTECODE=1
export H3_STEPS=4 PI_H3_ROOT="$HOME/models/pi-h3"
mapfile -t paths < <(grep -E '^runs/[a-z0-9_]+/cues/[a-z0-9_]+\.json$' "$list")
(( ${#paths[@]} > 0 )) || exit 0
free=$(nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1)
(( free>68000 )) || { echo "GPU busy ($free MiB free)"; exit 5; }
exec "$HOME/code/LakonLab/.venv/bin/python" -u "$HOME/demoBuild/petalwake-mocap/motion/film.py" "${paths[@]}"
