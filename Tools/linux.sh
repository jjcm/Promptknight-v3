#!/usr/bin/env bash
# Build the native Linux game and cook Vulkan data on a Linux host.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ "$(uname -sm)" != "Linux x86_64" ]]; then
    echo "Run this script on 64-bit x86 Linux." >&2
    exit 2
fi
ue="${UE_ROOT:?Set UE_ROOT to the extracted Linux Unreal Engine 5.9 directory}/Engine"
jobs="${NIGHT_BUILD_JOBS:-4}"
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
    echo "NIGHT_BUILD_JOBS must be a positive integer." >&2
    exit 2
fi
for tool in Build/BatchFiles/RunUAT.sh Binaries/Linux/UnrealEditor Binaries/Linux/UnrealPak; do
    if [[ ! -x "$ue/$tool" ]]; then
        echo "Missing Linux engine executable $ue/$tool" >&2
        exit 2
    fi
done
python3 - "$ue/Build/Build.version" <<'PY'
import json, sys
with open(sys.argv[1]) as source:
    engine = json.load(source)
with open('PromptsNight.uproject') as source:
    expected = json.load(source)['EngineAssociation']
if f"{engine['MajorVersion']}.{engine['MinorVersion']}" != expected:
    raise SystemExit(f"PromptsNight requires Unreal Engine {expected}")
PY
case "${1:-shipping}" in
  shipping|development)
    configuration=Shipping
    stage="$PWD/Saved/StagedBuilds"
    guard=()
    if [[ ${1:-} == development ]]; then
      configuration=Development
      stage="$PWD/Saved/Development"
      # Replacing a mounted pak while the remote QA game loads it can crash
      # the reader. Lock the stable project directory, never the replaced tree.
      guard=(flock --exclusive --nonblock --close -E 75 "$PWD")
    fi
    exec "${guard[@]}" "$ue/Build/BatchFiles/RunUAT.sh" BuildCookRun \
        -project="$PWD/PromptsNight.uproject" -noP4 -platform=Linux -clientconfig="$configuration" -stagingdirectory="$stage" \
        -map=/Engine/Maps/Entry -build -cook -stage -pak -iostore -compressed \
        -nodebuginfo -nobootstrapexe -unattended -ubtargs="-MaxParallelActions=$jobs" \
        -additionalcookeroptions="-NullRHI -NoCore -NoCrashReports -NoSound -NoSplash -NoFocus -corelimit=$jobs"
    ;;
  release) exec python3 Tools/check_linux.py ;;
  *) echo "Usage: $0 development|shipping|release" >&2; exit 2 ;;
esac
