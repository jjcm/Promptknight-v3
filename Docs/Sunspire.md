# Grand Sunspire and the ridge paths

[Watch the 2:06 tour](../Proof/Validation/Island/088/Sunspire.mp4) · [Explore all 60 rooms](../Proof/Validation/Island/088/GrandSunspire.html) · [Compare 70 views](../Proof/Validation/Island/088/Sunspire.html) · [Test results](../Proof/Validation/Island/088/Sunspire.json)

The silent film follows the road from Goldwind through the hotel to the rooftop clock. It has ten chapters. Jump to **0:26** for the postcard stairs, **0:52** for the music salon, **1:14** for the fish fountain or **1:51** for the four planets.

Download either HTML file and open it in a browser. Each works offline. In the room guide, choose a floor and click a room on the plan. Select **Cutaway** to see how the two staircases connect. In the comparison, drag the divider across a scene or use the arrow keys to move between cameras. All views come from Unreal. The comparison starts at the first playable hotel in `757948e` and ends at `ded0e48`.

The hotel is in Goldwind, 915 m north and 401.25 m east of map centre. Follow the tall HOTEL sign to the taxi shelter. The brass sunrise sculpture marks the south entrance. Each side has a reception desk, a stairwell and a route to every room. Cross the gallery to change towers. Both stairs reach the pool and the clock.

The [floor plan](../Source/PromptsNight/NightSkyhotel.cpp) uses centimetres relative to the front steps. The main entrance faces north. The first eight storeys have six rooms apiece and the top three have four. Twenty-eight of the 60 rooms have balconies. Each room has one possible chest location. The two roof locations bring the total to 62. Loot rolls independently each match with a minimum of one chest in the building.

### Taxi approach

Follow the illuminated SUNSPIRE sign uphill. The spur on the north side climbs 25 m from the dirt road to the taxi shelter. The [twelve control points](../Tools/Art/relief.py) set the turns and the grade. The height bake checks both collision triangles at half-metre intervals across the shoulders. The [curve](../Source/PromptsNight/NightSkyDrive.inl) also clears space for the cars, sets tyre grip and tells the map and footsteps where to put dirt. The terrain shader uses the signed distance from the bend to paint wheel marks.

Look for the clipped [camellias](../Source/PromptsNight/NightSkyBotany.inl) on the two entrance aprons. The white flowers mark the taxi stand and the pink ones mark the sculpture. Aim at the enamel planter to take out both trees in a long bed. The corner trees each have their own planter.

### Read it from the road

Both HOTEL signs use raised cream letters with brass edges. At 254 m, each letter takes up about 17 pixels in a 1600 × 900 view with a 75° horizontal field of view. We widened the O and lengthened the arms of the E to keep the name readable from both approaches. Up close, look along the edge to see the two rows of bulbs and the three arrows under the L. The stair landing behind the sunrise holds the last print in the gallery.

### Check-in

From the taxi shelter follow the woven stars under the SUNSPIRE marquee. Turn at the large compass on the carpet for the stairs. Both [front desks](../Source/PromptsNight/NightSkyWelcome.inl) have a short passage between the marble worktop and the key cabinet. Enter through the gap beside the brass bell cart. Look for the EXIT lettering on the back of the marquee to find your way out again.

Follow the brass floor numbers on the way up. Each arrow sits on a square that matches the [runner](../Source/PromptsNight/NightSkyStairs.inl) on that flight. The compass rose on the landing picks up both carpet colours. Look through the brass fans in the railing to see the frosted glass lights under the stairs. Look for LOBBY at the bottom and ROOF at the top.

### The postcard stairs

Take the north stairs one floor up, then climb the next half flight. Look up from the brass arrows to find Tea Terraces in the morning light. A different [travel poster](../Source/PromptsNight/NightSkyPostcards.inl) hangs at each turn through floor nine. The paintings follow all eight regions, including the steam train on Snowcap Ridge and the hotel itself in Goldwind Downs. Cross to the south staircase to see each place at dusk.

The gallery hangs on the inside of each vertical HOTEL sign. Try shooting a poster, then look back from the street. The whole sign goes with it. The numbered stair signs still work because they hang on the short walls.

### Cabana decks

Take either stair to the landings 11.4 or 22.8 m above reception. Each level opens onto a sun lounge, a tea terrace, a palm court and a card room. Look for the scalloped awnings. The brass compass in each niche marks the turn back to the gallery. The stepped roofs can take a glider landing, with cover below and a clear lane along the stairs.

### The guest windows

From the chessboard look for the [sunrise medallions](../Source/PromptsNight/NightSkyRelief.inl) between pairs of amber lamps. Their enamel changes colour at the setbacks. On balcony floors the lamps sit higher on the wall. A row of nine diamonds below a window marks a raised sill.

The brass lintel and fan stop below the next floor. Where a balcony projects over a window, the cornice ends on either side of its slab. The room and balcony meet exactly 12.8 m from the centre line. Breaking the balcony removes the whole platform, including the strip just outside the door.

Look down for a water lily between the brass diamonds and a bowl of flowers on one side. From the street, look for the spreading wings on the railing. A row of bronze rays under the deck points to its lamp.

### Suites and salons

Try the garden side of the ground floor for the music salon. You can see the soundboard through the raised piano lid. Try a shot under the open edge, then raise your aim to hit the lid. The keyboard spans A0 to C8, with 52 white and 36 black keys. The cello and gramophone each provide separate cover.

Look up in the [suites](../Source/PromptsNight/NightSkyRooms.inl) to spot eight light designs. A stepped row of lamps marks the concierge. Brass latticework crosses the library lights. The kitchen has two rows of frosted glass over the worktops, and the café pairs two round lamps.

Across the gallery, look for the brass desk bell, key cabinet and porter's trolley in reception. The next bedroom has bedside lamps, a writing desk and a wardrobe. The library shelves have real recesses with a solid backing. Look for a small armillary beside the books. Upstairs, an open typewriter faces the chaise. The coloured carpets and stone inlays stay behind after the furniture breaks.

Turn into room 202 just up the stairs. Follow the lantern past the massage table towards the blue tiled bath. Each of the seven spas has a folding screen with a brass sun, a working spout and a floating lily. Above the baths the [mountain triptych](../Source/PromptsNight/NightSkyPrint.inl) shows sunrise on the lower floors and dusk higher up. Both scenes are drawn directly onto the wall.

### Sun Café

In the [kitchen](../Source/PromptsNight/NightSkyDining.inl) across from the porter’s room you can see breakfast in progress. Follow the copper pans past the herb pots to the range. The counter faces the centre aisle on both sides of the gallery, even where the plan is mirrored. Across from the salon the espresso machine faces the tables. The [menu](../Source/PromptsNight/NightSkyLetters.inl) hangs over the bar. Both it and the kitchen cabinets break with the walls supporting them.

### Sunset

At the top of either staircase turn east towards the [sunburst](../Source/PromptsNight/NightSkyBar.inl). You can run behind the sign, between the shelves and the counter, or along both ends of the bar. The [cloth parasols](../Source/PromptsNight/NightSunshade.h) share their shape and sloped collision with the ice cart below. Both are high enough to run beneath. The bar stools are separate pieces of cover. Follow the red and ivory chairs past Sunset and the blue chairs past the pool. A shot just above a cushion passes through to a raised backrest. Each [recliner](../Source/PromptsNight/NightSkyLounger.inl) shares its support with the roof directly underneath. Try opening an escape route by breaking the bottle shelves and leaving the counter intact.

### The compass rose

Climb to the roof from the taxi side and the red N will be at your feet. Walk towards the blue S on the far side of the clock and the pool will be on your right. The [inlay](../Source/PromptsNight/NightSkyMeridian.inl) has 60 minute marks, including 12 gold diamonds. Its two outer arcs split at the seams of the four roof panels over the guest rooms. The approach paths meet in the centre slab.

### Ten past ten

The [clock tower](../Source/PromptsNight/NightSkyhotel.cpp) rises 16.8 m above the roof. Stand at any of the four faces. The long hand reaches the second hour mark and the short one sits just above the ten. The hands are fixed. At eye level the two signs facing the stairs point to Sunset in amber and the pool in turquoise. From the bar or pool, look for a stair symbol on each side of the star. North takes you towards the taxi stand and south takes you towards the sculpture.

Look above the illuminated lantern for four planets on a tilted jade ring. From the ridge the sun at their centre makes the hotel easy to spot at dusk.

The masonry, lantern, mast and the centre of the sun stop shots. You can fire through the open rings. The [clock test](../Source/PromptsNight/NightConstruction.cpp) checks 104 shot paths from four sides with the tower intact, after breaking the tower or its support, and after rebuilding.

### Roof pool

Take the west deck past the blue chairs. The [pool](../Source/PromptsNight/NightSkyPool.inl) and the courtyard fountain share a [water material](../Tools/Art/Basin.ush). The two basins use the same time of day as the ocean. A signed coordinate in the surface mesh locates the rim and selects a circle or rectangle. The water can show moving sky and tile patterns without rendering the scene a second time.

The [jets](../Tools/Art/Spray.ush) carry a different material. Each nozzle has a direction and a flight time. The stream thickens near the crest of its arc, then narrows as it falls. At the surface the drops follow short gravity arcs and the broken rings spread and sink. Removing the source panel also removes these effects.

### Garden courts

Look out from the west balconies for a chess problem. White can end the game in a single move. The [board and fountain](../Source/PromptsNight/NightSunCourts.cpp) sit on opposite sides of the ground floor. There is a running lane along both windows. Follow the blue and green borders of the promenade for a complete circuit past the taxi stand and the winged sunrise sculpture. The ranks of chess pieces leave narrower paths. The stone rim around the fish makes a low step up to the fountain tier.

### What breaks with what

* Across from each desk, the two bronze herons share one pool. A shot through the spray passes between them. Break a bird to stop its jet or take out the bowl to lose the whole fountain.
* The arch carries the canopy, its lamps and both sides of the sign. Break the canopy first and the arch and pier lights stay up.
* The stair rises in two flights around a landing. Lose the lower flight and the landing takes the return flight down with it. The floor number stays up until its own wall goes.
* The cart and the two luggage stacks break separately. A low shot through the rope hits the desk. Take out the desk and the same shot hits the rear cabinet.
* Shoot out a floor and the lamps underneath it go with it. On floor eight the upper storey steps inward by half a suite. Two slabs cover each room there. Break one and only its half of the ceiling goes.
* Break the kitchen island and the plates and cutting board go with it. The rack of pans is suspended independently. Breaking the slab upstairs drops the rack, including where the tower narrows.
* The piano, lid, pedals, score and bench share a health pool. In a study you can take out the drinks cart, lamp or desk independently of the sofa. Destroying the floor removes the room's remaining furnishings.
* Each tub, folding screen, towel rack and massage bench breaks separately. The paper lantern hangs from the ceiling, clear of the furniture. The planter blocks low shots and its leaves let bullets through.
* Each of the four stools and two parasols breaks with its own half of the roof. The counter and shelves span both roof slabs. Each stays in place until it takes enough damage or loses both supports.
* Shoot a window pier and the matching trim, curtain rail, folds and tiebacks leave with that bay. The balcony, floor and adjoining rooms stay usable. A shared partition carries both faces of the panelling and the travel prints on either side.
* Break the balcony and its railing goes too. A lost bedroom floor also drops its unsupported bay, the balcony and any chest resting there.
* Shoot the cabana posts to remove that roof. Its benches and the seating inside break separately. Each potted palm and flower bowl has its own health. If the slab goes, all its fixtures come down too.
* The pergola beams and the striped parasol can support a landing. The benches survive a lost pergola. Break the parasol to leave the ice cart behind, or destroy the cart and take both out at once.
* Each of the 21 chess pieces breaks separately. The gilded fish has its own health, including the stream from its mouth. Break the fountain tier to drop the statue and stop the jets. The basin and floating lilies stay until their own base breaks.
* The two gateway piers have separate health. Take out either pier and the sign comes down with it. Shoot the nameboard directly to leave both lanterns standing. The two planted urns break separately.
* Shoot the clock from any side. The pedestal, four dials, thin horizontal bands and cap all share one health pool. Break the clock and the roof stays intact. Break the centre slab under it and the clock falls too. The roof test checks cover and the clear space between the rings after each change.
* Each HOTEL sign hangs from three piers. Take them out from the top down and the sign stays up until the lowest mounting breaks. Its twin across the hotel stays in place.
* The eight forecourt lamps have independent health. A shot through a broken lamp can reach the pavement. Destroy the pavement to take out its fixtures, including the taxi shelter on the north side.
* Damage and room paths use the same coordinates on all clients. Draw details never add gameplay objects on just one platform.

### Checks on the 0.8.8 build

[The results](../Proof/Validation/Island/088/Sunspire.json) cover game code at `ded0e48`. The hotel has 1,008 panels and 2,698 collision bodies. All 120 approaches to guest rooms passed, along with 17,940 checks of what breaks, what stays and what comes back after a reset. Cars completed all 54 runs up and down the taxi road without a collision.

In a private match with 98 bots, a Linux host and a Windows guest landed on the roof, shot out the clock and broke through the floors to reception. Both players saw the same marker, traded a shotgun and shells, finished 23rd and returned to the same party. We ran both clients on one Linux machine, with the Windows build under Wine and DXVK. We still need a native Windows playtest.

On an Apple M2 Ultra, the remodel had little effect on the 7,920 frames in the [editor comparison](#compare-two-builds). Median GPU time looking at the hotel fell by 0.14 ms in the first pair of runs and rose by 0.06 ms in the second. At the distant north camera, the renderer omitted 516,897 of 1,109,604 triangles across the sampled components of the intact hotel. Close and scoped views kept all of that detail. See [distant detail](#distant-detail) for the image comparisons.

### Checking an edit in Unreal

Run from the project root after building the Mac editor target with `bash Tools/ue.sh editor`. This example runs the independent panel, terrace, garden, gate and entrance checks. The garden checks sweep a player capsule across both sides of the hotel, land it on both kings, both fountain levels, two pergolas, the match clock, the parasol and the ice cart, then verify collision before and after breaking and restoring each sculpture. The terrace checks trace the lip, centre and post of every roof, move a full capsule down each running lane and break and restore the roof and its supporting floor independently. Set `-NightCache` to a distinct label for each run.

```sh
bash Tools/ue.sh exercise -NightSandbox -NightCache=spirecheck -nullrhi -NoSound \
  -NightSkin=sol -NightSeed=324 -NightLimit=200 -NightHz=60 \
  -NightCheck -NightConstruction -NightSunspire
```

The destruction test probes both sides of every balcony doorway. It verifies the supporting floor before a hit, after the balcony breaks and after the building resets. The furniture test clears two capsule lanes in each room. It fires across the piano at two heights, breaks every instrument group separately and retests the rooms after restoring the damage log. The rooftop test lands a player on each of 24 canvas panels, tests all five aisles and checks which parts survive a broken slab. A second test removes the slab above each hanging fixture in turn. It checks the matching lamps, range hoods, pan racks and cup shelves, then verifies their collision on reset.

The [sign test](../Source/PromptsNight/NightConstruction.cpp) fires through the centre and near both edges of each HOTEL letter panel. It traces the steps of the chevron and the narrowing arc of the half sun. Bullets should hit metal and pass through the open corners, beside the rails, above the crown and below the tip. Then it takes out one support at a time. Watch for shots that stop in empty air after the sign falls, or hit the landing through the intact sign. The 16 picture frames on the back get their own checks from the stairs.

The stairs test follows three lines up each flight and across every turn. All 198 paths must clear the 80 cm wide capsule. It breaks and restores all 44 flights, 22 turns and 22 signed walls. On either side of each flight a low shot must hit the railing and a high shot must clear it. Removing the flight opens the lower shot too.

The ceiling test checks each half against the support directly above it and inspects the actual trim vertices when rendering. It then breaks all 62 supporting slabs one at a time. Six rooms have a seam up the middle.

The reception checks sweep six lanes per entrance, including both turns behind the counter. The lobby pool checks fire at four heights on each bird, including a shot between the legs. They check the animated surface and both jets through six separate breaks and resets. They break the desk, cabinet, cart, luggage, marquee, arch and floor in separate trials. To check the animated materials as well, repeat the command without `-nullrhi`. This checks that the rendered pool and fountain sections actually hide and return with their supports.

Look for `Night check completed OK` and the counts in the log. The editor can exit successfully even if a check reports a failure. Replace the last flag with one of the following to run each test separately.

| Option | What to look for |
| --- | --- |
| `-NightMeasureLots` | Checks each side of all 60 rooms, capsule clearance through doors and 120 entrance paths. It then stocks every socket and tests the island paths. The log includes triangles, bodies and panels per landmark. The hotel is kind 68. |
| `-NightRehearse -NightRouteTimes` | Moves bots into and out of rooms, including the crossovers to the roof. Long routes have their own timings. |
| `-NightDemolish` | Runs two demolition rounds. Requires identical damage counts and verifies falling loot and the surviving neighbours. |
| `-NightCopperRoofs` | Checks roof collision at Coppergate before destruction, after destruction and after a reset. |

To drive the bend, replace `-NightConstruction -NightSunspire` with `-NightGarage -NightSunDrive`. From a standing start the driver uses only throttle and steering. It stops measuring just before the taxi canopy. Each direction gets a one, two and four seater at three speeds and three frame rates. Check `Saved/SunDrive.csv` for the nearest survey marker distance, wheel contact, health and traction. All 54 passes must reach the end with full health and no collisions.

To review framing, install FFmpeg and run `.venv/bin/python Tools/Art/sunspire_tour.py --name spire01 --rushes`. The contact sheet is under `Saved/Tests/Sunspire/spire01`. Pick another name and remove `--rushes` for a continuous camera tour. The 50 shots take you from the turnoff to the hotel, up past the HOTEL sign and through the rooms to the clock and its four planets.

### Open all 60 rooms

The [floor guide](../Tools/Art/sunspire_guide.py) records the working Unreal model, then packages the images into one offline page. Choose a fresh name and build the editor target first. The bind step needs `cwebp`.

```sh
.venv/bin/python Tools/Art/sunspire_guide.py shoot rooms01 --label "$(git rev-parse --short HEAD)"
.venv/bin/python Tools/Art/sunspire_guide.py bind rooms01
```

Open `Saved/Tests/Sunspire/Album/rooms01/GrandSunspire.html`. The plan points north to the right to fit both staircases on screen. Floors 2–9 have paired dawn and dusk posters. Select Dusk, then tap the right arrow to compare both paintings of the same place. On the roof, choose Inlay to find the compass rose. Choose a floor, then click a room number. The left and right arrows move between views. The up and down arrows change floors. Escape returns to the floor plan. Camera names are linkable, for example `#Suite106` and `#Deck09West`.

The offscreen developer survey temporarily hides the upper panels for plans and cutaways. It leaves structural supports, collision and damage untouched. The guide checks the log for each cut and requires every panel to return before recording the room views. The numbering follows `GuestFloor`, `RoomType` and `SuiteDoor` in [NightSkyhotel.cpp](../Source/PromptsNight/NightSkyhotel.cpp). Update the camera list with the model if you change the footprint.

### Matching camera positions

To compare two versions, build both editor targets first. Keep the current [camera list](../Tools/Art/sunspire_views.json) unchanged for both passes. The older project needs the same survey reader and camera coordinates as the new one. Choose fresh output names for each comparison. The last step requires `cwebp` in your path.

```sh
.venv/bin/python Tools/Art/sunspire_album.py shoot early --project /path/to/earlier/checkout --label earlier
.venv/bin/python Tools/Art/sunspire_album.py shoot latest --label current
.venv/bin/python Tools/Art/sunspire_album.py bind early latest
```

Open `Saved/Tests/Sunspire/Album/latest/Sunspire.html` offline. Drag the divider, use the arrow keys to change views or select Before and After for a full frame. The page includes both sets of images and their camera names. Copy the link after choosing a view to return to it on this device.

### Distant detail

Run `.venv/bin/python Tools/Art/sunspire_detail.py --name distance01` to compare 11 camera positions, each with intact panels, two damage patterns and restored panels. The Mac editor renders everything once with the original unfiltered mesh and once with normal distance filtering. Both runs use a fixed seed and 1600 × 900 frames. Use `--compare` to repeat the analysis on saved frames.

The report in `Saved/Tests/Sunspire/distance01/Detail.json` counts each visible component with removable details once per sampled frame. It checks that close and scoped cameras retain their detail. It measures image differences across the whole view and in a central crop. These triangle counts exclude other buildings and other passes. They do not measure frame time.

### Ridge survey

This survey covers 0.8.8. See [cliffs and ravines](Cliffs.md) for the reshaped ridges, playable shelves and zipline routes in 0.8.9.

[The 54 crossings](../Proof/Validation/Island/088/Routes.json) compare the base atlas with the relief overlay. Each route starts and ends on opposite sides of a hand-drawn ridge, near its highest point. The two endpoints are reachable in **both** maps. The search measures 3D walk distance, rejects squares if either ground triangle is steeper than 46°, and never cuts across a blocked diagonal. It ignores buildings, jumping, vehicles and gliders.

For these targeted crossings the median walk grew by **40.8%**. Of 54 routes, 38 grew by more than a quarter. The largest walkable region still contains **98.825%** of walkable terrain cells. These figures describe the selected ridges. They cannot predict average travel time in a match.

1. Edit [the ridge coordinates](../Tools/Art/relief.json) in metres. The [generator](../Tools/Art/relief.py) protects the rail bed, existing buildings, through roads and shoreline. It levels a hotel shelf and tests the grade along the northern approach.
2. Run `.venv/bin/python Tools/Art/relief.py --survey` to preview the height and supply changes in `Saved/QA/Relief088`. Keep protected strips intact. Use `--publish` to write both binary overlays, the shared plot definition and drive markers into the project.
3. Run `.venv/bin/python Tools/Art/relief_reel.py` to check the overlays in Content and build the route comparison and survey cameras. The earlier preview uses smoothed point gradients. This route comparison checks both collision triangles.
4. Run the construction and bot tests again. The supply planner considers more locations than it places. The editor log reports the number of eligible sites after clearance and spacing checks.

### Measuring frame time

Run `.venv/bin/python -IB Tools/Art/sunspire_pacing.py --name pace01` on a quiet Mac with the editor built. Choose a fresh name for each capture. Add `--replay` to verify a saved report from the raw traces. For a quick check of the measurement setup, use `--trial` with another name. The independent parser tests run with `.venv/bin/python -IB Tools/Art/test_sunspire_pacing.py`.

The [test](../Tools/Art/sunspire_pacing.py) loads the same map four times, first at full detail, then twice with adaptive trim, then full again. It turns off the game's frame cap in the sandbox, verifies the resolution scale and records engine timings without screenshots. Each run visits six viewpoints three times at 1600 × 900. For each 90-frame view it drops the first 30 frames and the last five to keep camera cuts out of the measurements. The timing report covers 3,960 frames.

In `Saved/Tests/Sunspire/pace01/Pacing.json`, each timing pair is the median and 95th percentile in milliseconds. The GPU number comes from Unreal's RHI frame timer. Compare the change in the wide views against the same change at the door, in a bedroom and through a scope, where all details stay visible. The final table compares runs two against one and three against four. Negative values mean the adaptive version took less time. If pairs disagree or noise in the controls is similar, report an inconclusive result.

### Compare two builds

To measure the cost of the hotel remodel, use a second checkout with its own built editor and game content. The first hotel in `757948e` needs the timer from `9c79ded`. The following commands create a fresh comparison copy, bring over just that instrumented file, then run both builds from the current checkout. Run the commands on a Mac with the same engine and project dependencies in both directories.

```sh
git worktree add --detach ../Sunspire-before 757948e
git show 9c79ded:Source/PromptsNight/NightExercise.cpp > ../Sunspire-before/Source/PromptsNight/NightExercise.cpp
(cd ../Sunspire-before && bash Tools/ue.sh editor)
bash Tools/ue.sh editor
.venv/bin/python -IB Tools/Art/sunspire_pacing.py --name remodel01 --versus ../Sunspire-before
.venv/bin/python -IB Tools/Art/sunspire_pacing.py --name remodel01 --versus ../Sunspire-before --replay
```

The benchmark uses each build’s default drawing settings. It runs the earlier version, the new one twice, then the earlier one once more. Ten views face the hotel. The two controls look away from it, from the same positions and with the same lenses as the two wide views. This yields 7,920 measured frames. The replay checks the project paths, camera coordinates, render scale, frame ranges and GPU readings before comparing the recalculated report to the saved copy.

The two entries in `paired_median_ms_after_minus_before` show the change in median frame time in the first and second pair. The `above_control_ms` field subtracts the change in the two views facing away from the hotel. Look for agreement between pairs, and check the 95th percentiles per camera for isolated stutters. These are measurements of a stationary editor view. Player movement, combat and GPU hardware can all change the result.
