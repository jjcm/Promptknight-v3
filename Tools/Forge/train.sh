#!/usr/bin/env bash
# Run locally on Sabin from the motion workspace. Use unchanged AnyMove joint-reader code.
set -euo pipefail
export PYTHONDONTWRITEBYTECODE=1 HF_HUB_OFFLINE=1 TRANSFORMERS_OFFLINE=1 OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
export PYTHONPATH="$HOME/demoBuild/petalwake-mocap"
python="$HOME/code/anymove_local/anymove/.venv/bin/python"
mkdir -p Readers logs
for group in "$@"; do
    case "$group" in
        people) role=sol; epochs=17;;
        coils) role=sumi; epochs=18;;
        wings) role=kite; epochs=16;;
        paws2) role=dash; epochs=17;;
        *) echo 'Unknown training family'; exit 1;;
    esac
    out="Readers/$group"
    [[ ! -s "$out.pt" ]] || continue
    export MOCAP_CREATURE="assets/$role"
    free=$(nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1)
    (( free > 37000 )) || { echo "GPU busy ($free MiB free)"; exit 5; }
    echo "Training $group $(date -u)"
    "$python" -u -m mocap.train "Samples/$group" "Samples/$group/labels.json" "$out.partial" "$epochs" 32 > "logs/$group-train.log" 2>&1
    mv "$out.partial" "$out.pt"
    tail -2 "logs/$group-train.log"
done
