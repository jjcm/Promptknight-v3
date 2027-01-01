# Driving and wind checks

Run from the game root in a Mac Development checkout with the island content. Use fresh output names for new runs. The QA routes drive the existing pawn, controller, vehicle and pickup code in a private sandbox.

```bash
bash Tools/ue.sh editor
run_island_check() {
    local tag="$1"
    shift
    bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightFly -ShowHud \
        -NightSkin=sol -NightSeed=1324 -NightHz=30 -NightLimit=6000 -NoVSync \
        -NightOut="$tag" -NightCache="$tag" "$@"
}
```

## Roofs and chests

```bash
run_island_check mill -nullrhi -NightRampCheck -NightAuditLoot -NightSeats=1 -NightExpectBreak
run_island_check wide -nullrhi -NightRampCheck -NightAuditLoot -NightSeats=4 -NightApproach=-12 -NightExpectBreak
run_island_check rail -nullrhi -NightRampCheck -NightAuditLoot -NightSeats=2 -NightRampNoRail -NightExpectBreak
run_island_check spent -nullrhi -NightRampCheck -NightAuditLoot -NightRampSpent -NightExpectBreak
run_island_check slow -nullrhi -NightRampCheck -NightAuditLoot -NightRunup=1 -NightCoast -NightExpectIntact
run_island_check short -nullrhi -NightRampCheck -NightRunup=450 -NightExpectIntact -NightExpectSplit
run_island_check jump -nullrhi -NightRampCheck -NightRunup=500 -NightExpectBreak -NightExpectSplit
run_island_check bank -nullrhi -NightRampCheck -NightAuditLoot -NightSeats=2 -NightRunup=850 -NightCoast -NightExpectBreak -NightExpectSplit -NightRampTrace
run_island_check brake -nullrhi -NightRampCheck -NightRunup=900 -NightRampAbort -NightExpectIntact
run_island_check turn -nullrhi -NightRampCheck -NightAuditLoot -NightRunup=1500 -NightRampTurnAway -NightExpectIntact
run_island_check retry -nullrhi -NightRampCheck -NightRunup=350 -NightRampRetry -NightExpectBreak -NightExpectSplit
```

The check finds the ramps from the island collision geometry and loft sockets. It starts the car 900 cm back by default. `-NightOffset` shifts the line in centimetres toward the chest. `-NightApproach` turns the approach in degrees. `-NightCoast` omits Shift. Use `-NightSeats=1`, `2` or `4` and change the fixed rate in the helper for a wider sweep.

The host sends the signed one-based pavilion index and launch flag in the same serialized field as the motor timestamp. Losing the first call costs one update if the next one arrives. Drivers see **JUMP** for a positive index and **SHORT** for a negative one. Zero clears the call. A car already doing 40 km/h on a clear line can get a call up to 1.2 seconds before the ramp, within 22 metres of the foot.

For shorter starts the host projects speed at a line 1.25 metres before the ramp. It uses the current forward acceleration and allows for falling torque. The ordinary projection looks ahead 0.34 seconds with a 5% reserve. With Shift held and more than 0.55 seconds of boost left, the host looks 0.55 seconds ahead with a 9.75% reserve. A strong launch can be called up to 0.65 seconds ahead if the charge covers that window and projected speed is at least 3% above the threshold. Marginal jumps and stops keep the shorter decision window. Both direct and forecast speeds use the 40 km/h threshold, rounding each to whole cm/s just as the motor snapshot does. Braking, turning away or losing speed can cancel a jump. Back down with **S** to retry a short run.

A fresh throttle press from rest after a long client frame gets up to 50 ms of drive time on that frame. The rest counts as idle time on the input clock. On a short approach the driver can start slowing before a packet arrives. The HUD and permission to break through always come from the host. Only a physical hit on the called structure can break it. Only the host applies damage and rolls loot.

A stalled driver can accumulate enough unacknowledged input to replay the whole climb in one frame. During an undecided approach the driver eases predicted forward travel when the bumper is within 0.2 seconds of the lip. A call releases that limit on the next driver tick. Multiple motor updates in the same tick cannot bypass it. Brakes and steering remain available. The host never waits for a reply. A sufficiently long outage can still leave the driver without advance notice.

The remote driver can temporarily hide the linked pieces and replay the lift at the crossing. An unconfirmed preview expires in 0.75 seconds. The host's launch on that same ramp keeps the pieces hidden until the damage log catches up. A new island restores the original collision.

`-NightExpectSplit` checks a stationary, undamaged car against an intact roof or a successful launch at 60 km/h or faster with all panels removed. The bank test puts the two-seater close to the minimum exit speed. On the steepest landings, repeated hull contact must still let gravity bring the wheels down. Check that the landed count matches the through count at 24, 30, 60 and 120 Hz. Set the helper's frame limit to at least 23000 for the 120 Hz run. The brake test cancels after a positive call. The turn test steers off line and requires the call to clear before the ramp, while still moving forward. Only then does it brake. The retry test hits the sill, backs down, then accelerates again. `Ramp call` reports the first call of each attempt. `entry` in the route line is a separate speed sample about two metres before the ramp.

Look for a final `Ramp result` and one `Ramp route=` line per attempt. The basic break check requires the car to clear the roof without taking damage, exit faster than 8.5 m/s and land with the car intact. Add `-NightExpectSplit` to enforce the higher exit speed and announced outcome. The log gives the first loss of car health in centimetres along the line from the ramp foot. A value of -1 means the car took no damage. Look for rising ground before committing to a long jump. The check requires the loft floor to survive, all linked parts to go and other chests to stay closed. Each stocked case must leave two reachable items, including on a second attempt to open it. The spent run opens the chest before the car boards and checks that only the original two drops remain.

For a replay, choose a stocked index from the route log. This example uses the Tea Terraces line. Add `-NightRampTrack` for the trackside camera or `-NightRampLoot` for the chest camera. Inspect the frames under `Saved/Shots`.

```bash
run_island_check flight -NightRampCheck -NightAuditLoot -NightRampSlot=3 -NightRunup=2700 \
    -NightRampFilm -NightFront=1 -NightExpectBreak
python3 Tools/check_salvage.py millnet --port 23704 --lag --delay 85 --ramp 3
python3 Tools/check_salvage.py race --port 23705 --lag --delay 85 --ramp 5 --contested
python3 Tools/check_salvage.py near --port 23706 --lag --delay 140 --ramp 3 --runup 500 --render --timing
python3 Tools/check_salvage.py hold --port 23707 --lag --delay 140 --ramp 3 --runup 350 --stop
python3 Tools/check_salvage.py cancel --port 23710 --lag --delay 140 --ramp 3 --brake --render --timing
python3 Tools/check_salvage.py react --port 23718 --lag --delay 140 --ramp 3 --runup 480 --brake --reaction-ms 200 --rates 45 30 --render --timing
python3 Tools/check_salvage.py stall --port 23708 --lag --delay 200 --ramp 3 --runup 450 --stop --hitch --render --timing
python3 Tools/check_salvage.py lift --port 23716 --lag --delay 200 --ramp 3 --runup 500 --hitch --render --timing
python3 Tools/check_salvage.py late --port 23709 --lag --delay 200 --ramp 3 --runup 500 --late-wear --hitch --render --timing
```

The network check uses a listen host and a remote driver on loopback. On a jump both must see the broken parts, an intact deck and no chest collision. The ordinary run requires two settled drops from the car. On the second line a bot can beat the buggy to the lid. `--contested` requires the bot to open it, at least one of its two item IDs to be collected, and both peers to see exactly the unclaimed count. The check fails if the bot loses the race. Both runs require exactly one roll. For both a jump and a stop the headless guest first predicts a break without any action by the server. It must see collision return before pressing the accelerator. The stop test then requires the rail to remain solid throughout the drive. Add `--render` for a flight still in a separate run.

Use `--timing` to suppress the screenshot hitch. On a committed run both peers must record the same call before either reaches the rail or canopy. The audit gives the interval to contact on each peer’s simulation clock. It also reports `shared_lead_ms`, measured from the later call to the earlier contact using the two log timestamps on the same machine. Both checks require a positive margin. This checks the game tick used by the HUD. Rendering and monitor delay are separate. `--stop` requires a full second stationary with throttle held, no damage, no broken components and no roll on that socket.

With `--brake` the remote driver releases the accelerator and boost and presses Space as soon as the positive call arrives. Both peers must see the brake acknowledged, the jump cancelled and the car stopped for a second. The case and roof must stay intact. Contact with the rail is optional. The drawn car must retreat less than 40 cm from its furthest point, even if the resting positions agree. Use `--reaction-ms 200` to keep driving for at least 200 ms after the call. The driver reports the actual time to input. This test expects a successful cancellation. A late press can still arrive after the host has committed the strike.

The 39 km/h limit on a short run keeps held throttle below the launch threshold. It does not apply during braking or reverse. A remote driver can see JUMP for several frames after pressing the brake while the host already sees SHORT. Both continue using the same braking curve and a rising hit cannot launch while a brake or reverse input is active.

The first drive input from rest aligns the idle host clock to the driver’s press when there is no queued input. Without that step, the 150 ms input queue limit could move a throttle press earlier than the timestamp used in replay. Garage checks cover clocks on either side of the press, repeats and braking through timestamp rollover. The host still runs the full physical approach.

With `--hitch` the driver stalls for 335 ms before the first throttle tick. Both processes slow down during the approach. The log must show the initial long tick plus at least five more driven frames taking 80 ms or longer. With `--late-wear` the client holds the island updates for 1.25 seconds after a preview. Look for `confirmed before wear` after the original timeout. The collision must stay off, all linked panels must still show their original health in the simulation, and the actual damage must eventually arrive. In either case a backward correction of 40 cm or more during the crossing fails the test.

To check frame timing, repeat the same start with `-NightHz=24`, 30, 45, 60, 90, 120 and 144. Compare the first call by route. Try 470 and 480 cm with boost, then 810 through 840 cm in 10 cm increments without boost. The wheels move at the final speed of each step. Splitting an accelerating step shortens the distance covered. The forecast accounts for that difference while the car accelerates, leaving the actual sweep and speed alone. The garage check exercises unequal subdivisions, slowing down and reversing.

Use `--boundary` near the unboosted threshold. W stays down without Shift. Either initial call is valid, and both peers must agree before contact and meet the full checks for that outcome. Use `--rates HOST DRIVER` to vary the frame caps. The guest must stay at rest for a second even when it replays a fractional throttle step against a solid rail. Use a seed with a sealed case on the chosen roof and check for other players before interpreting a failed stop.

```bash
python3 Tools/check_salvage.py slowguest --port 23711 --lag --delay 200 --ramp 9 --seed 4568 --runup 810 --rates 60 24 --boundary --timing
python3 Tools/check_salvage.py slowhost --port 23712 --lag --delay 140 --ramp 4 --runup 820 --rates 30 120 --boundary --timing
```

## Practice map

The practice car normally aims straight through the ramp. If it faces an uphill grade over 100% between 30 and 62 metres past the toe, the lineup can turn up to 16 degrees towards gentler ground. It checks both sides, keeps the start clear of obstacles and falls back to the straight approach. The car still uses the same steering, jump and collision rules as a match. Check `Night practice line` for the run-up and turn, and `Night practice landing` for the car's health on touchdown.

Use a full reset between seeds. Leave the practice session running between jumps so that the next press must find a fresh roof and retire just the previous course car.

```bash
bash Tools/ue.sh exercise -NightSandbox -NightExercise=practice -NightFly -ShowHud \
    -NightSkin=sol -NightSeed=1324 -NightHz=30 -NightLimit=6000 -NoVSync \
    -NightOut=roofs -NightCache=roofs -NightPracticeJump -NightPracticeLaps=3
```

The rendered check alternates **J** with a click on the map button, boards and drives each buggy, brakes on landing and gets back out. Inspect `Jump0Map`, `Jump0Start` and `Jump0Flight` in `Saved/Shots/roofs`. Add `-nullrhi` and set the lap count to the number of intact ramps for a full sweep using the keyboard and the button action. Look for both `Night practice jumps passed` and `Night practice passed` after the temporary locker returns to a regular Solo drop. Run the same command with `-NightWallRun` in place of the two jump switches to cover the other practice trips.

## Bounceberries and air

```bash
for bearing in 29.45 119.45 -150.55; do
    run_island_check "gust${bearing//[.-]/}" -nullrhi -NightUtilityCheck -NightChain \
        -NightWindLaunch -NightBearing="$bearing" -NightBoosts=1
done
run_island_check chain -nullrhi -NightUtilityCheck -NightChain -NightBoosts=3
```

The first three launches start in the same part of Goldwind Downs. Compare the logged wind, launch speed, actual next-frame velocity and landing. The click starts a short wind-up. Check heading and wind at the actual impulse, as the player keeps moving until impact. Keep moving for all three. Even with a zero forward impulse a player can steer in the air. Try three throws in the same field to see the band move between clicks. Remove `-nullrhi` and add `-NightChainFilm` for a rendered pass.

## Atmosphere

For matched lighting checks, use the same view, seed and front. Compare Quality with and without `-NightClearAir` in Development. Try `-NightFront=1` for sun, `2` for sunset and `7` for a fog bank. Check sky transitions above the island and keep the same sight lines on Balanced and Performance. Those two presets retain height fog with the volume disabled. The regional tint and shafts alone do not change what bots can see.

In Video settings, try changing the eight atmosphere switches with a display mode change. Revert should undo all eight. Apply them on their own and check they survive a restart outside the sandbox.

- Disable volumetric fog on Quality. Check the low mist in Moonlit Marsh and the distant mountain silhouettes. Switch to Balanced and back to confirm the saved preference returns.
- Face the setting sun between trees. Switch sun shafts off and check that the glare disappears while the sky keeps its colour.
- Approach a tea house at dusk. Disable lantern light while a nearby lantern lights the ground. Check that the spill vanishes, the paper panes stay lit and the light returns when enabled.
- Turn off airborne detail among petals, then visit Goldwind Downs. Petals should clear immediately. The gold wind ribbons and storm edge should remain visible. With detail on, stand still and look for low waves of chaff between gusts.
- Check a rooftop kettle at a tea mill and a chimney at a ski chalet. Break the supporting panel and check that the steam or smoke disappears.
- Turn in place, sprint, slide, ride a cable, drive and launch with a Bounceberry. Speed trails should respond to movement, leave the reticle clear and stay hidden while aiming and zooming out. Turn off speed trails and repeat with airborne detail on, then reverse the switches.
- Compare **Scenery details** on and off at a tea house in the evening. Look for the windows warming independently, the swinging sign, flags, laundry and fallen petals. Break the supporting walls and check the decorations disappear with them.
- For breath, tracks, startled birds and a drive on sand, run the offscreen sights exercise with `-NightSandbox -NightUtilityCheck -NightExercise=sights -NightSeasons -NightHz=30`. Check the log for `Seasons flock over` on the shot with scenery enabled and its absence with scenery disabled. Add `-NightCloseDetails` for a close camera or `-NightPlain` to disable scenery details and deep tracks. Short-lived ordinary tracks should remain. Use `-NightFront=8` in the sandbox survey for accelerated dusk.
- Cross a region boundary at ground level. Check that the colour changes gradually and stays stable when turning in place or aiming. Compare with biome color off and check that high flyovers stay neutral.

## Water and sound

On a stocked survey with `-NightSandbox -NightStocked=1324 -NightBanks`, require zero wet chest sockets and zero wet trunk footprints across a nonempty forest. This checks all room locations before the random draw matters. Check the dry banks on foot and the shallow wade inside each channel. Listen for the brook dying out on approach to a house. Check both signs of a bend. At the Goldwind turn (119625, 86625), look for a sandy inside bar and broken darker shelves facing it. Steeper and colder banks should show less sand. The surveyed terraces and basins are cut into the same height samples used by collision. Check both snow falls and the Blossom Wood fall, especially the foam at the bottom and the join between a steep stream and a flat lake. Each run should show a rocky source and stretches of whitewater. Three lakes spill toward the sea. The ravine ends in a closed lake.

The bank audit covers ordinary loot. Sunken chests use a separate one-in-four roll per island on a flat shelf under 69–85 cm of water. Their small surface ring disappears when opened. Check the Rare gun and second pickup are both above water with `-NightUtilityCheck -NightLakeChest`. Tree and harvest placement changes require the matching network build.

Run a loopback squad with `python3 Tools/check_salvage.py lake12 --waters --seed 12 --port 23721 --lag --delay 85 --render`. Use a new tag per run. Seeds 12, 13, 14 and 15 select Snowmelt, Goldwind Downs, Moonlit Marsh and Blossom Wood respectively. Omit `--render` for headless checks. The test stages the players and inventory after landing, then uses guest input and checks the five impacts against the server within 3 cm. The guest opens the island's own chest and takes both drops. When several reachable items are within 2 cm of the nearest distance, prefer the lower item kind (weapon before ammo), higher tier, lower variant and then world position. Standing on the chest's centreline exercises this rule.

| Survey | X | Y | Look for |
|---|---:|---:|---|
| Snowline | -132000 | 40125 | Ice shelves and whitewater |
| Blossom Wood | -132750 | -21000 | Wider reach below the bend |
| Goldwind Downs | 127875 | 91500 | Reeds and grass clearance |
| Moonlit Marsh | -14250 | 150375 | Green tidal creek |
| Mushroom flats | -80960 | 134695 | Lily pool |
| Outer flats | -79720 | 142750 | Second pool |
| Melt outlet | -158250 | 29250 | Flare west and interrupted surf |
| Marsh outlet | -14250 | 156750 | Tidal fan looking north |
| Downs outlet | 134250 | 95250 | Oblique join looking northeast |
| Closed ravine | -126375 | -31500 | Level pool confined by the hillside |

At the three sea outlets, check the flare from above and from the beach. Look for the surf turning along both banks, a slower broken wavelet at the sand, and the offshore current disappearing over submerged ground. The moving water uses a dithered mask like the paths, so also check movement with temporal antialiasing. The still material keeps the same mesh and a harder join.

Turn **Scenery details** off or add `-NightPlain` to a stocked sandbox survey. Moving crests, refracted gravel and animated wave normals should disappear, leaving the same water and bank geometry. To rebuild the material use `NIGHT_ART=Art/brook.py bash Tools/ue.sh assets`. This avoids changing where players think they can cross.

Run the same sights exercise described above with `NIGHT_MIXDOWN=1` and `-NightRadioGate` without any recording flag. Observe score, radio, score in that order. For a separate survey recording, use `NIGHT_MIXDOWN=1`, `-NightHear`, `-NightBounce=Brook` and `-NightListen=20`. Use a fresh alphanumeric bounce name. The log gives voice states and input levels once per recorded second. Check that callers are sparser on the mountain than in the grass, and that the sea swells at the shoreline.

Run the generator test from the root with assertions enabled. An optional output path writes a 45-second mono 24 kHz signed 16-bit raw score test. Listen for changes at 8, 16, 24 and 32 seconds as speed rises, a rival approaches, combat intensifies and the music settles in the marsh.

```sh
c++ -std=c++20 -O2 -I Source/PromptsNight Tools/Sound/check_canopy.cpp -o Saved/check_canopy
Saved/check_canopy
```
