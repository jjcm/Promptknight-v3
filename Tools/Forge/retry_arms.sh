#!/bin/bash
# Search alternate local reconstructions of the exact same concept, retaining the first valid one.
set -euo pipefail
cd "$(dirname "$0")/../.."
host=${SABIN_HOST:-sabin}
workspace=demoBuild/prompts-night/cast01
for seed in 71264 10593 83267 32256; do
  output="Saved/Forge/ArmTrials/$seed"
  SCULPT_SEED="$seed" SCULPT_DEST="$output" bash Tools/Forge/reconstruct.sh sumi
  ident="Trial$seed"
  ssh -oBatchMode=yes "$host" "mkdir -p $workspace/Art/$ident"
  scp -q "$output/sumi.glb" "$host:$workspace/Art/$ident/"
  if ssh -oBatchMode=yes "$host" "cd $workspace && OPENBLAS_NUM_THREADS=1 ~/code/TRELLIS.2/.venv/bin/python Tools/Forge/anatomy.py $ident/sumi"; then
    echo "Candidate $seed has eight branches."
    exit 0
  fi
done
exit 1
