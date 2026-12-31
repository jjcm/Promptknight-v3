# Boss and satellite trials

Development-only, temporary standalone match. Build with `bash Tools/ue.sh editor`. To play at the Maple Vale station, use

```sh
bash Tools/ue.sh play -NightSandbox -NightExercise=sights -NightBoss=6 -NightManual -NightRealtime -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightLimit=1200
```

Approach the star at the fallen boss and press E. This exercise exchanges the corresponding class slot for the signature weapon and grants the emblem. The pair is collected together. The signature uses an existing model, ammo pool and icon. It lives on the slot in this session only. Dropping and reacquiring the gun through the regular loot system loses the signature.

| ID | Area | Supervisor | Signature | Passive |
|---|---|---|---|---|
| 1 | Blossom Wood | Ranger | Longleaf, seven-round marksman rifle | Owl samples moving enemies within 100 m after 15 uninterrupted seconds still. The snapshot lasts 3 seconds. |
| 2 | Goldwind Downs | Outrider | Spur, rapid SMG | Hare adds 10% sprint speed with zero sprint drain. |
| 3 | Snowcap Ridge | Warden | Gatehouse, tight twelve-pellet shotgun | Tortoise restores one shield per second to 50 after a 10-second delay. |
| 4 | Mirror Flats | Captain | Broadside, one-shot launcher using pistol art | Stag cuts drain by 33% and adds 50% recovery speed. |
| 5 | Tea Terraces | Ascendant | Zenith, low-recoil rifle | Crane increases jump launch speed by 11.8% and halves fall damage. |
| 6 | Maple Vale | Signal Chief | Sideband, fast-reload SMG | Stealth |
| 7 | Saffron Dunes | Watch Officer | Downlink, low-kick rifle | Stealth |

Each ordinary trial uses one boss. Both satellite stations exist together in trials 6 and 7. The ID selects the starting station. Approach the other station to engage its supervisor. The two Stealth emblems grant the same forecast and do not stack. The white ring remains the public destination. Gold shows the destination after that, calculated with the same seed just after stage closure. The final stage has no further forecast.

Ordinary carriers send a location rounded to a 60 m grid every ten seconds to a test pursuer. Stealth bypasses both pursuer creation and broadcasting. This tests the gameplay trade, with no network replication or enemy-player map overlay. Other contestants are frozen. The two-shooter scenario uses a scripted rear shooter while the boss focuses on the primary player. Neither normal matches nor the salvage economy enable these encounters.

## Reproduction

Use a fresh output tag per capture. Run with IDs 1 through 7.

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightBoss=6 -NightFlank -NightRelicAudit -NightHuntFilm -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=relaytrial6 -NightHz=30 -NightLimit=460
```

- The scripted demonstration uses one-third health for short footage. Add `-NightFullBoss` for the manual health pool. Omit `-NightFlank` for a single shooter.
- The default boss scale is 1.25 around the feet. Add `-NightLifeSize` for the original scale. Movement capsules stay the same. At frame 45, a 4 cm grid tests the posed surface and repeats each hit with a cover limit 5 mm short of contact.
- `-NightHuntFilm` requests 15 frames per second at 30 Hz in Saved/Shots. Omit for headless trials with `-nullrhi`. Use the Hunt markers in the log to check actual progress. An exercise time limit can end a process successfully without completing the encounter.
- `-NightRelicAudit` extends the simulation after pickup. Both stations check the next stage and absence of a tracker and broadcasts after 21 seconds. Inspect the map image as well. The other trials log passive measurements.

## Fukuoka observations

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
