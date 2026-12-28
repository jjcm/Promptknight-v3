#!/usr/bin/env bash
# Reconstruct approved transparent plates sequentially via Sabin's verified worker.
set -euo pipefail
cd "$(dirname "$0")/../.."
skill="${SABIN_SKILL:-$HOME/.codex/skills/sabin-assets}/scripts"
py="${PYTHON:-.venv/bin/python}"
host="${SABIN_HOST:-sabin}"
for name in "$@"; do
  [[ $name =~ ^[a-z][a-z0-9]{0,40}$ ]]
  src="Art/Concepts/$name"
  seed=$("$py" -c 'import sys,json; print(json.load(open(sys.argv[1]))["seed"])' "$src.json")
  seed="${SCULPT_SEED:-$seed}"
  job="Saved/Forge/Trellis/$name-$seed"
  dest="${SCULPT_DEST:-Art/Local}"
  mkdir -p "$dest/Dense" "$dest/Job"
  if ! test -f "$job/result/files.json"; then
    if test -f "$job/job.json"; then
      "$py" "$skill/sabin.py" fetch "$job"
    else
      vram=$(ssh -oBatchMode=yes "$host" 'nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1')
      (( vram > 65000 )) || { echo "Busy GPU ($vram MiB free)" >&2; exit 5; }
      "$py" "$skill/sabin.py" prop "$src.png" --prompt "$src.txt" --seed "$seed" --tokens 104000 --triangles 72000 --size 2048 --rays 128 --run "$job"
    fi
  fi
  "$py" "$skill/audit.py" prop "$job/result/Bake/$name.glb" --dense "$job/result/Dense"
  cp "$job/result/Bake/$name".* "$dest/"
  cp "$job/result/Dense/$name"* "$dest/Dense/"
  cp "$job/job.json" "$dest/Job/$name.json"
done
