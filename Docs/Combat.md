# Weapons, hits and character size

## Finding and trading guns

[Compare all 15 models](../Proof/Arsenal.png). Each chest rolls a weapon class and one of three models. A basic jade chest contains a Common (70%) or Uncommon (30%) weapon. Each spawned chest has a 5% chance to be a gold legendary chest with an Epic (75%) or Legendary (25%) weapon. Either chest also has supplies. Combining matching weapons can make Rare weapons and higher tiers. The five slots accept any class. Monolith and Stargazer can occupy different slots and share a sniper reserve. Only exact models combine across tiers.

Loose items burst apart as they land. Hand drops fan out at a distance based on the shoulder view. In tight spaces, a reachable landing takes priority over separation. Settled items stay put during a hold.

Aim at the weapon you want and check the arrow above it. The camera favours the item under the crosshair and briefly resists switching between close neighbours. Look away to pick by proximity. The host checks the selected item for availability, range and line of sight.

Tap **E** to take a new model into the first free slot. Hold **E** for 0.58 seconds to upgrade a matching model anywhere in your rack or, if the rack is full, replace the selected gun with a new model. Releasing early, leaving range or losing sight interrupts the hold. Hold **Tab** and drag a row to any slot, or use **Left / Right** to swap neighbouring slots.

Within 1.15 m, walkover pickup stops at two refills for a carried class and a quarter refill for an unowned class, rounded down to whole rounds. Press **E** to fill up to four refills. A class uses the largest supply size among its carried models, or the base model when unowned. Changing models never discards an existing reserve. Mixed boxes start with one base refill per class. Whatever you leave stays for teammates. Use the ammo panel to drop reserves even without a matching gun.

Each model has a distinct close report. The mix blends into an outdoor tail from 45 to 110 m. High frequencies roll off with distance. The HUD merges repeated fire within 18 degrees and listens out to 600 m.

### Recognize ammo

The glyph at the lower right of each gun matches the ammo pickup and the reserve strip under **Tab**. It stays visible when the magazine is empty.

| Class | Pickup silhouette |
|---|---|
| Pistol | Short brass rounds in a blue square loader |
| SMG | Wide teal magazine with silver cases |
| Rifle | Three pointed rounds with a green band |
| Shotgun | Three red shells with bright bases |
| Sniper | Two tall rounds in a purple clip |

### Inspect your weapons

Hold **Tab** in a match or in practice. Each gun has a bottom edge in its rarity color. A full outline marks the item in hand. Hover a row or use **Up / Down** to inspect another item. The row brightens and its ammo pool lights up. **Enter** equips that gun or uses one item from a supply stack. **1–5** equip directly. **F** selects the hammer.

The upper number shows how many rounds are loaded. The lower number beside the ammo glyph shows how many are in reserve for all guns of that class. Hover the reserve to see how many rounds you can drop, then click to share up to one magazine. Use **Drop gun** on the row to give up the weapon itself. [Supplies](Play.md#field-supplies) and guns share the same five slots.

Press **I** or click a row to toggle the comparison panel on the left. Release **Tab** or press **Esc** to return. The match keeps running, so find cover first. **M** opens the map.

The highlighted column shows the gun you’re inspecting. Its two neighbours show the other models at the same rarity, including the parts they would have at that tier. Each bar shows a value relative to the largest in its row. A longer reload bar means more time spent reloading.

* Damage is the base value before distance and hit-zone adjustments. For a shotgun the total assumes every pellet connects. Damage starts to fall beyond the distance shown.
* Shot interval is the delay between shots within a magazine. The single-shot Monolith needs a reload after every shot.
* Spread and kick are the base values. Aim, movement and stance affect what you feel in play.

Look for the same roles on ground weapons. **Sunstreak** is a light assault rifle for short bursts. **Horizon** is a marksman rifle for deliberate taps. Carry both in two slots and share the same rifle reserve.

To exercise the controls and capture the inventory, hover states, empty slots and a pickup in a temporary local game, run

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightInventoryVisit -NightFly -ShowHud -NightSkin=sol -NightSeed=1324 -NightOut=inventory -NightHz=30 -NightLimit=6000
```

For the rendered button checks add `-NightInventoryActions -NightAuditLoot` to that command. This run uses the drawn buttons to consume and drop supplies. In `ShareAmmo`, an Epic Gavel with seven loaded rounds offers to drop nine. Check the drop and the remaining 19 rounds, then the holstered pistol drop. The run also checks that both stored fruit land on elimination. Run separately with `-NightInventoryKeys` for keyboard browsing, swapping, equipping and quick use. Use `-NightExercise=practice -NightHarvest` for picking, packing and regrowth. Add `-NightDriveHarvest` for the vehicle sweep, passenger, repeat and regrowth checks. Run `python3 Tools/check_salvage.py drivegreen --drive-harvest health --lag --delay 85 --port 23721` for a guest driver and host passenger. Use a fresh tag and `--drive-harvest shield` to test a blue bush. The loopback check in `Tools/check_salvage.py` also verifies that a guest can eat one stored fruit once and cannot see the other player's bag.

### Room chest odds

The host chooses a weapon when the chest opens. Jade chests have a 5% chance of a sniper and a 20% chance of a rifle. In **Blossom Wood** and **Goldwind Downs**, look for shotguns near groups of buildings. A lone cache is more likely to give you a pistol or SMG. Gold chests and event prizes keep an equal chance of each class. Each class still has three equally likely models.

| Jade chest | Pistol | SMG | Rifle | Shotgun | Sniper |
| --- | ---: | ---: | ---: | ---: | ---: |
| Island default | 25% | 25% | 20% | 25% | 5% |
| Cluster in either pilot area | 22.5% | 22.5% | 20% | 30% | 5% |
| At risk in either pilot area | 27.5% | 27.5% | 20% | 20% | 5% |
| Alone in either pilot area | 30% | 30% | 20% | 15% | 5% |

#### Tuning an area

Edit `[PromptKnight.Chests]` in [DefaultGame.ini](../Config/DefaultGame.ini) and restart the host. Each `+Jade` row names an area, a group and five integer weights in the order shown above. The weights must total 80. One ticket is 1.25 percentage points. For example, these two rows give all of Mirror Flats the island mix except for the most isolated caches.

```ini
+Jade=Mirror Flats,Any,20,20,16,20,4
+Jade=Mirror Flats,Alone,24,24,16,12,4
```

Use the exact name shown on the map at the first authored chest position in each building. Outdoor sockets use their own position. Towns, forts, landmarks and shops have their own names and do not inherit the surrounding countryside's overrides. For shops append a space and the lot number from the room audit, as in `Firefly Inn 329`. The host tries the exact group first, then the area's `Any` row, then the required `Default,Any`. Removing just the six pilot rows gives the uniform 5% sniper control. An invalid table logs an error and the host falls back to the original equal class probabilities for every room.

The group measures the chance a stocked socket has no **other** stocked socket within 75 m horizontally. The calculation uses the authored positions and the [building guarantee](Play.md), including every floor and neighbours across area boundaries. It averages the chances in each building. Groups are fixed before a match rolls its layout. Falling chests keep their original group.

| Group key | Chance of having no alternative |
| --- | --- |
| `Cluster` | Zero |
| `Standard` | Above zero and below 50% |
| `At risk` | At least 50% and below 100% |
| `Alone` | 100% |

To check a change, run the editor exercise below. Look for the loaded row count, the 100,000-roll rarity check and successful openings with supplies. With `-NightAuditLoot`, each `Night jade tickets` line lists the socket ID followed by the 80 possible weapon IDs in draw order. IDs 0 to 4 follow the table columns. Compare two runs to see exactly which sockets and rolls moved.

```sh
bash Tools/ue.sh exercise -nullrhi -NightSandbox -NightExercise=sights -NightChestRolls -NightAuditLoot -NightSeed=27109 -NightSkin=sol -NightHz=30 -NightFly -NightLimit=10000
```

## Timing a fight

* Aim with the centre dot. In the shoulder view, the inner tips of the four marks follow the spread. A mounted sight keeps the centre dot and spread arcs, with a short lower sweep while the gun cycles. A small gap keeps the dot clear on precise shots. Very wide cones stop at the edge of the reticle. The outer tips kick on firing.
* Iron sights retain the shoulder view. A scope, red dot, reflex sight or prism moves onto the firing line before the live markings appear. Release aim at any point to reverse the 140 ms transition. Landing leaves the view steady while aiming.
* The optical centre follows your stance or passenger seat. On a rail, a clear view over the top means the centre line clears it. **BLOCKED** means something lies between the eye and the muzzle. A shot still travels and can strike it. Spread, drop and target motion still matter. The scope stays visible during a vault and the markings return when your hands are free.
* On foot, a sniper sight moves gently with your breathing. Stand still or crouch in place and hold either **Shift** key for a quarter second. When the scope reads **Steady**, breathing stops moving your aim. You can still track with the mouse. Moving or releasing Shift brings the sway back. The shot keeps its normal spread and kick.
* On a semi-auto, watch the marks refill between shots. In a sniper scope, look for the short sweep below the dot. Press up to 75 ms before the cycle ends and hold to fire once when ready. Release to cancel. A reload or a weapon change clears the early press.
* The opening kick goes straight up. Riptide keeps kicking straight up when its Epic trigger speeds up. On automatic pistols, SMGs and rifles, learn the sideways movement of a longer burst, or release and let the sight settle. Pull back to catch a kick at any point. An upgraded optic keeps the same fine mouse movement on screen at full aim. **Camera kick** adds a little roll around the aiming dot. Turning it off keeps the weapon's recoil.
* A scoped opponent can give away a sightline with a glint. Break contact behind a building or rock. At range you may hear a bullet pass before its muzzle report reaches you.
* At short range, a fast slide can knock one standing opponent sideways once per slide. Line up the approach and close the distance. The shove costs no HP. A wall, a teammate or a slow scrape will stop it from triggering.
* Watch the shield ripple toward the impact and break into shards on the last point. The impact shader follows the body. Gun mechanisms, magazine travel and ejected cases use the existing firing and reload cues. These effects require no additional character films.

[Listen for distance, cover and surface changes](Sound.md).

### Timing in the development build

In 0.7.9 an idle gun could fire its second shot after 55% of its normal interval. The first pair now uses the same interval as the rest of the magazine. The host carries forward the fraction of a frame between a scheduled shot and the next tick. A long pause gives no credit. The damage, spread, ammunition, flight and upgrade tables are unchanged.

| Common weapon | Earliest second shot in 0.7.9 | Now | Recoil 95% recovered in 0.7.9 | Now |
| --- | ---: | ---: | ---: | ---: |
| Saltpop | 112 ms | 203 ms | 306 ms | 240 ms |
| Needle | 34 ms | 61 ms | 264 ms | 221 ms |
| Sunstreak | 69 ms | 125 ms | 300 ms | 250 ms |
| Breaker | 270 ms | 490 ms | 381 ms | 338 ms |
| Nightglass | 658 ms | 1,197 ms | 420 ms | 338 ms |

The first pair assumes a loaded, rested gun and ignores tick rounding. Recovery is the first millisecond after the peak when the [recoil spring](../Source/PromptsNight/NightHandling.h) has fallen to 5% of that peak, with no further shots or mouse input. A Breaker still gets its 16% shorter cycle at Epic. Monolith has to reload after every shot.

## Weapon finishes and upgrades

In a development build, choose **Motion Lab → Gear**, select a gun, then choose a finish. You can try every tier on an available character and compare two versions of a skin at the same time. The preview follows the slide, magazine and barrel during playback. It never grants a weapon in a match.

A first pickup keeps its tier. An exact duplicate raises the higher of the two tiers by one step, up to Legendary. An Uncommon Sunstreak and a Rare Sunstreak make an Epic Sunstreak in either order. You get every part up to the new tier. The pickup card names your new parts and shows their effects, even if you jump several tiers.

Each tier adds 8% of the Common model’s damage. A Legendary weapon deals 132% of base damage before distance and hit location. The other benefits depend on the gun.

| Weapon | Uncommon | Rare | Epic | Legendary |
| --- | --- | --- | --- | --- |
| Pistol | 18% less reload time | Red dot, 25% more zoom | Extended magazine | 30% less spread |
| SMG | Drum magazine | 22% less spread | Reflex sight, 20% more zoom | 28% less reload time |
| Rifle | 18% less spread | Prism scope, 40% more zoom | Extended magazine | 35% more full-damage range |
| Shotgun | 20% less reload time | 20% less spread | 16% less time between shots | 40% more full-damage range |
| Sniper | 18% less reload time | Rangefinder | 25% more full-damage range | 30% more zoom |

Riptide keeps its wide hip-fire pattern. Aiming tightens its spread to a minimum of 65% of the current tier’s spread. Conch and Breaker keep their 71% minimum. For a stationary player aiming Riptide, the cone half-angle is 3.965° at Common and Uncommon and 3.172° from Rare with the choke. The reticle follows the actual cone. Movement can still widen it. Bot shotguns keep their 5.5° minimum.

The extended magazines add 4 rounds to Saltpop, 2 to Gavel and 6 to Kestrel. Mako, Needle and Reefcat gain 8, 10 and 6 respectively. Sunstreak, Horizon and Tempest gain 6, 3 and 10. Existing rounds stay in the magazine. The extra space fills from the incoming supply, and any remainder goes into reserve up to its limit. A recovered empty weapon adds no ammunition.

[Try a Legendary rifle on Sumi](../Proof/Damage.html#sumi/rifle/legendary) or [a Common rifle on the same target](../Proof/Damage.html#sumi/rifle/common). Choose any of the 15 guns. Move the marker along the curve to see how much damage reaches the target before rounding or shields. A link to a measured skin or preset remembers the model, tier and distance. The [full film room](FilmRoom.md) also has a [crosshair test](../Proof/Impact.html). **Blue** is body, **yellow** is critical. Use the two sliders to test proportions beyond the current cast. The Motion Lab in the game also shows the masks. Press **H** and point at the model to inspect a hit.

### Shotgun damage at distance

The [Unreal shell checks](../Source/PromptsNight/NightArsenalChecks.cpp) use a Common gun and assume every pellet connects with the standard body. Spread, cover and a moving target can reduce the total. Click a model to start at 15 m.

| Model | Pellets | Full damage through | 5 m | 15 m | 30 m |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Conch](../Proof/Damage.html#standard/shotgun/common/conch/15) | 12 | 10.5 m | 138 | 123.01 | 12.89 |
| [Breaker](../Proof/Damage.html#standard/shotgun/common/breaker/15) | 16 | 8.5 m | 168 | 117.49 | 13.44 |
| [Riptide](../Proof/Damage.html#standard/shotgun/common/riptide/15) | 10 | 8 m | 85 | 53.19 | 6.80 |

Breaker hits hardest across a small room. Conch overtakes it by 15 m. Riptide trades damage per shell for sustained fire. Try [Heavy buckshot](../Proof/Damage.html#standard/shotgun/legendary/riptide/15) to see the effect of its extra range.

The offline calculator reads its weapon tables, upgrade values and distance curves from `NightRules.cpp` and `NightRules.h` when built. After a balance change, run `python3 Tools/Art/balance.py --portable` with FFprobe available. Run `python3 Tools/Art/test-balance.py --portable` with Playwright and Chrome to check the data, links and controls. The development archive also supports both commands without `--portable` for all 40 recorded characters.

## Reading hits and collecting gear

When a shield absorbs damage, a blue honeycomb flashes over the character. A shield that reaches zero shatters. The attacker sees **Shield break** below the crosshair. A hit that crosses the shield boundary shows the blocked amount in blue and the health loss separately. Rapid hits add up per opponent. Red droplets mark lost health. One hit can cause both responses. Storm damage bypasses shields. A brief trail in each meter shows how much the hit took.

Each confirmed hit draws four diagonal marks that snap inward. A separate cap on each arm means only the shield took damage. A gold star beside the number marks a critical hit, even through a shield. Listen for a higher tick on shield hits and a lower one on health hits. A knockdown and an elimination have distinct pitches.

In a squad, the first lethal hit can [down a player](Play.md#rescue-and-results) while a teammate remains standing. A full elimination sends a gold line across the skin. The last pose breaks into spinning pieces and flashes out. The shape comes from the equipped model, including ears, wings, plates and tentacles. The player stops blocking shots immediately. [Step through five eliminations](../Proof/Combat.html#shatter) or open **Motion Lab → Acts → Elimination** to inspect a different skin.

[Browse all 39 models](../Proof/Combat.html#lab/sumi) at half speed. **Loop skin** keeps the same character on screen. Choose **Intact**, **Cracks**, **Split** or **Scatter** to pause at that point. For Sol, Sumi, Dash, Kite and Kiko, **See Meshy** and **See TRELLIS.2** switch models at the same frame. The lab recording is silent. The duel and field shots include sound.

Each gun keeps its loaded magazine. Spare rounds land beside it in a separate pile with a distinct model for pistol, SMG, rifle, shotgun or sniper ammunition. Walk over the pile or press **E** to take compatible rounds without swapping your gun. If the server cannot place a pile, the reserve stays with that gun. A duplicate empty gun can still give a rarity upgrade.

Each piece of carried fruit lands separately and keeps its variety and effect. Press **E** to pack fruit, Nectar or a Shell shield. Only ammo is collected on walkover. Press **B** for immediate use, including green and blue fruit on the bush. Pick Bounceberries before throwing. Use a stored item with left-click or [aim a throw](Play.md#field-supplies) with right mouse. Health fruit and shield fruit stack separately in pairs. The server checks reach, line of sight and available space. Each restorative type has room for two stacks of two, subject to the shared five-slot limit. Unused Shell shields drop individually. Tidebreaker stays out of the loot pool.

[Compare Sunstreak finishes](../Proof/Combat/Sunstreak.png) · [Watch all five weapons](../Proof/Combat/Armory.mp4) · [View the in-game footage](../Proof/Combat/Finishes.mp4) · [Watch the duel and pickup](../Proof/Combat/Duel.mp4)

## Character size

A skin has two measured areas and two damage multipliers. A character’s width, pose, orientation, proportions and overlapping limbs all affect how much of either zone an opponent can see. Anchor Ace takes about **0.82×** for a body hit and **2.57×** for a critical. Pea Pilot takes about **1.23×** and **1.29×** respectively. Those numbers multiply the base damage of one projectile. The critical number already includes the bonus.

## Bullet flight

With an optic raised, the server uses a muzzle directly ahead of the eye at a distance derived from the weapon. If the segment is blocked, the shot starts at the eye so the first obstacle can intercept it. At the shoulder the muzzle follows the animated weapon. The server advances its path in steps of at most 1/128 second and checks every segment against the current poses, walls and cars. Each pellet drops under 9.8 m/s² of gravity. A wall beside your shoulder can intercept the shot even if the muzzle sticks through. A near miss within three metres can alert a bot if it has a clear line of sight to the passing bullet.

| Class | First model | Second model | Third model | Range limit |
| --- | --- | --- | --- | ---: |
| Pistol | Saltpop · 342 m/s | Gavel · 432 m/s | Kestrel · 306 m/s | 250 m |
| SMG | Mako · 438 m/s | Needle · 384 m/s | Reefcat · 504 m/s | 225 m |
| Rifle | Sunstreak · 780 m/s | Horizon · 912 m/s | Tempest · 702 m/s | 420 m |
| Shotgun | Conch · 390 m/s | Breaker · 450 m/s | Riptide · 360 m/s | 115 m |
| Sniper | Nightglass · 984 m/s | Monolith · 1110 m/s | Stargazer · 930 m/s | 560 m |

A Sunstreak round travelling 130 m takes about 0.167 seconds and falls about 14 cm relative to the muzzle direction. Lead a sprinting player moving directly across your view by about 1.16 m. Rarity upgrades preserve the trajectory.

Passengers can use their guns while moving or parked. Shots clear the firing vehicle and fellow riders. The driver controls the vehicle and boost. If the driver leaves, the passenger seats stay occupied until each rider chooses to exit or the car is destroyed.

## What counts as a hit

The movement capsule keeps characters from falling through scenery. For gunfire, the authority queries the triangles of each posed, skinned mesh. Shots can pass between legs or through a gap between tentacles. Weapon parts do not contribute to either zone. An arm shielding a face counts as a body hit. Scenery cuts the shot short. The authority also tests the path from the shooter's shoulder to the muzzle to stop a gun protruding through a wall from firing through it.

Each vertex carries its summed head and facial joint weights. A biped’s skull mask uses the width near the face to move high helmet ornaments and stray neck weights into the body zone. Nonhuman rigs supply their own head region. For instance, the octopus has an exposed mantle. The hit test interpolates the mask at the exact intersection. A weight over one half counts as critical. The area measurement uses this same threshold.

The server resolves every pellet separately. Distance starts at the firing point, and full damage extends to the weapon's falloff distance. Shotgun pellet damage then tapers smoothly to 54% at twice that distance and 8% at three times that distance, where it levels off. For other guns the loss fraction is 0.36 times the fractional excess distance, capped at 0.68. Bot shots get a 0.79 multiplier. The game adds damage by target, rounds once, then consumes shields before health. The storm bypasses both the shape adjustment and the shield.

## How area is measured

1. Skin 24 fixed combat poses from the character’s recorded animation bank. These include walking, sprinting, strafing, crouching, a jump, reloading, and carrying and aiming several weapons.
2. For each pose, project the player from 12 headings at staggered elevations. An orthographic depth buffer keeps the nearest surface in every occupied pixel. This counts each visible location once, regardless of the number of overlapping layers.
3. Convert body and critical pixel counts to square centimetres at the projection scale. Average each region independently over the 288 views. The normal grid setting is 176. The validation table includes denser estimates.
4. Compute a single pair of multipliers per skin. A crouch can hide a head but cannot change its price mid-match. The server measures incoming skins itself. For bundled samples it can reuse stored areas only when the package digest and measurement revision match.

## Response curve

| Region | Reference area | Damage at reference | Limits | Slope for larger area | Slope for smaller area |
| --- | ---: | ---: | ---: | ---: | ---: |
| Body | 5,500 cm² | 1.00× | 0.46–1.45× | 0.20 | 0.30 |
| Critical | 790 cm² | 1.57× | 1.068–3.16× | 0.60 | 1.20 |

For either row, let **m** be the reference damage. Let **r** be the distance from **m** to the relevant limit, lower for a large target and upper for a small one.

    raw damage scale = m + r × tanh(slope × ln(reference area / measured area) / r)

The denominator of the area ratio is at least 1 cm². If a very small body and a large head would make a head hit worth less than 105% of a body hit, share the difference between the two. Set the body scale to the mean of the raw body scale and the raw critical scale divided by 1.05. Set the critical scale to 1.05 times the new body scale. This preserves a reward for precision without letting an extreme silhouette dictate unlimited damage.

## Verification

The [handling check](../Source/PromptsNight/NightHandlingChecks.cpp) exercises the timing, lens and recoil calculations for 75 model and tier combinations at eight rates from 24 to 240 Hz. It checks every shot in a Riptide magazine against its opening impulse at each tier and tick rate. It then plays a fixed-step duel using the normal trigger and projectile paths. Sol fires Saltpop, holds a slightly early second press, cancels another press and switches to a Rare Sunstreak. The check verifies the view direction with camera kick enabled, magazine counts, three-shot burst, shield transition and 175 total damage. Use a fresh tag after building the editor. The frames go into `Saved/Shots/<tag>`.

```sh
tag=handling1
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightCombatVisit \
    -NightHandling -NightScopeInput -NightFly -ShowHud -NightSkin=sol -NightRival=sumi -NightSeed=1324 \
    -NightOut="$tag" -NightCache="$tag" -NightLimit=130 -NightHz=60 -NoVSync \
    >"Saved/$tag.log" 2>&1
grep -E 'Handling duel passed|Scope input passed' "Saved/$tag.log"
```

With `-NightScopeInput`, the test continues through two Nightglass shots. It checks free sway and steady aim with each Shift key and compares a half second of controller motion at 30, 60, 120 and 240 Hz. It compares projected mouse movement at Epic and Legendary at sensitivities 0.15, 1 and 4, reverses the pitch with inverted input and checks the sightline with camera kick on and off. Use `-NightHz=30` to repeat the same sequence at 30 Hz.

To check the camera, run the following with a fresh tag. Repeat with Sol and Kiko and at 30 and 120 Hz. The exercise holds the view level and tracks a point 20 m ahead through Riptide, Sunstreak and all three sniper lenses. It checks the scope at entry, simulates a landing, interrupts a second aim and checks the return to hip fire. The test bounds the largest residual sniper step after subtracting the planned move onto the firing line in both directions for every rig. During zoom it independently projects the posed mesh and checks for a lost silhouette whenever the wide view can still show the wearer. Pixel distances use a 1600 × 900 projection.

```sh
tag=aimsumi60
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightCombatVisit \
    -NightAimTransition -NightFly -nullrhi -NightSkin=sumi -NightSeed=1324 \
    -NightOut="$tag" -NightCache="$tag" -NightLimit=26000 -NightHz=60 -NoVSync \
    >"Saved/$tag.log" 2>&1
grep 'Aim transition passed' "Saved/$tag.log"
```

Add `-NightAimBalcony` and use a new tag to run the same sequence beside the Grand Sunspire railing and the HOTEL sign. The hidden shoulder camera continues to resolve clearance during the move, so reversing the transition can restore it safely. The balcony test limits the largest residual step across the full zoom cycle to 3 pixels at 60 Hz, 6 at 30 and 1.5 at 120 for every sniper lens.

To check picking, shoulder motion and the mounted sights together, use a fresh tag and run this exercise with the editor built. Repeat with `-NightSkin=sumi` for a wider shoulder. The exercise measures the smallest gap between four hand drops and turns to aim at each one. It taps E with a nearer competing pickup, turns through 360° beside the hotel wall, then raises, fires and lowers a pistol, SMG and rifle with optics.

```sh
tag=close01
bash Tools/ue.sh exercise -NightSandbox -NightExercise=sights -NightCombatVisit \
    -NightClosePlay -NightBoreShot -NightAuditLoot -NightFly -ShowHud -NightSkin=sol \
    -NightSeed=1324 -NightHz=60 -NightLimit=26000 -NoVSync -NightOut="$tag" -NightCache="$tag"
```

Check `Close play complete` and the `Rail launch` lines. The transverse step is the largest frame-to-frame change in side and height relative to the look direction. It excludes intentional movement along the boom. The local camera draws a separate receiver and an open sight during the optical part of the zoom. The test probes five rays through this geometry to catch occlusion even when the launch is aligned. Inspect the three `Glass` images under `Saved/Shots/<tag>` for the mount and the reticle. Add `-NightSightFrames` to capture the draw, shot and release. The `Glass` image replaces frame 35 in each sequence. Check that the weapon rises as the wearer leaves, the window stays open and the dot stays centred while the receiver kicks. Disabling camera shake also disables this cosmetic kick.

Add `-NightArmTrace` to record the 240 view-relative offsets during the turn. Add `-NightCloseFrames` to save alternate frames of the drops and turn at 30 fps. Use `Take016` through `Take248` for the drops and `Take330` through `Take568` for the turn, substituting `Close0`, `Close60`, `Close120` and `Close180` at frames 330, 390, 450 and 510. To check a moving shoulder, repeat this 60 Hz route with a fresh tag for each build. `-NightVisitArmed` puts a shotgun in hand for the normal stair and chest walk. Omitting it keeps the hammer.

```sh
tag=stairs01
bash Tools/ue.sh exercise -NightSandbox -NightExercise=survey -NightVisit=30 \
    -NightItinerary=30.sol+30.sumi+35.sol+35.sumi+373.sol+373.sumi+396.sol+396.sumi \
    -NightVisitArmed -NightSkin=sol -NightFly -nullrhi -NightNoFrames -NoVSync \
    -NightHz=60 -NightLimit=40000 -NightOut="$tag" -NightCache="$tag"
```

Expect eight `Night visit passed` lines. In each `Saved/Shots/<tag>_<walk>_<skin>/walk.csv`, subtract the feet from the eye and undo yaw and pitch for each frame before comparing consecutive offsets. Measure the length of the change in the two transverse components and the absolute change in depth separately. Check the `hidden` count as well. For a film use a single `-NightVisit`, omit the itinerary, `-nullrhi` and `-NightNoFrames`, and set `-NightSampleEvery=2` for 30 fps.

Repeat with `tag=stairs02` after rebuilding. Run `python3 Tools/Art/check_shoulder.py Saved/Shots/stairs01 Saved/Shots/stairs02` to compare matching walks. It checks the 60 Hz frame sequence, chest opening and player poses before comparing camera motion. Review both the peaks and the number of steps over 10 cm. A better average can hide a series of sharp corrections. Repeat the itinerary with `kiko` and `kite` in place of `sol` and `sumi` for different silhouettes.

For a wider sample, repeat the comparison with the itinerary below. In particular, check the rapid turn on walk 63 with a wide rig.

`-NightItinerary=414.sol+429.sumi+447.kiko+463.kite+481.sol+507.sumi+43.kiko+63.kite+86.sol+41.sumi+50.kiko+55.kite+46.sol+77.sumi+22.kiko+563.kite`

A fast pivot can require several large steps in the same direction. Watch for a late spike as the lens clears the jamb on 55, a drop and rebound under the beam on 563 and a brief sideways shake on the climb on 429. Use 481 as a comparison for a steady turn. The script also reports the magnitude of the difference between consecutive camera displacement vectors in view space, including depth. From frame 2 it counts changes above 10 cm/frame² and separately counts large transverse steps with less than 1° of yaw per frame. These are cues for reviewing the footage at 60 Hz simulation speed. They do not measure comfort directly.

Watch the post on walk 373 and the turns on walk 30. A gap between pillars can clear the arm briefly. Keep some of the shoulder tucked while near a wall, and recover less distance when the view is squeezed. A longer recovery can put the lens behind the next post just before a turn. When the player stops, let the shoulder open if the lens and shoulder paths both have room. The hard collision sweeps and the check for the wearer blocking the reticle still take priority.

Run [the balcony rail check](../Tools/Art/check_porch.py) with a fresh tag after building the editor.

```sh
python3 Tools/Art/check_porch.py porch1
```

It aims Monolith with Sumi, Sol and Kiko at 30, 60 and 120 Hz on the same approach used for `porch` below. Each fighter must jump or climb at the rail and finish the 12.7 m route. A batch can exit successfully with blocked lanes, so the check reads the result and final distance for each fighter.

For a rendered check of Sumi with Common Monolith, run the following from the project root with a fresh tag. The crossing survey normally hides the HUD and selects model zero (Nightglass for snipers). Here `-ShowHud` exercises the live field HUD and `-NightRailModel=1` selects Monolith. The first route stops about 1.6 m from the rail and repeats aim twice. The second crosses a high obstacle with aim held. The third runs under a balcony where a higher lip has no safe landing. The fighter should clear the low rail and finish the 12.7 m route. Before the fix Sumi stopped at 8.17 m.

```sh
tag=scope$(date +%s)
mkdir -p Saved/Views
printf '%s\n' 'near,-96721.416958,123093.543447,1.574418,1270,sumi' \
    'over,-79304.9739,110373.8786,66.814426,1270,sumi' \
    'porch,87955,39296,0,1270,sumi' >"Saved/Views/$tag.csv"
for route in near over porch; do
    hold=
    if [ "$route" = near ]; then hold=-NightRailHold; fi
    name=$tag$route
    bash Tools/ue.sh exercise -NightSandbox -NightExercise=survey -NightSkin=sumi \
        -NightSeed=1324 -NightFly -NoLoadingScreen -NightOut="$name" -NightCache="$name" \
        -NightTravelPlan="$tag" -NightTravel="$route" -NightVault -NightAimOver \
        -NightVaultGun=4 -NightRailModel=1 -NightFrameAudit -NightHz=60 -ShowHud \
        -NightLimit=26000 -NoVSync $hold >"Saved/$name.log" 2>&1 || break
done
```

Inspect `Saved/Shots/<name>/f*.png` alongside `travel.csv`. With the stick still, the rail should remain below the dot through both zooms. When `pull` is nonnegative during the climb, the scope ring should stay in place and the targeting marks should disappear. Review the images for the ring. The CSV's `hidden` flag only records shooter visibility.

During sniper zoom, the wearer should remain visible up to the handoff. The local view hides the wearer before moving through the body. Check both directions, including the ground shadow. When the zoom would crop the wearer, the body and weapon use a wider projection based on the current pose and camera position. This applies to any rig. The view and muzzle share an axis when locked. `Sight/travel.csv` reports how many sampled body points project into the frame. A zero while `hidden` is zero can indicate early cropping. These samples do not measure occlusion by scenery or the scope mask.

Also inspect the frames immediately before and after each `guard` change. A projected hand can remain inside the viewport while Unreal culls the weapon under its normal world bounds. The local mesh and weapon now keep their bounds through the correction. Switch spectator targets while zoomed and release the scope. The original projection and bounds should return on both targets.

Before the optical camera change, on the 35 shipping rigs, the three sniper lenses and eight test courses gave 14,700 samples during zoom transitions. The count with no projected body points fell from 3,033 to zero. All 296,205 movement and camera trace rows matched the baseline. These counts cover projection. To check actual rendering we also replayed the balcony and open lanes on Metal, Linux Vulkan and Windows D3D11 under Wine with DXVK.

To run the wardrobe regression, build the Mac editor and run `python3 Tools/Art/scope_coverage.py scope01` with a fresh lowercase tag. It discovers every installed `.pns` model, runs two stopped and six moving courses per sniper lens at 60 Hz, adds both stopped courses with red dot, reflex and prism upgrades, and ranks the results in `Saved/scope01.csv`. Each stopped course includes two aim presses and a real shot. The exercise checks the forward launch, locked-frame count, visibility and axis. Add `-NightBoreShot` to the rendered hold to compare the unjittered projection with the shot at 1, 5, 20 and 100 m. Use `-NightVaultGun=0 -NightRailTier=2` for a red dot. It fails on an incomplete route or scope cycle, or if the entire projected silhouette leaves the frame during a transition. Check the worst views in the renderer as well, especially when cover shortens the camera arm.

For the network check, use a fresh tag and an available loopback port. This starts a local host and guest with 160 ms of added delay each way, 15 ms of variation and 2% loss.

```sh
python3 Tools/check_salvage.py aimcheck1 --aim --lag --delay 160 --port 17825
```

The guest toggles aim, holds Shift, fires once with **C** held and once with **Left Control** held, then releases aim and resumes sprint input. The test checks that a delayed update never cancels the held scope and that the host saw both shots while crouched and aiming. It injects controller events. To also check native Mac input, enter practice, hold Left Control and left-click with a loaded gun. Verify that a round fires and the character stays crouched. Repeat while holding the right mouse button to aim. Open the map and check that Control-click works as a secondary click again.

The [solo audit](../Proof/Combat/Solo.json) compares equipped guns, rarity, loaded rounds, reserves and unused Nectar to the actors spawned by every elimination. Two accelerated matches checked 198 eliminations, 322 guns, 275 loose ammunition piles and 105 bottles of Nectar. The audit accounted for 19,295 rounds and found no duplicate or midair pickups. The [multiplayer check](../Proof/Combat/Network.json) uses two local Unreal processes, a rendered guest, 55 ms of added lag per direction, 15 ms variation and 2% packet loss. It includes two damage events in the same replication frame. See the guest's [shield hit](../Proof/Combat/GuestShield.png), [elimination](../Proof/Combat/GuestBurst.png) and [pickup](../Proof/Combat/Recovered.png).

To repeat the tests, build the editor module with `bash Tools/ue.sh editor`. Use fresh tags for each run to keep the logs and temporary lockers separate.

```sh
bash Tools/ue.sh exercise -NightSandbox -NightExercise=skipper -NightAuditLoot \
    -NightSkin=sol -NightOut=solo1 -NightCache=solo1 -NightSeed=324 -NightTempo=5 \
    -NightLimit=405 -NightHz=30 -NoVSync -nullrhi >Saved/solo1.log 2>&1
.venv/bin/python Tools/check_loot.py Saved/solo1.log
.venv/bin/python Tools/check_salvage.py guest1 --lag --render --publish
```

The duel mixes controlled damage with a live rifle shot. It checks the skin flash, a clean break, damage crossing the shield boundary, overkill, loot pickup, a duplicate upgrade and elimination by the storm. The [finish test](../Proof/Combat/Finishes.json) follows the moving weapon socket across all five guns. Both use temporary profiles and the game's audio mixer. The second command for each take trims the recording and updates its film under `Proof/Combat`.

```sh
.venv/bin/python Tools/Art/combat_reel.py take1 duel
.venv/bin/python Tools/Art/combat_reel.py take1 duel --publish
.venv/bin/python Tools/Art/combat_reel.py take2 finishes
.venv/bin/python Tools/Art/combat_reel.py take2 finishes --publish
```

### Elimination shader

The wardrobe splits the render mesh along the boundaries of irregular cells once per skin. It keeps all triangle positions, bone weights, texture coordinates and critical masks intact. The shot surface, damage model and saved skin file stay unchanged.

[The buffer audit](../Proof/Combat/Geometry.json) checks the actual index, position, texture, critical mask and skinning buffers before upload. Across 39 skins the boundaries add 344,664 render vertices to 2,503,065 referenced vertices, about 13.8%. All 3,055,004 triangles keep their original corners and winding. Four models cross the 16-bit index limit, so the audit also checks the 32-bit path. Use `-NightAuditFracture` in a Development session to check additional skins as they load.

When a player goes down within 76 metres at normal field of view, the client copies the last bone transforms into a temporary, non-colliding figure. It samples one point per piece on the posed surface and sends that small table to the GPU. The shader uses the replicated hit location to time the wave. Each piece has one pivot and a shared launch time, so it rotates without stretching the triangles between pieces. The remaining edges flare and dissolve. Zoom extends the range according to the projected size of the target, up to 330 metres. When eliminations arrive together, figures in view take priority, starting with those closest to the camera. The client keeps up to eight full figures at once and uses lighter particles for more distant eliminations or excess effects. The server handles placement, inventory and loot independently.

[Review the local capture checks](../Proof/Combat/Fracture.json). The [scoped view](../Proof/Combat/Scope.png) uses a 22° camera 140 metres from Sol. For the crowd test, two offscreen players die on the same tick as [eight players in view](../Proof/Combat/Crowd.png). Each visible player gets a full [breakup](../Proof/Combat/CrowdScatter.png). The test checks the collision settings, all ten rifles and the [settled loot](../Proof/Combat/CrowdLoot.png). Measured setup times cover CPU work to pose and submit the figure. They exclude the GPU draw, initial skin preparation and network time.

The [wardrobe check](../Proof/Combat/Roster.json) uses an independent four-frame capture for each of 34 playable models and five comparison meshes. It checks for visible changes inside the original silhouette and for fragments beyond it, using an empty stage as a reference. The [6,942-frame export](../Proof/Combat/Lab.json) checks the same three silhouettes in the encoded video against those stills.

To rebuild the material, check the five camera passes and publish the replay, run the commands below after building the editor module. Use a fresh tag on each recording. The still pass checks the first use of the shader as well as a moving corgi and an airborne student.

```sh
NIGHT_ART=Art/fracture_material.py bash Tools/ue.sh assets
NIGHT_WIDTH=1920 NIGHT_HEIGHT=1080 bash Tools/ue.sh exercise -NightSandbox \
    -NightExercise=sights -NightCombatVisit -NightShatter -NightFly -NightSkin=sol \
    -NightSeed=1324 -NightLimit=90 -NightHz=30 -NoVSync -ShowHud \
    -NightOut=plates1 -NightCache=plates1 >Saved/plates1.log 2>&1
NIGHT_WIDTH=1920 NIGHT_HEIGHT=1080 bash Tools/ue.sh exercise -NightSandbox \
    -NightExercise=sights -NightCombatVisit -NightShatter -NightFly -NightSkin=sol \
    -NightSeed=1324 -NightLimit=90 -NightHz=30 -NoVSync -ShowHud \
    -NightScopeFracture -NightFractureCrowd -NightOut=scope1 -NightCache=scope1 \
    >Saved/scope1.log 2>&1
.venv/bin/python Tools/Art/check_fracture.py plates1 --crowd scope1 --publish
.venv/bin/python Tools/Art/roster_fracture.py figures1 --render --publish
.venv/bin/python Tools/Art/check_cut.py cut1 --run --publish
.venv/bin/python Tools/Art/roster_reel.py lab1 --render
.venv/bin/python Tools/Art/combat_reel.py take3 shatter
.venv/bin/python Tools/Art/combat_reel.py take3 shatter --publish
.venv/bin/python Tools/Art/combat_review.py
.venv/bin/python Tools/Art/test-combat.py
```

For an independent comparison with the packaged game, keep the original editor captures in place. Build and archive a Development app, then run these checks with fresh names. The first command compares the same four camera cues per model, using the empty frame to isolate the three visible poses. The second exercises a guest's shield, elimination and pickup over loopback.

```sh
.venv/bin/python Tools/Art/check_cut.py cut2 --run --compare --publish \
    --app Builds/Development/PromptKnight.app
.venv/bin/python Tools/check_salvage.py guest2 --lag --render --publish \
    --app Builds/Development/PromptKnight.app
```

The optional labelled edit adds Sol's crest, the current weapon names and original game music. After the finish test, run `node Tools/Art/armory.cjs` with the dependencies listed in that file.

### Hit zones

- [Measured areas](../Proof/Validation/Balance.csv) include five hypothetical shapes below the playable entries. The broad body with a tiny head gets about **0.82× / 2.66×**. The small body with a large head gets **1.18× / 1.24×**.
- [Surface checks](../Proof/Validation/Surfaces.csv) compare the accelerated shot query to a second, double-precision depth renderer. See the [masks](../Proof/Validation/Surfaces.png).
- [Shot log](../Proof/Validation/Range.csv) and [test method](../Proof/Validation/Range.json) compare actual authority-side ammo use and shield and health loss with the expected results. The isolated test target has extra health so large hits can be measured in full. Each test makes fresh shots. Spreads depend on the spawned actor IDs, so a repeated test can give different pellet counts.
- [Aim experiment](../Proof/Validation/Spread.csv) includes misses. It integrates a Gaussian aim error centred on the visible silhouette or on the visible head, with standard deviations of 12, 31 and 62 cm per axis. Hidden heads fall back to silhouette aim. The comparison uses population standard deviation divided by mean expected damage across targets.
- [Aim points](../Proof/Validation/Focus.json) compare the silhouette and critical centroids with three additional targets. The bot's starting point comes from the actual posed skeleton. The two remaining points aim for a wide patch of exposed body or critical pixels. A two-pass distance transform estimates where the largest circle fits in each region. The [interactive study](../Proof/Impact.html) reads the labelled depth masks from this same test. [Playback validation](../Proof/Validation/Impact.json) checks the browser's result against the Unreal calculation.
- [Calibration history](../Proof/Validation/Calibration/Comparison.json) separates the initial 19 rigs used for tuning from subsequent tests. Variation in this simulation is a diagnostic. It cannot establish equal win rates. Cover, speed, visibility at different ranges and player skill still matter.

The implementation lives in [NightSurface.cpp](../Source/PromptsNight/NightSurface.cpp), [NightBalance.cpp](../Source/PromptsNight/NightBalance.cpp), [NightAim.h](../Source/PromptsNight/NightAim.h) and [NightFighter.cpp](../Source/PromptsNight/NightFighter.cpp). If the pose or mask rules change, bump the area revision before regenerating the baked measurements. When changing a slope, update the offline calculator and its tests too.
