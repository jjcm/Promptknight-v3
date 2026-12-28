#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
ue="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
uproject="$PWD/PromptsNight.uproject"
editor="$ue/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
action="${1:-editor}"
if [ "$#" -gt 0 ]; then shift; fi
common=(-NoSplash -NoCrashReports -NoEditorDomain -NoLiveCoding)
case "$action" in
  editor|game)
    target=PromptsNight
    if [[ "$action" == editor ]]; then target+=Editor; fi
    exec "$ue/Build/BatchFiles/Mac/Build.sh" "$target" Mac Development "$uproject" -architecture=arm64 -MaxParallelActions=6 -WaitMutex "$@" ;;
  grove) exec "$editor" "$uproject" -run=pythonscript -script="$PWD/Tools/Art/wildwood.py" -NightBakeWild -unattended -AllowCommandletRendering -RenderOffscreen -nosound -NoFocus -stdout -notinnerprocess "${common[@]}" "$@" ;;
  assets) exec "$editor" "$uproject" -run=pythonscript -script="$PWD/Tools/${NIGHT_ART:-materials.py}" -unattended -nullrhi -nosound -NoFocus -stdout -notinnerprocess "${common[@]}" "$@" ;;
  play) exec "$editor" "$uproject" -game -windowed -ResX="${NIGHT_WIDTH:-1600}" -ResY="${NIGHT_HEIGHT:-900}" "${common[@]}" "$@" ;;
  exercise)
    mixer=-NoSound
    if [[ "${NIGHT_MIXDOWN:-}" == 1 ]]; then mixer=-DeterministicAudio; fi
    exec "$editor" "$uproject" ${NIGHT_LEVEL:+"$NIGHT_LEVEL"} -game -RenderOffscreen -DefaultViewportMouseCaptureMode=NoCapture '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False' -NoFocus "$mixer" -unattended -unattendedscript -windowed -ResX="${NIGHT_WIDTH:-1600}" -ResY="${NIGHT_HEIGHT:-900}" -NoScreenMessages -stdout "${common[@]}" "$@" ;;
  capture) exec "$editor" "$uproject" -game -RenderOffscreen -DefaultViewportMouseCaptureMode=NoCapture '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False' -NoFocus -NoSound -unattended -unattendedscript -windowed -ResX="${NIGHT_WIDTH:-1600}" -ResY="${NIGHT_HEIGHT:-900}" -NightReview -NoScreenMessages -stdout "${common[@]}" "$@" ;;
  package|shipping)
    mode=Development
    if [[ "$action" == shipping ]]; then mode=Shipping; fi
    exec "$ue/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$uproject" -noP4 -platform=Mac -clientconfig="$mode" -architecture=arm64 -map=/Engine/Maps/Entry -ubtargs="-MaxParallelActions=6" -build -cook -stage -pak -unattended -additionalcookeroptions="-NoCrashReports -NoSound -NoSplash -NoFocus" "$@" ;;
  *) echo "Usage: $0 editor|game|assets|grove|play|exercise|capture|package|shipping"; exit 2 ;;
esac
