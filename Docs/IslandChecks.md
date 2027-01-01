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

The host puts the signed one-based pavilion index in the car's movement updates. Zero means no call. A positive index commits a jump, a negative one a stop. Once the car reaches 40 km/h on a clear line, the host can call it up to 1.2 seconds of travel before the ramp, within 22 metres of the foot. For short runs it estimates entry speed up to 0.34 seconds ahead at a line 1.25 metres before the toe. The projection uses current acceleration with a 5% allowance for torque falling off. A change of course, brake or loss of speed can disarm the jump. Only physical contact with that structure can remove panels or release loot. The driver can temporarily hide the linked pieces and replay the lift at the crossing. Only the host applies damage and rolls loot.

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
```

The network check uses a listen host and a remote driver on loopback. On a jump both must see the broken parts, an intact deck and no chest collision. The ordinary run requires two settled drops from the car. On the second line a bot can beat the buggy to the lid. `--contested` requires the bot to open it, at least one of its two item IDs to be collected, and both peers to see exactly the unclaimed count. The check fails if the bot loses the race. Both runs require exactly one roll. For both a jump and a stop the headless guest first predicts a break without any action by the server. It must see collision return before pressing the accelerator. The stop test then requires the rail to remain solid throughout the drive. Add `--render` for a flight still in a separate run.

Use `--timing` to suppress the screenshot hitch. Both peers must record the same call before their own first contact. The audit reports that interval in milliseconds on each peer's own clock. A same-frame call fails even if the eventual speeds agree. `--stop` requires a full second stationary with throttle held, no damage, no broken components and no roll on that socket.

## Practice map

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

The first three launches start in the same part of Goldwind Downs. Compare the logged wind, launch speed, actual next-frame velocity and landing. Heading and wind are sampled at the click, so alignment can vary slightly after the run-up. Keep moving for all three. Even with a zero forward impulse a player can steer in the air. Try three throws in the same field to see the band move between clicks. Remove `-nullrhi` and add `-NightChainFilm` for a rendered pass.

For matched lighting checks, use the same view, seed and front. Compare Quality with and without `-NightClearAir` in Development. Try `-NightFront=1` for sun, `2` for sunset and `7` for a fog bank. Check sky transitions above the island and keep the same sight lines on Balanced and Performance. Those two presets retain height fog with the volume disabled. The regional tint and shafts alone do not change what bots can see.
