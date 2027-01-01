# Cliffs and ravines · 0.8.9

[Explore all 26 cliff ziplines](../Proof/Validation/Island/089/Lifts.html) · [Watch the midair catch](../Proof/Validation/Island/089/Catch.mp4) · [Compare eight cliff faces](../Proof/Validation/Island/089/Details.html?stage=morning#Mirror/Cut/split)

Open the map from a local checkout. Pick a pin, use the arrows to move between lines and switch from **Approach** to **Ledge** to see where you’ll land. Yellow pins group nearby rides. The photos and video are Unreal captures.

## Three routes to try

* **Summit.** Start on the green edge of Snowcap Ridge at Trailhead. Walk across the first shelf to Lantern, then climb via Belvedere, Cloud, Saddle and Pinnacle. The last landing leaves a short climb to the summit. Orchard and Spur offer a second approach.
* **Ravine.** Try Lookout in both directions. On the return, jump above the middle of the gully. The drop is about 80 metres. The cyan and gold stars around your character mark the protected fall.
* **Single lifts.** Look for the black and yellow posts. Fourteen lines around the island lead to isolated shelves or cross steep terrain. Check the landing for a chest before continuing.

Press **E** at either end or hold **E** as you pass a cable on foot or in the air. Use **Space** or tap **E** again to jump up from the trolley. Your velocity along the cable sets the new direction. Try jumping, turning in midair and holding **E** to catch the line on the way down. Staying aboard gives a small hop along the line even when you’re looking behind you. Both exits protect the first landing, including on the eight station lines. When the stars disappear, ordinary fall damage applies again.

![Eight views of the playable cliff faces in the Unreal client](../Proof/Validation/Island/089/Cliffs.webp)

## How the paths work

We used gameplay screenshots to guide the concept art for each biome. The major forms are [drawn into the terrain](../Tools/Art/relief.json). The [bake](../Tools/Art/relief.py) turns those contours into ramps, steep faces and shelves. The collision surface and the rendered cliffs use the same elevation data. Check a landing from the side as well as straight on. A shelf needs room to absorb the hop, turn and catch the return ride.

The [line list](../Tools/Art/mountain_lines.json) gives the lower and upper ends in metres. [Cable movement](../Source/PromptsNight/NightCable.cpp) handles boarding, free look and dismount. A blocked ride or a knockout stops the trolley without the intentional jump.

## What we tested

* [Walking routes](../Proof/Validation/Island/089/Routes.json). Across 54 crossings chosen to intersect ridges, 46 paths grew by more than a quarter compared with the base atlas. The median increase was 58.2%. The largest connected region contains 96.4% of walkable terrain cells. This terrain-only test excludes buildings, jumps, vehicles, gliders and ziplines. It measures the selected detours. It can’t predict average match travel time.
* **Mesh continuity.** The island test examined 218,776 boundary pairs. It reported zero seams, inverted triangles or invalid samples.
* [Rides and falls](../Proof/Validation/Island/089/Rides.json). The [movement test](../Source/PromptsNight/NightExcursionCheck.cpp) rode each of 34 lines both ways at 20, 30, 60 and 120 fps. Starting on the line and boarding at the posts gave 544 successful arrivals. Horizontal carry ranged from 1.32 to 2.40 m. After each set of rides we jumped from Lookout and then took an ordinary 18 m fall onto a slope. All 16 jumps cost zero HP. The next fall cost 22–23 HP.
* [Midair catches](../Proof/Validation/Island/089/Catches.json). Jump height ranged from 1.411 to 1.413 m across four frame rates. Each run passed 204 direction and release checks. All 31,077 eligible boarding positions worked on foot. At 175 ms simulated one-way delay with 15 ms variation and 2% packet loss, the guest caught the cable after 1.311 seconds. Host and guest placed the catch within 4 cm of each other.
* **Multiplayer.** With simulated one-way latency of 110 ms and packet loss, the ravine jump left 100 HP on host and guest. At 100 ms the station exit carried 2.01 m on the host and 2.03 m on the guest.

## Repeating the checks on a Mac

From the project root, with the [development environment](../README.md) installed, run the following against the existing terrain. Use fresh tags for the two multiplayer runs.

```bash
.venv/bin/python Tools/Art/relief_reel.py
bash Tools/ue.sh editor
bash Tools/ue.sh exercise -NightSandbox -NightCheck -NightConstruction -NightRockChecks -NightRockIsland -nullrhi
for hz in 20 30 60 120; do
  for approach in '' '-NightMastApproach'; do
    for route in '' '-NightStationRide'; do
      bash Tools/ue.sh exercise -NightSandbox -NightSeed=444 -NightLimit=1500 \
        -NightExercise=sights -NightExcursion -NightCliffRide -NightFly \
        -NightHz="$hz" -NightSkin=sol -nullrhi $route $approach
    done
  done
  bash Tools/ue.sh exercise -NightSandbox -NightSeed=444 -NightLimit=1500 \
    -NightExercise=sights -NightExcursion -NightCliffRide -NightFly \
    -NightHz="$hz" -NightSkin=sol -NightGripCheck -nullrhi
done
bash Tools/ue.sh exercise -NightSandbox -NightSeed=444 -NightLimit=1500 \
  -NightExercise=sights -NightExcursion -NightCliffRide -NightFly \
  -NightHz=60 -NightSkin=sol -NightBoardChecks -nullrhi
.venv/bin/python Tools/check_salvage.py cliffcatch --rejoin --lag --delay 175
.venv/bin/python Tools/check_salvage.py cliffjump --ravine --lag --delay 110
.venv/bin/python Tools/check_salvage.py stationhop --transit --lag --delay 100
```

When editing the terrain, preview it with `.venv/bin/python Tools/Art/relief.py`. Inspect the output in `Saved/QA/Cliffs089` before adding `--publish` to replace the project’s baked overlay. Rebuild the editor after updating generated code. Run `NIGHT_ART=Art/bedrock.py bash Tools/ue.sh assets` if you changed the cliff materials.
