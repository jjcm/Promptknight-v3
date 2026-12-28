#!/bin/bash
# Encode a row of matched, unaltered Unreal captures. Pose generation and fitting
# are always on Sabin. This script only assembles the captured viewport pixels.
set -euo pipefail
cd "$(dirname "$0")/.."
label="$1"; action="$2"; rate="$3"; count="$4"; dest="$5"; shift 5
mkdir -p "$(dirname "$dest")"
args=()
for role in "$@"; do
  prefix="Saved/Review/$label/${role}_${action}"
  test -s "$(printf '%s_%05d.png' "$prefix" "$((count-1))")"
  args+=(-framerate "$rate" -i "${prefix}_%05d.png")
done
filter=''
concat=''
if (( $# > 1 )); then
    frame_width=$((1600*9/9/$#))
    frame_width=$((frame_width-frame_width%2))
    for ((i=0; i<$#; i++)); do
        filter+="[$i:v]crop=$frame_width:900:(in_w-$frame_width)/2:0[v$i];"
        concat+="[v$i]"
    done
    args+=(-filter_complex "${filter}${concat}hstack=inputs=$#:shortest=1[cast]" -map '[cast]')
fi
ffmpeg -nostdin -hide_banner -loglevel error -y "${args[@]}" -frames:v "$count" -an \
    -c:v libx264 -threads 6 -crf 15 -preset fast -pix_fmt yuv420p -movflags +faststart "$dest"
test "$(ffprobe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 "$dest")" = "$count"
