#!/bin/bash
# Sweep real island ledges at 60 Hz. Run after building the Unreal editor.
# Set RAIL_REFERENCE to another project root with the instrumented older
# character code to include a matched low-wall comparison.
set -euo pipefail
cd "$(dirname "$0")/../.."
root="$PWD"
version="$(sed -n 's/^ProjectVersion=//p' Config/DefaultGame.ini)"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
tag="${1:-rails$(date -u +%y%m%d%H%M%S)}"
[[ "$tag" =~ ^[a-zA-Z0-9]+$ ]] || exit 2
mkdir -p Saved/Views
for plan in lowedges bigedges; do
    run="${tag}${plan}"
    extra=()
    if [[ "$plan" == bigedges ]]; then extra=(-NightHighVault); fi
    [[ ! -e Saved/"$run".log ]] || exit 3
    bash Tools/ue.sh capture -NightCheck -NightGarage -NightVaultScan -nullrhi \
        -NightOut="$run" -NightCache="$run" ${extra[@]+"${extra[@]}"} >Saved/"$run".log 2>&1
    grep -q "Night check completed OK" Saved/"$run".log
    cp Saved/"$run".csv Saved/Views/"$plan".csv
done
.venv/bin/python Tools/Art/rail_audit.py --prepare
audit=(--require-clear --out "Saved/${tag}.json")
run_course() {
    local build=$1 plan=$2 project=$3 job=$4 label=$2
    local flags=()
    if [[ "$plan" == tightest ]]; then
        label=$4
        flags=(-NightAimOver "-NightVaultGun=$5")
    fi
    local name="${tag}${job}"
    (
        cd "$project"
        [[ ! -e Saved/"$name".log ]] || exit 3
        [[ "$PWD" == "$root" ]] || cp "$root"/Saved/Views/"$plan".csv Saved/Views/
        bash Tools/ue.sh exercise -NightExercise=survey -NightSandbox -NightFly -NightSkin=kiko \
            -NightCache="$name" -NightLimit=9500 -NoLoadingScreen -NightTravel=all \
            -NightTravelPlan="$plan" ${flags[@]+"${flags[@]}"} -NightVault -NightFrameAudit -NightOut="$name" \
            -NightHz=60 -NoVSync -nullrhi -NightNoFrames >Saved/"$name".log 2>&1
        grep -q "Night crossing" Saved/"$name".log
    )
    audit+=(--run "$build" "$label" "$project/Saved/Shots/$name")
}
for plan in lowedges lowfocus bigedges bigfocus; do
    if [[ -n "${RAIL_REFERENCE:-}" && "$plan" == low* ]]; then
        run_course 0.3.16 "$plan" "$RAIL_REFERENCE" "old$plan"
    fi
    run_course "$version" "$plan" "$root" "$plan"
done
slot=0
for weapon in pistol smg rifle shell; do
    run_course "$version" tightest "$root" "aim_$weapon" "$slot"
    slot=$((slot+1))
done
.venv/bin/python Tools/Art/rail_audit.py "${audit[@]}"
echo "$root/Saved/${tag}.json"
