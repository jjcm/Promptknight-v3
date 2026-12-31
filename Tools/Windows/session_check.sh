#!/usr/bin/env bash
# Run with two source files on stdin (tar) in a disposable UE build container.
# No mounted profile, game files, network or production credentials.
set -euo pipefail
umask 077
[[ -e /.dockerenv && $HOME = /home/nonroot && $(id -u) != 0 ]] || { echo 'Use the disposable Windows build container.' >&2; exit 2; }
base='C:\AutoSDK\HostWin64\Win64'
vc="$base\VS2022\14.44.35207"
sdk="$base\Windows Kits\10"
headers="$sdk\Include\10.0.26100.0"
libs="$sdk\Lib\10.0.26100.0"
export INCLUDE="$vc\include;$headers\ucrt;$headers\um;$headers\shared"
export LIB="$vc\lib\x64;$libs\ucrt\x64;$libs\um\x64"
export WINEDEBUG=-all VSCMD_SKIP_SENDTELEMETRY=1
work=$(mktemp -d)
cd "$work"
tar -xf - Tools/Windows/session_smoke.cpp Source/PromptsNight/Windows/NightWindowsSession.h
wine "$vc\bin\Hostx64\x64\cl.exe" /nologo /W4 /WX /EHsc /std:c++17 /MT Tools/Windows/session_smoke.cpp Advapi32.lib
test -s session_smoke.exe
for dir in extracted moved updated; do
    mkdir "$dir"
    cp session_smoke.exe "$dir/PromptKnight.exe"
    chmod 0555 "$dir" "$dir/PromptKnight.exe"
done
test ! -w extracted
tag=$(od -An -N8 -tx1 /dev/urandom | tr -d ' \n')
run() {
    echo "session check $1 $2"
    (cd "$1" && wine PromptKnight.exe "$2" "$tag")
}
run extracted empty
run extracted save
# Let Wine flush the user profile and shut down. Relaunch from an unrelated folder.
timeout 10s wineserver -w || { wineserver -k && timeout 10s wineserver -w; }
run moved restore
run updated replace
run extracted replaced
run updated remove
run moved empty
run updated remove
run extracted invalid
run updated remove
run moved empty
test "$(find extracted moved updated -type f | wc -l)" = 3
echo 'Session checks passed with separate processes and read-only install folders'
