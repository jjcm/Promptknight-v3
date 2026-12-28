#!/usr/bin/env bash
# Convert the chosen Unreal poster frame into the two runtime texture formats.
# Render via NIGHT_WIDTH=2560 NIGHT_HEIGHT=1440 bash Tools/ue.sh exercise \
#   -NightExercise=poster -NightOut=poster -NightSandbox -NightLimit=55
set -euo pipefail
cd "$(dirname "$0")/../.."
frame="Saved/Shots/$1/Lobby2.png"
test "$(magick identify -format '%wx%h' "$frame")" = "2560x1440"
mkdir -p Content/Splash
magick "$frame" -alpha off -type TrueColor -depth 8 -strip -resize 960x540 BMP3:Content/Splash/Splash.bmp
magick "$frame" -alpha off -type TrueColor -depth 8 -strip -resize 1920x1080 PNG24:Content/Ink/Cover.png
magick identify Content/Splash/Splash.bmp Content/Ink/Cover.png
