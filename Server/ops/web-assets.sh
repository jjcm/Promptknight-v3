#!/bin/bash
set -eu
cd "$(dirname "$0")"/../..
out=Server/site/assets
mkdir -p "$out"
cp Content/Type/{Reef-Bold,Reef-Medium,BarlowCondensed-ExtraBold}.ttf Content/Credits/Type.txt Content/Pointers/{Arrow,Ready}.png "$out/"
cp Content/Ink/Brand.png "$out/"
cwebp -quiet -q 96 -alpha_q 100 Content/Ink/Wordmark.png -o "$out/wordmark.webp"
for key in sol sumi dash kiko kite guest_fox guest_ice guest_mango guest_bulk guest_pea guest_tide guest_lagoon;do
    cwebp -quiet -q 91 -alpha_q 100 Content/Ink/"$key.png" -o "$out/$key.webp"
done
render="Saved/Shots/webposter41/Lobby2.png"
if [[ -f "$render" ]];then
    for width in 1170 1952 2880;do
        cwebp -quiet -m 6 -resize "$width" 0 -q 88 "$render" -o "$out/harbor-$width.webp"
    done
fi
cwebp -quiet -q 89 -m 5 -resize 1400 0 Proof/Combat/Ammo.png -o "$out/island.webp"
cwebp -quiet -q 89 -m 5 -resize 1400 0 Proof/Combat/Lobby.png -o "$out/lobby.webp"
if [[ -f Proof/Validation/Timing/Cricket/Runtime.mp4 ]];then
    ffmpeg -loglevel error -y -ss 0.18 -i Proof/Validation/Timing/Cricket/Runtime.mp4 -vf scale=1040:-2 -c:v libx264 -profile:v high -threads 4 -preset medium -crf 21 -an -movflags +faststart "$out/cricket.mp4"
    ffmpeg -loglevel error -y -ss 0.18 -i Proof/Validation/Timing/Cricket/Runtime.mp4 -frames:v 1 -vf scale=1040:-2 -q:v 2 "$out/cricket.jpg"
fi
