#!/usr/bin/env bash
# Copy the staged app. The binary Xcode built before cooking has no game paks.
set -euo pipefail
cd "$(dirname "$0")/.."
mode="${1:-Shipping}"
case "$mode" in
  Shipping) dest="Builds/PromptKnight.app" ;;
  Development) dest="Builds/Development/PromptKnight.app" ;;
  *) echo "Use Shipping or Development" >&2; exit 2 ;;
esac
staged=Saved/StagedBuilds/Mac
app="$staged/PromptsNight.app"
if [[ "$mode" == Shipping && -d "$staged/PromptsNight-Mac-Shipping.app" ]]; then
    app="$staged/PromptsNight-Mac-Shipping.app"
fi
check_app() {
    local root="$1"
    local info="$root/Contents/Info.plist"
    local content="$root/Contents/UE/PromptsNight/Content"
    local exe
    exe=$(plutil -extract CFBundleExecutable raw "$info")
    test -x "$root/Contents/MacOS/$exe"
    lipo -verify_arch arm64 "$root/Contents/MacOS/$exe"
    test "$(plutil -extract CFBundleDisplayName raw "$info")" = "PromptKnight"
    test -n "$(plutil -extract NSLocalNetworkUsageDescription raw "$info")"
    for suffix in pak utoc ucas; do test -s "$content/Paks/PromptsNight-Mac.$suffix"; done
    test ! -e "$content/Forge/client.py"
    cmp Content/Credits/Type.txt "$content/Credits/Type.txt"
    cmp Content/Splash/Splash.bmp "$content/Splash/Splash.bmp"
    for image in Content/Pointers/*.{tiff,png}; do cmp "$image" "$content/Pointers/${image##*/}"; done
    codesign --verify --strict "$root"
}
check_app "$app"
output=$(dirname "$dest")
mkdir -p "$output"
tmp=$(mktemp -d "$output/stage.XXXXXXXX")
copy="$tmp/PromptKnight.app"
ditto "$app" "$copy"
# Xcode derives CFBundleName from Unreal's configuration-specific target
# even with the correct display name in Info.Template.plist. Only change
# our ad-hoc copy. Keep the original bundle identifier and entitlements.
info="$copy/Contents/Info.plist"
if [[ "$(plutil -extract CFBundleName raw "$info")" != PromptKnight ]]; then
    signature=$(codesign -dv "$copy" 2>&1)
    grep -x 'Signature=adhoc' <<<"$signature" >/dev/null
    identifier=$(plutil -extract CFBundleIdentifier raw "$info")
    plutil -replace CFBundleName -string PromptKnight "$info"
    codesign --force --sign - --preserve-metadata=identifier,entitlements,requirements,flags "$copy"
    test "$(plutil -extract CFBundleIdentifier raw "$info")" = "$identifier"
fi
test "$(plutil -extract CFBundleName raw "$info")" = PromptKnight
check_app "$copy"
codesign --verify --deep --strict "$copy"
if [[ -e "$dest" ]]; then
    mkdir -p Saved/PreviousBuilds
    mv "$dest" "Saved/PreviousBuilds/$mode-$(basename "$tmp").app"
fi
mv "$tmp/PromptKnight.app" "$dest"
rmdir "$tmp"
echo "$dest"
