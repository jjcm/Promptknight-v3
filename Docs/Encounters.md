# Boss and satellite trials

Solo and multiplayer matches use the same server-controlled encounters. Island practice skips them. Build with `bash Tools/ue.sh editor`. For a separate development-only walkthrough, use

```sh
bash Tools/ue.sh play -NightSandbox -NightExercise=sights -NightBoss=0 -NightManual -NightRealtime -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightLimit=1200
```

Press E within 2.3 m of a defeated boss with a clear sightline. The first successful claim takes both rewards. The signature replaces its matching model or occupies a free slot. A full bag without a match leaves the reward available. Dropped signature guns retain their profile. A new medallion replaces the previous passive.

| ID | Area | Supervisor | Signature | Passive |
|---|---|---|---|---|
| 1 | Blossom Wood | Ranger | Longleaf, seven-round marksman rifle | Owl samples moving enemies within 100 m after 15 uninterrupted seconds still. The snapshot lasts 3 seconds. |
| 2 | Goldwind Downs | Outrider | Spur, rapid SMG | Hare adds 10% sprint speed with zero sprint drain. |
| 3 | Snowcap Ridge | Warden | Gatehouse, tight twelve-pellet shotgun | Tortoise restores one shield per second to 50 after a 10-second delay. |
| 4 | Mirror Flats | Captain | Broadside, one-shot launcher using pistol art | Stag cuts drain by 33% and adds 50% recovery speed. |
| 5 | Tea Terraces | Ascendant | Zenith, low-recoil rifle | Crane increases jump launch speed by 11.8% and halves fall damage. |
| 6 | First active dish | Signal Chief | Sideband, fast-reload SMG | Stealth |
| 7 | Second active dish | Watch Officer | Downlink, low-kick rifle | Stealth |

The match seed draws three distinct ordinary bosses from the first five entries. None has a map marker. A 24 m dish stands in each of the eight regions. Two sites are selected without replacement, preferring locations at least 25 m inside the first destination. When the first contraction ends, Stage 2 reveals both stars and the supervisors descend from 58 m. Unselected dishes stay dormant. A star retires when the reward is collected. The two Stealth emblems grant the same forecast and do not stack. The white ring remains the public destination. Gold shows the destination after that, calculated with the same seed just after stage closure. The final stage has no further forecast.

Ordinary medallions publish a red star on the shared chart every ten seconds, rounded to a 60 m grid. Stealth skips this broadcast. Only the owner receives the equipped passive and Owl contacts. Hold **Tab** to check the medallion and its map visibility in the header.

## Networked squad check

Use a fresh tag and free UDP port per run after building the editor.

```sh
python3 Tools/check_salvage.py rangerpair --port 19500 --hunt 1
python3 Tools/check_salvage.py signalpair --port 19300 --hunt 6 --render
python3 Tools/check_salvage.py watchpair --port 19400 --hunt 7 --lag --delay 85
```

The host and guest run separate processes on loopback. The temporary exercise forms a duo in a 100-contestant match, supplies rifles and a guest stack of three Bounceberries, and stages positions. The guest throws once. Both players must launch and land at full health and shields. For the satellites the host advances the storm clock to two seconds before closure. Both players must deal damage, then the guest sends the claim twice. Check both process logs and audit.json under Saved/Tests/Salvage for each tag.

Three automated duos passed on Fukuoka with seed 1324. Each had a listen host, a separate guest and 98 bots. The guest threw one Bounceberry and kept two. All six landings finished at 100 HP and 100 shield. Both players damaged each boss. A repeated guest claim left the guest with the signature and medallion and the host without the medallion.

| Encounter | Host + guest damage | Guest result |
|---|---:|---|
| Ranger | 1,297 + 1,003 | Longleaf and Owl. Both processes saw a public signal within 11 seconds. |
| Signal Chief | 1,065 + 1,035 | Sideband and Stealth. The rendered guest map showed the Stage 3 forecast in Stage 2. |
| Watch Officer | 1,260 + 840 | Downlink and Stealth under 85 ms one-way delay, 15 ms variation and 2% packet loss. |

These were staged encounters with fixed gear and positions on loopback. The satellite tests advanced the storm clock and checked for an empty signal list at claim time. Earlier runs with incomplete exits or mismatched ports are excluded. The harness verifies the host port before connecting. Human coordination and full-match balance remain open.

The following standalone exercises use separate fixtures. The focused encounter freezes other contestants and uses a scripted rear shooter. Relay team orders in the traffic study are experimental and stay outside regular matches.

## Reproduction

Use a fresh output tag per capture. ID 0 follows the first drawn ordinary boss. IDs 1–5 prefer that boss when drawn and otherwise follow the first draw. IDs 6 and 7 select a satellite encounter. Manual runs leave the clock and starting spot alone unless you pass `-NightAtBoss` to start near the selected fight. Scripted satellite captures advance to two seconds before the real Stage 1 boundary. Omit the film flag to capture SilentMap, ActiveMap and Forecast separately.

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightBoss=6 -NightFlank -NightRelicAudit -NightHuntFilm -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=relaytrial6 -NightHz=30 -NightLimit=460
```

- The scripted demonstration uses one-third health for short footage. Add `-NightFullBoss` for the manual health pool. Omit `-NightFlank` for a single shooter.
- The default boss scale is 1.25 around the feet. Add `-NightLifeSize` for the original scale. Movement capsules stay the same. At frame 45, a 4 cm grid tests the posed surface and repeats each hit with a cover limit 5 mm short of contact.
- `-NightHuntFilm` requests 15 frames per second at 30 Hz in Saved/Shots. Omit for headless trials with `-nullrhi`. Use the Hunt markers in the log to check actual progress. An exercise time limit can end a process successfully without completing the encounter.
- `-NightRelicAudit` extends the simulation after pickup. Both stations check the next stage and absence of a tracker and broadcasts after 21 seconds. Inspect the map image as well. The other trials log passive measurements.

## Rotation checks

Add `-NightDrawAudit` to the exercise to replay 10,000 seed draws twice, checking uniqueness and counting appearances. For a standalone 100-contestant traffic test use a fresh tag with

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=skipper -NightBossRound -NightAuditLoot -NightSkin=sol -NightOut=traffic1 -NightCache=traffic1 -NightSeed=324 -NightTempo=5 -NightLimit=600 -NightHz=30 -NoVSync -nullrhi >Saved/traffic1.log 2>&1
python3 Tools/check_encounters.py Saved/traffic1.log
```

Check for three ordinary bosses, two activations at Stage 2, two landings, five field summaries, a single champion and a settled round. The normal competitors are free to move and shoot. Full-health guardians use the nearest visible contestant within 65 m and stay on site, outside the contestant rankings and storm damage. The traffic test covers combat and ordinary loot. It does not script objectives or grant boss rewards to bots. Use the focused trials to test reward collection.

## Earlier Fukuoka observations before rotation

Fixed seed 1324, two scripted shooters, one full-health encounter per size per original boss. A win requires the primary player to survive. The trial stops when that player falls. Results describe these specific fights only.

| Boss | Sampled cells at 1× / 1.25× | Original | Enlarged |
|---|---|---|---|
| Ranger | 780 / 1182 | 12.87 s | Loss |
| Outrider | 265 / 419 | 12.60 s | 12.47 s |
| Warden | 350 / 548 | Loss | Loss |
| Captain | 410 / 607 | Loss | Loss |
| Ascendant | 217 / 335 | Loss | Loss |

No sampled hit passed the shortened cover limit. The additional target area helps identification, but it does not guarantee a shorter encounter. Before increasing HP, try longer pauses after bursts and test players who reposition or use cover. The Stag sprint bonus is largely redundant beside Hare. Consider replacing it with a traversal perk.

In separate one-third-health rendered demonstrations the Warden defeated a lone frontal shooter. A rear shooter contributed 432 of 900 damage in the original-size rematch. The enlarged version fell in 9.27 seconds with 436 damage from behind. Hare reached 764.5 cm/s with 100 stamina after five seconds. Stag reached 695 cm/s with 51 remaining. Owl detected one moving tracker after the stationary charge. Tortoise reached 50 shield from 25. Crane recorded 611.9 cm/s upward velocity during the jump. These checks do not quantify jump height or verify fall damage.

Both satellite trials collected Stealth, opened the Stage 1 chart with the Stage 2 destination at radius 846 m and ran 21 seconds after collection without a broadcast. The supervisor fights used reduced health. Test the interactions with real squads before tuning final rewards.

## Rotation and traffic on Fukuoka

The 10,000-seed draw audit replayed each draw with no duplicates within either group. Ordinary appearances in ID order were 6030, 6010, 5978, 5980 and 6002. Relay selection ranged from 15.01% at Moonlit Marsh to 33.41% at Goldwind Downs. Safe-circle preference makes regions unequal. The scripted rendered checks saw both markers appear at Stage 2, a Stage 3 forecast on collection and no broadcast in the following 21 seconds.

Six headless solo Unreal rounds with guardians and one control settled with one champion each. The loot checks covered 693 eliminations and 2,865 dropped items. Each round had 99 bots and an automated pilot. Five encounter rounds ran at 5× storm speed (324, 27109, 495, 889, 1324). A sixth repeated 495 at 1×. Both 495 runs, 27109 and 889 used fixed 30 Hz. The other runs used variable frame time. The control used 324 at 5×. A startup timeout was rerun and excluded.

| Guardian | Fired / spawned | Eliminations | Damage dealt | Damage taken | Lowest ending HP |
|---|---:|---:|---:|---:|---:|
| Ranger | 3/3 | 5 | 1190 | 3351 | 659 |
| Outrider | 4/4 | 2 | 521 | 835 | 1795 |
| Warden | 3/3 | 2 | 393 | 915 | 2311 |
| Captain | 3/3 | 4 | 609 | 3812 | 245 |
| Ascendant | 4/5 | 4 | 727 | 635 | 2160 |
| Signal Chief | 2/6 | 0 | 57 | 197 | 2013 |
| Watch Officer | 0/6 | 0 | 0 | 0 | 2100 |

All 30 survived incidental traffic. Neither relay fired in either 495 run. Bots do not pursue map stars, so this measures accidental contact only. Test one site near a well-travelled route and one remote site per draw, retaining the safe-circle preference. Track nearby players at activation, approaches, fights and reward claims separately before changing supervisor health. A human squad may value early forecasts enough to detour.

## Full-health paired shooting on the rotating roster

Fukuoka ran one headless fight per guardian at 30 Hz with the default enlarged body. Use the focused exercise above with -NightFullBoss -NightFlank -nullrhi and omit the film and relic audit flags. The stationary lead starts 14.5 m away with full shields. A rear shooter joins the attack at 2.2 seconds. Both aim at center mass. Defeat means the lead died, ending the trial. Times use the encounter clock after landing. Every clear also logged a reward claim.

| Boss | Seed | Baseline | 50% longer recovery after attacks |
|---|---:|---|---|
| Ranger | 324 | 12.87 s, 71 HP | — |
| Outrider | 889 | 12.60 s, 74 HP | — |
| Warden | 324 | Defeat | Defeat |
| Captain | 495 | Defeat | 9.50 s, 63 HP |
| Ascendant | 324 | Defeat | 11.97 s, 24 HP |
| Signal Chief | 1324 | 13.60 s, 100 HP + 44 shield | — |
| Watch Officer | 1324 | 9.37 s, 100 HP + 34 shield | — |

The temporary build changed only the combat intervals for these three fights. Captain waited 5.25 seconds instead of 3.5 between rockets. Warden and Ascendant waited 3.9 instead of 2.6 between shotgun shots or rifle bursts. Within-burst timing stayed fixed. No candidate was adopted.

Prioritize a moving-duo test of Ascendant at 3.9 seconds. Try Captain at an intermediate 4.5 seconds too, since the pair needed only two incoming rockets to finish the slower fight. For Warden, test backing away during the charge and swapping the lead before weakening the shotgun. Stationary players ignore the cover cue and the rear shooter never takes focus. These single trials cannot establish win rates or predict human team difficulty.

## Coordinated trials on Fukuoka before the cliff ride merge

Add -NightMobile to the focused full-health flank trial for a strafing, retreating lead and a rear shooter that adjusts range. Add -NightPaced for a 4.5 s Captain interval and 3.9 s Ascendant recovery. The flags affect only the sandbox. At fixed 30 Hz allow -NightLimit=2400 for island setup. Three startup timeouts were rerun before scoring.

| Boss | Seeds | Moving pair, original | Moving pair, candidate |
|---|---|---|---|
| Warden | 324, 889 | 22.43 and 22.30 s, 35 and 19 HP | Both stationary controls lost |
| Captain | 495, 27109 | Both 9.50 s, 42 and 199 combined HP and shield | Both 9.50 s, 168 and 200 combined |
| Ascendant | 324, 27109 | 11.97 s with 2 HP and one defeat | Both 11.87 s with 68 and 2 HP |

Keep Warden and Captain unchanged. Moving avoided enough rocket damage to make a longer pause look unnecessary. Prefer the longer Ascendant recovery for a larger test. One run per seed and condition is directional only.

For a solo traffic test add -NightRelayTeams -NightFly to the skipper command, with -NightLimit=6000. After the markers appear each supervisor receives the three closest eligible armed bots, starting with the first site. They share a team and destination while retaining normal combat, rescue and storm priorities. A bot reaching the defeated boss within 2.3 m claims the emblem only. The test grants no signature weapon and does not teach bots forecast strategy. Teams dissolve after pickup or at eight survivors.

| Storm | Seed | Signal Chief within 65 m / damage by team | Watch Officer within 65 m / damage by team |
|---|---|---|---|
| 5× | 495 | 1 / 290 | 2 / 202 |
| 5× | 889 | 1 / 1172 | 0 / 0 |
| 1× | 495 | 2 / 2125, claimed | 3 / 1318 |
| 1× | 889 | 2 / 2106, claimed | 2 / 555 |
| 1× | 27109 | 1 / 427 | 3 / 319 |

All five rounds passed the loot and ranking audit (495 eliminations). At normal speed 13 of 18 approached. All six supervisors fired. The first supervisor fell twice and the second never fell, so compare their weapons at swapped sites before attributing this to HP. Damage can exceed starting HP because of free shield recovery. These are automated tests, without human teammates.

The accelerating descent takes 2.65 s. Both -NightImpactProbe tests on seed 1324 ignored a 10-point hit in flight and accepted it on activation with zero shots fired. Push strengths at 4.5 and 9.1 m were 55% and 9%. The normal 14.5 m lead was outside the wave.

## Current terrain and shared shockwaves

After integrating the cliff rides through 790f607, seed 495 at normal speed settled with 99 eliminations, 606 dropped items, no duplicate pickups and no inventory mismatches. Two assigned bots approached Mirror Flats and three approached Goldwind Downs. Signal Chief fell and a bot recovered Stealth. Watch Officer finished with 486 HP and five eliminations. This is a repeat on changed terrain, not an independent seed.

Supervisors are immune during descent. At touchdown they become targetable and launch exposed players within 10 m, with strength falling to zero at the edge. Both focused arrival probes on the merged map accepted damage before the first shot and cleared with the scripted pair (13.60 and 9.37 seconds).

Run the fruit exercise on a fresh tag with

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightBounceCheck -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=berrytrial -NightHz=30 -NightLimit=1800
```

In the original one-in-eight trial the island generated 275 purple plants among 2,203 total. The exercise harvested three real berries, rejected overflow and a stale receipt, skipped quick-heal and threw from the fifth slot. At impact the thrower and the nearby actor received protection. The distant actor did not. Neither affected actor lost health or shield. A simulated cliff drop from 15 m left 100 HP and cleared protection. Repeating the drop left 62 HP. The first fixture had lost health before the throw because it inherited sky-drop movement. The final fixture starts on foot and compares both meters before and after impact.

Shared shockwaves use the zipline safe-fall effect. The 6.5 m berry radius and one-in-eight planting probability are initial tuning. The exercise covers standalone play. Human squad coordination and late-game mobility balance still need live review.

## Using supplies and chaining Bounceberries

See [field controls](Play.md#field-supplies). Number keys, Q and the wheel equip a stack. Selection spends nothing. A left-click uses one item. E packs supplies and B can eat fruit on a bush. Purple bushes only allow packing. G skips Bounceberries. Hold right mouse to preview an equipped throw and click to commit. Each launch has a 110 ms wind-up. A quick downward click while airborne retains the short self-boost. Aimed throws fly until contact. Direct use still respects the Nectar drink time. The Shell shield from a chest restores up to 50 shield, with two in one slot. A ripe purple bush supplies three berries. Excess stays on the plant for another player.

For the current aiming and pickup checks, use the same sights command with `-NightUtilityCheck -NightSupplyArc`. Expect four top-ups from 2+1 to 2+2, no overflow and five matching landings. The stationary player, a nearby target and a distant target check the area effects separately. Use `-NightUtilityCheck -NightLakeChest` for the bonus roll over 10,000 seeds, four in-game wades, duplicate-open rejection, weapon rarity, loot clearance and pickup. Use `-NightExercise=practice -NightHarvest` separately for all 16 fruit varieties, regrowth, full stacks and direct eating.

Use fresh output tags and free ports for each run. Run the controls, inventory and bush exercises at 30 Hz. In the traversal exercise, `-NightBoosts` chooses the number carried and `-NightInterval` sets the time between clicks in 1/30 s units. The input schedule scales with the simulation rate. Add `-NightChainFilm` for a PNG at every tick from the run-up through landing.

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightUtilityCheck -NightAuditLoot -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=shelltest -NightHz=30 -NightLimit=6000
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightUtilityCheck -NightHotbar -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=hotbar -NightHz=30 -NightLimit=6000
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightUtilityCheck -NightChain -NightBoosts=3 -NightInterval=46 -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=chain3 -NightHz=30 -NightLimit=6000
python3 Tools/check_salvage.py shellpair --port 19961 --hunt 7 --chain --render
python3 Tools/check_salvage.py signaljump --port 19962 --hunt 6 --chain --lag --delay 85
python3 Tools/check_salvage.py rangerjump --port 19963 --hunt 1 --chain --lag --delay 175
```

Check for `Utility controls passed`, `Hotbar passed`, `Utility traversal passed` or `Bounce passed` as appropriate and reject any assertion or exercise error. The Mac editor can return zero even when an exercise fails. Allow time for the island to finish building. Two concurrent runs reached the original 1,200 s simulated limit before deployment and were replaced with fresh runs at a 6,000 s limit.

The hotbar exercise uses all five supply types, a pistol and two rifles. It checks the equipped item as well as the inventory selection, including a second key 100 ms into the first draw. Compare `Supplies`, `Mixed` and `NextFruit` in `Saved/Shots/hotbar`. After eating the first health fruit, the portrait should change from Kettle Gourd to Rimeberry and the count should drop from 2/2 to 1/2. In `Mixed`, both rifles should show the same cartridges. In `AmmoKinds`, the slots should show shotgun, sniper, pistol, SMG and rifle ammunition, in that order. The empty pistol should still have an icon. In `AmmoMoved`, the last two icons should have swapped with their guns. Compare `Tier0` through `Tier4` with their `TabTier` counterparts. Both views should show the same single outline on the equipped gun, the same bottom edge on the others and the same ammo glyph for each weapon. Supplies and the hammer keep a white outline.

In `TabCompare`, the first gun stays equipped while the second row, its ammo pool and its comparison column light up. Compare `TabAmmoKinds` and `TabAmmoMoved` after reordering. Both rifles in `TabRifle` share a reserve. Check `ShellDetails` in the controls exercise for 30 → 80 → 100 shield. The rendered duo captures `RewardBag` on the guest after the boss claim.

### Fukuoka results on the 0.8.9 island

The controls exercise found a real chest shield, moved the parcel to level ground and checked packing at full shield, immediate use with a full bag, moving the active stack and switching back after the last item. Picking up loose fruit used to suppress a click within 170 ms. Stowing no longer starts the weapon delay. The test now packs, selects and clicks that fruit in one frame. Walking away or another player collecting the ground bottle interrupted Nectar without a heal or a debit. A staged elimination dropped both shells, all three restorative fruit and all three berries.

A separate run harvested a full bush with one E press, rejected overflow and topped up a partial stack. In that earlier build B spent a berry from the bush. The current check requires B to leave all three on the bush and a one-berry E refill to leave two. The first protected 15 m fall left 100 HP. The next identical fall left 62.

The traversal starts with a rifle and a staged stack. The player sprints, jumps and clicks while looking down. Each self-launch replaces the current arc and follows movement input. Distances below measure horizontal displacement from takeoff to first landing. Peak is height above takeoff. Every run ended at 100 health and 100 shield.

| Berries used | Time between throws | Distance at 30 Hz | Peak at 30 Hz |
|---|---|---:|---:|
| 1 | — | 39.20 m | 9.90 m |
| 2 | 1.53 s | 73.21 m | 17.96 m |
| 3 | 1.20 s | 100.41 m | 27.65 m |
| 3 | 1.53 s | 107.01 m | 26.02 m |
| 3 | 1.97 s | 114.39 m | 19.64 m |

Across 20, 30, 60 and 120 Hz the single boost covered 39.06–39.20 m and the 1.53 s chain covered 107.01–107.40 m. Later throws gave more distance at a lower peak on this route. Obstacles, elevation and timing affect the result.

Before the fix, the inventory highlighted the second gun while the fighter kept drawing the first. The 100 ms test reproduced this on Fukuoka. The same sequence passed headless and on Metal at 1280×720 and 1600×900. The last gun took its full draw time. All five supply types could be selected without spending any. Moving the berries and clicking after releasing Tab used just the selected health fruit.

The network exercise uses two Unreal processes on loopback, 98 bots and the staged fights described above. Holding Tab, the guest presses 5, 3, 1 and an empty 2 in one frame. The test waits for the pistol in slot 1 to come back from the server with the berries still intact. Starting at 50 shield, the guest packs a loose Shell, presses Tab + 4, releases Tab and clicks in the first frame the Shell reaches the inventory. The guest then selects Tab + 5, jumps and chains three berries. The first shockwave also launches the host. Both must land at full meters. Both must also contribute to the subsequent boss kill. The delayed trials add 15 ms of variation and 2% packet loss.

| Encounter | Injected one-way delay | Host and guest readings of guest travel | Host and guest damage |
|---|---|---|---|
| Watch Officer (rendered guest) | None | 105.31 m / 105.31 m | 1190 / 910 |
| Signal Chief | 85 ms | 105.39 m / 105.39 m | 1104 / 996 |
| Ranger | 175 ms | 105.40 m / 105.40 m | 1352 / 949 |

A full solo match on seed 1324 at normal storm speed passed the loot audit for all 99 eliminations, 614 drops and 684 pickups. No inventory mismatches, repeated pickups or in-flight collections were found. Nobody died carrying fruit or a Shell in that round, so the mixed drop check above provides coverage for those items. These are automated runs. They measure controls, movement and replication. Human squad balance, especially late-circle escape frequency, remains unmeasured.
