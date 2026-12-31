# Rivals

Each bot is an ordinary server-controlled fighter with a small per-round memory. Its role comes from the match seed. A costume has no influence on the role. Every action reuses the current character motions, equipment, movement and interaction rules. No extra videos or rig clips are required.

## Roles

The percentages are the draw probabilities. A field of 99 bots usually differs from these exact proportions.

| Role | Share | Observable choices |
| --- | ---: | --- |
| Hunter | 20% | Investigates gunshots, closes the gap, prefers a shotgun up close. |
| Sniper | 12% | Searches for higher ground overlooking its route, crouches and keeps distance. |
| Rat | 13% | Waits in a room it just looted, watching an entrance for a few seconds. |
| Collector | 15% | Takes longer detours for chests, duplicates and high-tier weapons. |
| Daredevil | 14% | Goes farther for a car, boosts on straights and tries to intercept visible opponents. |
| Coward | 10% | Skirts distant fights, changes course away from gunfire and favors the safe edge. |
| Opportunist | 16% | Recognizes an exchange between two nearby shooters, hesitates and then pushes. |

## Decision rules

- A bot chooses between two plausible directions with a bias toward the nearer real player. It keeps the chosen destination until it arrives, gets blocked, or the storm changes the route.
- Vision checks range, view direction, posture and line of sight. Before shooting there is another visibility check. Aim delay, drifting error, projectile lead, bursts, reloads and occasional panic vary by encounter.
- On foot, bots add 38–175 ms to the firing interval after a Gavel or Horizon shot. Other guns that fire once per trigger press add 76–350 ms. The same deadline also applies if the bot switches weapons or tries to swing. Passengers use a separate timing rule.
- Hearing produces an uncertain location. Obstructions reduce the audible distance and increase angular error. A passing bullet gives a bearing. Squad callouts carry a recent sighting with a flank offset. None gives an invisible opponent a firing lock.
- About once a second the bot checks its local weather. Darkness and mist shorten long-distance sight. Rain and thunder mask distant shots. Crossing into the storm lowers both ranges further.
- An encounter at 40 HP or below gets one 50% retreat roll. Repeated damage cannot reroll it. A retreating fighter checks for physical cover and can spend its own Nectar. The next roll requires healing above the threshold.
- Entry routes use each room's actual authored doorways, floors and stairs. Every chest requires the same server reach and visibility checks as a human's. A blocked route can trigger jumping, mantling, opening a closed door, or hammering a breakable panel.
- Grounded rivals can slide evasively or down a grade. Mantling requires the regular ledge solver to find a lip and landing. Crouching in ambush and crouch strafing use the normal walk input to avoid accidentally entering a slide.
- A traveller stalled for at least 1.86 seconds can try a route around a new obstacle. The bot tests capsule clearance and walkable ground, remembers which side it chose, and walks the detour. After nine seconds of trying to move within the same small area, a second check abandons an unreachable destination and explores a wider path along the slope.
- A vehicle needs an available seat. Drivers use throttle, brakes, steering and boost through the normal vehicle simulation. A small set of forward box sweeps looks for obstacles and steep banks. Bot passengers can shoot. When the driver leaves they try a legal exit. A blocked door gets a short search once the rival reaches the car. The bot then resumes its route on foot. It can reconsider the parked car after a minute, when the car has moved, when a driver arrives or when it can board from its new position.
- The host indexes public events once per field. Supply drops use the final island geometry, including the cavern roofs. Each chosen site has to leave space for a standing player with a clear line to the latch at six of eight test positions. Healthy, armed rivals can approach visible drops, follow a marked caravan or use a station cable when the train is due. The public train timetable supplies a stop estimate. A hidden or locked reward remains unavailable.

## Teams

A 100-contestant solo match has no permanent bot alliances. In online party matches the bot squad size follows the largest human party, at most four. Squads launch in the same district and choose their own doors. A nearby member with a clear path can revive a downed teammate through the same checks as a player. Team wipes, solo scoring and the human roster remain separate from bot identity.

The caravan temporarily borrows up to three combatants from the existing field. A guard arriving with the caravan carries one common weapon from it. A late escort must already have a weapon. No guard respawns. The escort cannot down and revive its own members. The alliance ends when the event closes or eight fighters remain. Any surviving guards can then fight one another.

## Offline checks

Use an editor build. Run one process at a time with a new private directory and a unique tag. The following example tests driver and passenger behavior.

```sh
tag=botdrive01
dir="$PWD/Saved/QA/RivalLab/$tag"
mkdir -p "$dir"
bash Tools/ue.sh exercise -nullrhi -NightSandbox -NightExercise=sights \
  -NightRivals -NightBotDrive -NightSeed=1324 -NightHz=30 -NightFly \
  -NightLimit=220 -NoVSync -port=21301 -NightOut="$tag" -NightCache="$tag" \
  -UserDir="$dir/" -abslog="$dir/unreal.log" >"$dir/run.log" 2>&1
python3 Tools/Art/botwatch.py "$dir"
```

Use one additional flag per sights check. Keep `-NightRivals` for all of them.

| Additional flag | Exercise |
| --- | --- |
| None | Semi-auto follow-up timing and random draws, retreat probability, direction bias, physical cover and healing. |
| `-NightBotCrew` | Role distribution, party sizes, escort dissolution, hearing, vision, friendly fire, revives and squad wipe credit. |
| `-NightBotDrive` | Walk to a vehicle, driver and passenger boarding, passenger fire, boost, braking and both exits. |
| `-NightBotRam` | Steer off the centreline toward a visible target and deal collision damage. |
| `-NightBotTraverse` | A 219 cm barrier, a near miss, an evasive slide and recovery. |
| `-NightBotBypass` | Navigate around an uncharted solid wall too tall for the ledge solver. |
| `-NightBotParcels` | Check all seven drop sites with eight standing and line-of-sight tests per site. |
| `-NightBotMill -NightMillHeading=45` | Start at the tea mill stairwell and reach the street. Choose a heading in degrees. |
| `-NightBotShop` | Start unarmed at the Moon Steps market wall and escape the gap. |
| `-NightBotParking` | Walk away from an inaccessible car door, then recognize the car after it moves. |
| `-NightBotCargo` | Approach a released supply drop, wait for landing and collect contents. |
| `-NightBotTrain` | Ascend the cable, board a stopped coach, open its chest and return to the ground. |
| `-NightBotScrim -NightBotParty=4 -NightBotStudy` | A 162-second party stress test with 99 rivals plus a spectator. Set the time limit to 520. Party sizes 2–4 are supported. |

For a field observation, replace `-NightExercise=sights -NightRivals -NightBotDrive` with `-NightExercise=skipper -NightJourney -NightSkin=sol -NightBotStudy -NightTiming` and allow `-NightLimit=1280`. The report counts distinct bots per milestone. For example, a ram approach means the driver deliberately steered toward a visible opponent. It does not prove that the vehicle hit them.

`python3 Tools/Art/botwatch.py <run-dir> [more-run-dirs] -o <report.json>` accepts sandbox runs only. It checks the actual time step against `-NightHz`, rejects failed checks and missing success markers, and emits anonymous summaries. Run `python3 -B Tools/Art/test-botwatch.py` for the report tests. It requires one survivor in a completed solo match. Pass `--live` to inspect a field match in progress. Keep raw logs outside the public repo. Frame intervals are wall-clock measurements in the headless editor. They do not measure GPU frame time or predict packaged client FPS.

Add `-NightFieldTrace` to measure how long a rival stays within a 3 m square after gliding without shooting, taking damage or targeting an opponent. This catches navigation trouble and also counts some intentional pauses, such as waiting for an airdrop. A second metric checks for repeated switchbacks within a 13 m square when sprinting in at least 75% of samples. Adding `-NightBotBlock` to `-NightBotStudy` captures the goal, the blocking class and the reason for a wait every two seconds during a stop. These records are for local diagnosis only. A lookout, a train passenger waiting for the next stop, and a bot pressed up against a wall need different treatment.

## Packaged navigation checks

[Results for 0.7.0 and 0.7.1](../Proof/Validation/Island/Paths071.json) cover the same eight map seeds and forecast presets in both packaged Mac Development builds. A different seed was used for each forecast. Each game ran headless at a verified 30 Hz and finished with one survivor. These runs exercise gameplay only.

| Observation across eight matches | 0.7.0 | 0.7.1 |
| --- | ---: | ---: |
| Rivals activated | 792 | 792 |
| Found a weapon | 781 | 784 |
| Fired | 776 | 781 |
| Drove | 299 | 304 |
| Longest sprint in a 13 m square outside combat | 28 s | 17 s |
| Longest pause in a 3 m square on seed 8179 | 38 s | 14 s |

On seed 8179 one supply drop had been under a cavern and could not be opened from any of the eight approach points. Rechecking the full island after building the caves yielded 448 clear approach points across 56 drops. Two separate collection tests opened a landed chest in 24.53 seconds each, including its 23-second descent. The only pause longer than 20 seconds in the new field runs was a 29-second train wait on seed 12167. The platform, wait and zero steering signals all agreed. Shorter pauses still occur.

The packaged checks also cover eight exits from the tea mill, which took 3.40–4.37 seconds, three escapes from the market gap in Moon Steps, which took 7.40–7.46 seconds, and three blocked vehicle doors. The market and parking checks ran at 24, 30 and 60 Hz. A separate 100-slot squad exercise recorded 70 downs and 29 revives. A single pair of matches per seed cannot establish the effect on difficulty.

Reproduce both groups after building the Mac Development candidate. Pass `--game` to select another Development executable. Add `--read` to check a saved set again. Each group writes private logs and a numeric `results.json` under `Saved/QA/RivalLab/<tag>`.

```sh
python3 -B Tools/Art/botroutes.py launch01 checks
python3 -B Tools/Art/botroutes.py launch02 fields
```

## Observed results

These development checks ran offline in the Mac editor with `-nullrhi`. Each ran in a fresh local profile. They exercise authoritative gameplay. They do not test replicated presentation or public matchmaking.

| Scenario | Result |
| --- | --- |
| Retreat and wandering | 5,056 retreats out of 10,000 low-health episodes. No rerolls across 240,000 subsequent plans. Of 2,048 trips, 1,531 moved closer to a player and 517 took another direction. |
| Road loop | 862 samples over 2,451 m, every sample on pavement. Maximum centreline offset was 2.36 m. |
| Revive and wipe | A separated pair closed a 17.4 m gap, completed a 35 HP revive, then correctly credited a subsequent team wipe. Checked at 30 and 60 Hz. |
| Vehicle | Driver and passenger boarded, fired from the passenger seat, reached 116.8 km/h with boost and dismounted inside 10 m of the destination. Separate collision tests registered 120 damage at both 30 and 60 Hz. |
| Obstacles | A bot climbed 219 cm, slid after a near miss and resumed running at 24 and 30 Hz. At 30 and 60 Hz it went around a taller wall in a single detour. |
| Event loot | A hidden drop drew no response. The opened chest and pickup registered after landing at both 24 and 30 Hz. |
| Train | All eight cables passed capsule sweeps both ways. The bot used the lift, boarded, opened a chest and descended in 16.3–17.7 seconds. Tested at 24, 30 and 60 Hz across seeds 1324 and 444. |

### Solo

Each match below ran with one scripted pilot and 99 bots. Each finished with one survivor. Counts are distinct rivals. Contest counts a bot that pursued a public objective. The final column records the headless editor's median and 95th percentile wall time per frame while at least 75 contestants were alive. These observations include other local machine activity.

| Seed | Hz | Armed | Fired | Opened room chest | Crouched | Slid | Drove | Boosted | Contested | Frame p50 / p95 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1324 | 30 | 97 | 97 | 94 | 91 | 81 | 43 | 31 | 11 | 6.53 / 7.85 ms |
| 444 | 30 | 99 | 98 | 95 | 98 | 90 | 38 | 20 | 7 | 6.55 / 7.42 ms |
| 2760 | 24 | 98 | 97 | 95 | 94 | 88 | 35 | 23 | 5 | 8.21 / 9.46 ms |
| 72613 | 60 | 96 | 92 | 93 | 87 | 82 | 40 | 25 | 6 | 4.20 / 5.15 ms |

All seven roles exhibited their characteristic behaviour in each match. A rival boarded the train in three of four rounds. The solo traces contained no unscripted mantles. The obstacle and trios exercises cover mantling.

No bot stayed within a 3 m square outside combat for over 20 seconds. A previous seed 1324 trace had one bot sprinting within 13 m for 229 seconds. After the steering and detour changes the longest observed interval on a new run was 11 seconds. Seed 444 still showed one 21-second interval. Each run can take a different route, so these observations cannot establish that every stuck spot has been fixed.

### Squads

The following stress runs used 96 ordinary rivals divided into parties, three temporary guards and a spectator. The offline fixture simulates a party roster inside a 100-slot field. The regular online party capacity remains 32 contestants. These exercises ran for 162 simulated seconds each. Every half second at 30 Hz the test checked friendly targeting and whether a downed bot outlived its last standing squadmate. Reports count distinct bots that received a squad callout.

| Party | Seed | Downs | Revives | Reports | Drivers | Passengers | Fired as passenger |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 2 | 444 | 66 | 25 | 59 | 19 | 0 | 0 |
| 3 | 2760 | 68 | 19 | 58 | 21 | 4 | 0 |
| 4 | 1324 | 58 | 18 | 78 | 25 | 5 | 5 |

The trios trace also recorded one Daredevil mantling an obstacle on its own. Passenger fire in the squad trace registered 0.8 to 12.5 seconds after boarding.
