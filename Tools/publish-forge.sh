#!/usr/bin/env bash
# Stage a fully local worker. Only point new requests at the new scripts
# after preflight. In-flight jobs finish with the revision they launched.
set -euo pipefail
cd "$(dirname "$0")/.."
mode="${1:---publish}"
if [[ "$mode" != --publish && "$mode" != --stage ]]; then
    echo "Usage: bash Tools/publish-forge.sh [--stage|--publish]" >&2
    exit 2
fi
host="${SABIN_HOST:-sabin}"
[[ "$host" =~ ^([a-zA-Z0-9][a-zA-Z0-9_.-]*@)?[a-zA-Z0-9][a-zA-Z0-9_.-]*$ ]] || exit 1
skill="$HOME/.codex/skills/sabin-assets/scripts/worker.py"
test -s "$skill"
root=demoBuild/prompts-night
# A fresh install can train directly on each newly reconstructed actor.
# Optional pretraining must include a verified local dataset manifest.
readers="${NIGHT_READERS:-cold}"
[[ "$readers" == cold || "$readers" =~ ^trellis[0-9]+$ ]] || exit 2
ver=forge-$(cat Tools/Forge/*.{py,sh,cpp} Tools/Art/fal_takes.py "$skill" | shasum -a 256 | cut -c1-20)-$readers
ssh -oBatchMode=yes "$host" "mkdir -p $root/$ver/{Skill,Tools/Forge,Readers} $root/jobs"
rsync -az --exclude='compare_mesh.py' --exclude='__pycache__' --exclude='*.so' --exclude='*.pyc' --exclude='.DS_Store' \
    Tools/Forge/ "$host:$root/$ver/Tools/Forge/"
rsync -az Tools/Art/fal_takes.py "$host:$root/$ver/Tools/Forge/"
rsync -az "$skill" "$host:$root/$ver/Skill/"
if [[ "$readers" != cold ]]; then
    # Each release has its own model directory. Only matching immutable
    # snapshots share disk. No training or per-player output goes in it.
    ssh -oBatchMode=yes "$host" "cd $root && python3 -B - $readers --stage $ver" <Tools/reader_pool.py
fi
ssh -oBatchMode=yes "$host" bash -s -- "$root" "$ver" "$readers" "$mode" <<'EOF'
set -euo pipefail
cd "$1"
d="$2"
cd "$d"
export PYTHONDONTWRITEBYTECODE=1
python3 -I -B - <<'PY'
from pathlib import Path
import sys
sys.path.insert(0,'Tools/Forge')
for script in [*Path('Tools/Forge').glob("*.py"),Path("Skill/worker.py")]:
    compile(script.read_text(),str(script),'exec')
import courier,direct,produce,h3session,stream_solve,film_pool,filmlens,filmwire
for streams in range(1,9):
    groups=stream_solve.distribute(list(range(37)),streams)
    assert len(groups)==streams and sorted(k for g in groups for k in g)==list(range(37))
    assert max(map(len,groups))-min(map(len,groups))<=1
assert h3session.STAGE.is_file() and h3session.LENS.is_file()
assert callable(produce.Production.film) and len(direct.ACTIONS)==36
assert courier.WORK.is_dir() and courier.ROOT==Path.cwd()
assert produce.PY.is_file() and produce.AM.is_file() and produce.IDEA.is_file()
assert produce.SURFACE.is_file() and produce.GENERATOR=='TRELLIS.2'
assert (Path.home()/'code/TRELLIS.2').is_dir()
assert not Path('Tools/Forge/compare_mesh.py').exists()
path=Path('Readers/lineage.json')
names=set(produce.read(path)['models']) if path.exists() else set()
assert names<=set(produce.FAMILIES.values())
if path.exists():assert {'people','paws2','coils','wings'}<=names
for family in produce.FAMILIES.values():
    model=produce.pretrained(family)
    assert bool(model)==(family in names)
assert (produce.process.CAP/'motion/film.py').is_file()
assert (produce.process.CAP/'understory/sculpt.py').is_file()
PY
../.surface/bin/python -B -c 'import numpy, cv2, scipy, trimesh, skimage, pymeshlab, xatlas'
../.surface/bin/python -B Tools/Forge/test_panels.py
../.surface/bin/python -B Tools/Forge/test_undercoat.py
../.surface/bin/python -B Tools/Forge/test_material_plate.py
python3 -B Tools/Forge/test_direction.py
python3 -B Tools/Forge/test_autobody.py
python3 -B Tools/Forge/test_review.py
python3 -B Tools/Forge/test_stage.py
python3 -B Tools/Forge/test_lens_loader.py
python3 -B Tools/Forge/test_restage.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_film_pool.py </dev/null
# The packed sleeve tests use the same OpenCV and geometry stack as the exporter.
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_mallet.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_hammer_recovery.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_hammer_solo.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_compact_fit.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_surface_paths.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_wide_grip.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_pad_sheet.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_silhouette_cue.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_pale_surface.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_fit_recovery.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_sleeve_fit.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_case_fit.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_rear_contact.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_fit_islands.py
python3 -B Tools/Forge/test_duration.py
python3 -B Tools/Forge/test_reader_plan.py
CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 "$HOME/models/ideogram4.6/venv/bin/python" -B -I Tools/Forge/test_artist_loader.py
CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 "$HOME/models/ideogram4.6/venv/bin/python" -B -I Tools/Forge/test_artist_flow.py
CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 "$HOME/models/ideogram4.6/venv/bin/python" -B -I Tools/Forge/test_casting.py
CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 "$HOME/models/ideogram4.6/venv/bin/python" -B -I Tools/Forge/test_fal_sketch.py
CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 "$HOME/code/TRELLIS.2/.venv/bin/python" -B -I Tools/Forge/test_sculpt_loader.py
CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 "$HOME/code/anymove_local/anymove/.venv/bin/python" -B -I Tools/Forge/test_reader_resume.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_sample.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_lateral.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_selection.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_feelers.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_tripod.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_gimbal.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_digits.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_phalanges.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_chela.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_crawler_layout.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_mounts.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_stage_lines.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_bracing.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_arm_motion.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_mesh_review.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_cranial.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_grip_guard.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_production_checkpoint.py
python3 -B Tools/Forge/test_production_storage.py
python3 -B Tools/Forge/test_repair_loop.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_production_quality.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_production_overlap.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_wide_pads.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_tail_motion.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_tail_integrity.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_drape.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_hem_fit.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_rider_mount.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_crouch_space.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_crawler_support.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_cabinet.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_longneck.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_centaur.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_shortwing.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_wing_arms.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_stock_reference.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_wing_cover.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_wing_clearance.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_low_swing.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_short_reach.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_rear_grip.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_cheek_room.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_small_body.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_lining.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_contact_fields.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_facing.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_floatrig.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_compact.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_face.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_visor.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_appliance.py
"$HOME/models/ideogram4.6/venv/bin/python" -B Tools/Forge/test_portrait_cache.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_visage.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_surface_gaps.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_sculpt_geometry.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_sleeve_roll.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_handpose.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_torso.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_steady.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_transient.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_groundprint.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_standing.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_fitting_order.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_stream.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_pivot.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_lookout.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_rearweb.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B -c 'import sys;sys.path.insert(0,"Tools/Forge");from mantle import avoid'
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_tails.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_ponytail.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_stretch.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_cradle.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_flight.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_wing_frame.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_portraits.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_reach.py
"$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/test_curl.py
"$HOME/code/anymove_local/anymove/.venv/bin/python" -B -c 'import sys;sys.path.insert(0,"Tools/Forge");import lenspair,track,filmstream'
bash -n Tools/Forge/film.sh
# Each fixed weapon/part uses one slot, shared across revisions. Loaded
# content must match the exact ordered hulls for the requesting version.
# Stale volumes fall back to local distance transforms.
fields="$(cd .. && pwd -P)/grip-fields-v1"
if nice -n 16 env OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 CUDA_VISIBLE_DEVICES=-1 \
    "$HOME/code/TRELLIS.2/.venv/bin/python" -B Tools/Forge/contact_fields.py --warm "$fields" --reserve-gib 25
then
    if [[ ! -e GripFields && ! -L GripFields ]]; then
        ln -s ../grip-fields-v1 GripFields || echo 'Grip fields unavailable, using original solver' >&2
    fi
else
    echo 'Skipped optional weapon cache, using original solver' >&2
fi
cd ..
if [[ "$4" == --stage ]]; then
    echo "Staged $d"
    exit 0
fi
if [[ -e forge && ! -L forge ]]; then echo "A different workspace occupies forge" >&2; exit 1; fi
ln -s "$d" ".next-$$"
mv -Tf ".next-$$" forge
echo "Ready: $(readlink forge)"
EOF
