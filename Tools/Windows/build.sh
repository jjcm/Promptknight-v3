#!/usr/bin/env bash
# Build only from a dedicated UE Windows installation and a clean game-only
# checkout. Do not bind the Mac workspace, its Saved folder or an account home.
set -euo pipefail
case "${1:-shipping}" in
  shipping) configuration=Shipping; stage=StagedBuilds ;;
  development) configuration=Development; stage=Development ;;
  *) echo 'Usage: build.sh [shipping|development]' >&2; exit 2 ;;
esac
root=$(realpath "${NIGHT_GAME_ROOT:?Set NIGHT_GAME_ROOT to a clean game-only copy}")
engine=$(realpath "${UE_ROOT:?Set UE_ROOT to the Windows installation}")
jobs=${NIGHT_BUILD_JOBS:-6}
[[ $(uname -sm) == "Linux x86_64" && $jobs =~ ^[1-9][0-9]?$ ]] || exit 2
for item in Engine/Build/BatchFiles/RunUAT.bat Engine/Binaries/Win64/UnrealEditor-Cmd.exe Engine/Binaries/Win64/UnrealPak.exe; do
    test -s "$engine/$item" || { echo "Missing $item" >&2; exit 2; }
done
test -s "$root/PromptsNight.uproject"
for private in .env .git Server Saved/QA/Ops Content/Forge; do
    test ! -e "$root/$private" || { echo 'Use a separate build directory with only game files' >&2; exit 2; }
done
python3 -I - "$root" "$engine" <<'PY'
from pathlib import Path
import json,sys
project,engine = map(Path,sys.argv[1:])
version=json.loads((engine/'Engine/Build/Build.version').read_bytes())
label=json.loads((project/'PromptsNight.uproject').read_bytes())['EngineAssociation']
if label!=f"{version['MajorVersion']}.{version['MinorVersion']}" or version['Changelist']!=61469031:
    raise SystemExit("Engine version differs from the published Mac and Linux builds")
print('Windows Unreal',label,'CL',version['Changelist'],flush=True)
PY
docker_command=(docker)
if [[ ${PK_DOCKER_SUDO:-0} == 1 ]]; then docker_command=(sudo -n docker); fi
prefix=/home/nonroot/.local/share/wineprefixes/prefix/drive_c
image=promptknight/ue-autosdk:5.9-72777b0
mkdir -p "$root/Saved/WinBuildCache"
# The relay test holds a shared lock on the same game-only directory while
# Windows reads this stage. Keep the lock outside the build container.
guard=()
if [[ $configuration == Development ]]; then
    guard=(flock --exclusive --nonblock --close -E 75 "$root")
fi
exec "${guard[@]}" "${docker_command[@]}" run --rm --init --network none --cap-drop=ALL \
    --security-opt=no-new-privileges --shm-size=2g --memory=28g --cpus="$jobs" \
    --mount "type=bind,source=$engine,target=$prefix/UnrealEngine" \
    --mount "type=bind,source=$root,target=$prefix/project" \
    --mount "type=bind,source=$root/Saved/WinBuildCache,target=$prefix/users/nonroot/AppData/Local/UnrealEngine" \
    --env DOTNET_CLI_TELEMETRY_OPTOUT=1 --env DOTNET_NOLOGO=1 \
    "$image" xvfb-run -a bash -ec '
        # UE 5.9 only looks for 4.6.x by path, then queries registered SDKs.
        # Register our actual 4.8 kit in the disposable Wine prefix.
        wine reg add "HKCU\SOFTWARE\Microsoft\Microsoft SDKs\NETFXSDK\4.8" \
             /v KitsInstallationFolder /t REG_SZ \
             /d "C:\AutoSDK\HostWin64\Win64\Windows Kits\NETFXSDK\4.8" /f
        exec wine C:/UnrealEngine/Engine/Build/BatchFiles/RunUAT.bat "$@"
    ' promptknight BuildCookRun \
    -project=C:/project/PromptsNight.uproject -noP4 -platform=Win64 -clientconfig="$configuration" \
    -stagingdirectory="C:/project/Saved/$stage" -map=/Engine/Maps/Entry \
    -build -cook -stage -package -pak -iostore -compressed -prereqs -nodebuginfo -unattended -utf8output \
    -ubtargs="-MaxParallelActions=$jobs -NoUBA -NoXGE" \
    -additionalcookeroptions="-NullRHI -NoCore -NoCrashReports -NoSound -NoSplash -NoFocus -corelimit=$jobs"
