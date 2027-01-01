# Cliffs and ravines · 0.9.0

[Explore all 46 cliff ziplines](../Proof/Validation/Island/090/Lifts.html) · [Watch three rides and a midair catch](../Proof/Validation/Island/090/Traverse.mp4) · [Compare the earlier cliff faces](../Proof/Validation/Island/089/Details.html?stage=morning#Mirror/Cut/split)

Open the map from a local checkout. Pick a pin, use the arrows to move between lines and switch from **Approach** to **Ledge** to see where you’ll land. Yellow pins cycle through nearby rides. The 92 photos and four video chapters come from the 0.9.0 island in Unreal. Use **Watch rides** to jump to Firewatch, Avalanche, Indigo or the midair catch over the ravine.

## Three routes to try

* **Avalanche** climbs 144 metres up Snowcap Ridge. Look for the cable beneath the narrow peak. The ride takes a little over ten seconds.
* **Summit** begins on the green edge of Snowcap Ridge at Trailhead. Walk across the first shelf to Lantern, then climb via Belvedere, Cloud, Saddle and Pinnacle. A short walk takes you to the summit. Orchard and Spur offer a second approach.
* **Ravine** has four rides. Try Lookout in both directions. On the return, jump above the middle of the gully. The drop is about 80 metres. The cyan and gold stars around your character mark the protected fall.

Press **E** at either end or hold **E** as you pass a cable on foot or in the air. Use **Space** or tap **E** again to jump up from the trolley. Your velocity along the cable sets the new direction. Try jumping, turning in midair and holding **E** to catch the line on the way down. Staying aboard gives a small hop along the line even when you’re looking behind you. Both exits protect the first landing, including on the eight station lines. When the stars disappear, ordinary fall damage applies again.

![Avalanche rises from the snowy approach to the peak](../Proof/Validation/Island/090/AvalancheBase.webp)

## How the paths work

We used gameplay screenshots to guide the concept art for each biome. The major forms are [drawn into the terrain](../Tools/Art/relief.json). The [bake](../Tools/Art/relief.py) turns those contours into ramps, steep faces and shelves. The collision surface and the rendered cliffs use the same elevation data. Check a landing from the side as well as straight on. A shelf needs room to absorb the hop, turn and catch the return ride.

The [line list](../Tools/Art/mountain_lines.json) gives the lower and upper ends in metres. [Cable movement](../Source/PromptsNight/NightCable.cpp) handles boarding, free look and dismount. A blocked ride or a knockout stops the trolley without the intentional jump.

Keep chests clear of the boarding areas. At Firewatch, a chest could intercept **E** on the approach. The [placement pass](../Source/PromptsNight/NightTrailSupplies.inl) now reserves six metres around the lower post and the deck length plus five metres at the upper end. The movement check also tests potential chest locations that stayed empty in the current match.

## What we tested

* [Walking routes](../Proof/Validation/Island/090/Routes.json). Across 54 crossings chosen to intersect ridges, 46 paths grew by more than a quarter compared with the base atlas. The median increase was 58.2%. The largest connected region contains 96.4% of walkable terrain cells. This terrain-only test excludes buildings, jumps, vehicles, gliders and ziplines. It measures the selected detours. It can’t predict average match travel time.
* **Mesh continuity** passed across 156,572 boundary pairs on 3,431 terrain tiles. The island check reported zero seams, inverted triangles or invalid samples.
* The [movement test](../Source/PromptsNight/NightExcursionCheck.cpp) rode 46 cliff lines and eight rail lines in both directions at 20, 30, 60 and 120 fps. Starting on the line and boarding at the posts gave [864 successful arrivals](../Proof/Validation/Island/090/Rides.json). Horizontal carry ranged from 1.32 to 2.49 m. After each set of rides we jumped from Lookout and then took an ordinary 18 m fall onto a slope. All 16 jumps cost zero HP. The next fall cost 22–23 HP.
* The [boarding and catch checks](../Proof/Validation/Island/090/Catches.json) covered 48,844 eligible positions for each of three loot seeds. All passed. Jump height ranged from 1.411 to 1.413 m across four frame rates. Each run passed 324 direction and release checks.
* We simulated network traffic with 15 ms of variation and 2% packet loss. At 175 ms of one-way delay the guest caught the cable after 1.312 seconds. The host registered the catch 22 ms later and 3 cm farther along. With 110 ms of delay both clients showed 100 HP after an 81 m jump. At 100 ms the station exit carried 2.03 m on the host and 2.01 m on the guest.

## Repeating the checks on a Mac

From the project root, with the [development environment](../README.md) installed, run the following against the existing terrain. Use fresh tags for the three multiplayer runs.

```bash
.venv/bin/python Tools/Art/relief_reel.py
bash Tools/ue.sh editor
bash Tools/ue.sh exercise -NightSandbox -NightCheck -NightConstruction -NightRockChecks -NightRockIsland -nullrhi
for hz in 20 30 60 120; do
  for approach in '' '-NightMastApproach'; do
    for route in '' '-NightStationRide'; do
      bash Tools/ue.sh exercise -NightSandbox -NightSeed=444 -NightLimit=3800 \
        -NightExercise=sights -NightExcursion -NightCliffRide -NightFly \
        -NightHz="$hz" -NightSkin=sol -nullrhi $route $approach
    done
  done
  bash Tools/ue.sh exercise -NightSandbox -NightSeed=444 -NightLimit=3800 \
    -NightExercise=sights -NightExcursion -NightCliffRide -NightFly \
    -NightHz="$hz" -NightSkin=sol -NightGripCheck -nullrhi
done
for seed in 444 1324 9824; do
  bash Tools/ue.sh exercise -NightSandbox -NightSeed="$seed" -NightLimit=3800 \
    -NightExercise=sights -NightExcursion -NightFly \
    -NightHz=30 -NightSkin=sol -NightBoardChecks -nullrhi
done
.venv/bin/python Tools/check_salvage.py cliffcatch --rejoin --lag --delay 175
.venv/bin/python Tools/check_salvage.py cliffjump --ravine --lag --delay 110
.venv/bin/python Tools/check_salvage.py stationhop --transit --lag --delay 100
```

When editing the terrain, preview it with `.venv/bin/python Tools/Art/relief.py`. Inspect the output in `Saved/QA/Cliffs089` before adding `--publish` to replace the project’s baked overlay. Rebuild the editor after updating generated code. Run `NIGHT_ART=Art/bedrock.py bash Tools/ue.sh assets` if you changed the cliff materials.
