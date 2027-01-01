# Exact-model salvage study

**Decision for a prototype.** Let each player mark two carried models and store five tokens total. Keep better finds and prize chests valuable. Test this without changing weapon damage, drop weights or ammo. This is an offline proposal. The inventory branch still uses held duplicate upgrades.

## Special slots preview

Add `-NightSpecialPreview` to the [inventory exercise](Combat.md#inspect-your-weapons) in a development build. The strip above the five inventory slots shows two exact-model pins and one medallion socket. Progress appears only on the individual pins. The five-token limit below belongs to the economy study. Filled diamonds are banked tokens. The whole row of diamonds is the cost of the next rank. The sample follows Reefcat and Sunstreak as they move, and shows an unpinned space when either is absent. Use a fresh output tag.

The preview is read-only. It creates no token balance, passive bonus or extra cargo capacity. Leave the strip out of normal matches until real special items exist. The medallion count remains a design choice.

## Why change it?

The current merge grants one rank above the better copy, capped at Legendary. A Common duplicate can turn a newly found Epic into a Legendary immediately. Even two Uncommons jump to Rare. The model below reproduces strong late-game convergence among players who recover weapons from fights. It does not establish that every player gets gold or that the game clears loot faster than another game.

## Proposed player choices

1. In the inventory, pin up to two exact models, independent of hotkey order. A Sunstreak token cannot upgrade Horizon. Require the player to choose before consuming a duplicate. Keep a pin until the gun leaves the rack or the player deliberately clears it. Show the cost of clearing a pin before confirmation. Free repinning at every pickup would undermine the choice.
2. Tap E for a better copy of the same model, leaving the previous one on the ground. Keep the new copy’s actual tier. For an equal or weaker duplicate of a pinned model, hold E to salvage. Preview the credited amount, any overflow and the next cost before consuming anything. A rejected pickup leaves the gun intact.
3. Show both projects and the shared capacity beside ammo. Spend explicitly on the selected weapon. No automatic salvage, no tier skips, and at most one rank from one sacrifice. A higher-tier replacement keeps existing progress for that model unless it is already Legendary. No token transfer on death. Preserve normal weapon and ammo drops.
4. Allow clearing unwanted progress so a partial second project cannot permanently block the first. Make the player confirm a discard. A dropped and recovered gun must never generate new tokens from nothing.

| Next tier | Exact-model cost | Salvaged tier | Yield |
|---|---:|---|---:|
| Uncommon | 1 | Common | 1 |
| Rare | 2 | Uncommon | 2 |
| Epic | 3 | Rare | 3 |
| Legendary | 4 | Epic | 4 |

Accept credit only up to the next cost and remaining storage. For example, an Epic Riptide takes four Common Riptides or two Uncommons to reach Legendary. A single Epic duplicate is enough. No other shotgun counts. The model assumes immediate spending when funded. Explicit spending could increase storage pressure.

## Paired encounter results

Each column uses the same 50,000 generated streams across policies. Percentages refer to holding at least one Legendary unless noted.

| Opportunities | Current merge | Two pinned models | Pinned with combat bonus |
|---|---:|---:|---:|
| 6 ordinary chests | 13.4% | 7.3% | 7.3% |
| 12 ordinary chests | 35.7% | 14.6% | 14.6% |
| 24 ordinary chests | 83.4% | 28.7% | 28.7% |
| 13 ordinary chests | 40.1% | 15.8% | 15.8% |
| 12 ordinary and one guaranteed gold chest | 67.8% | 36.7% | 36.7% |
| 12 ordinary and two defeated inventories | 81.6% | 30.3% | 35.9% |

**Early availability.** In the first six encounters the current rule leaves 4.8% of offered guns on the ground. Tier-weighted salvage without advance selection leaves 8.3%. Two pinned models leave 12.7%, about 0.47 additional guns per six encounters. After 12 the corresponding shares are 32.5%, 37.0% and 47.6%. Count a displaced gun as one left behind. This measures weapon availability, not unopened chests, travel time or the quality of leftovers.

**Where gold comes from.** A normal chest rolls gold 5% of the time, then Legendary 25% of the time. The direct Legendary chance across 12 independent chests is 1 − 0.9875¹², about 14.0%. In the pinned simulation only 0.6% of runs craft a Legendary within 12 chests, versus 24.5% with merging. Finding a better copy directly does not count as crafting. These events can overlap. Reducing the 12-chest rate much below 14% would require changing direct drops or acceptance behavior.

**What binds.** Four versus five tokens gave 28.1% versus 28.7% Legendary after 24 chests. At least one capacity rejection occurred in 1.28% versus 0.14% of those runs. Five tokens allow a final four-token upgrade alongside one saved token. Choosing models does more to preserve early weapons than shrinking the wallet. A single token per sacrifice made crafting exceptionally rare, even late. Losing a model bet should still leave useful upgrades possible.

## Paired 100-player lobby model

2,000 schedules per policy and recovery assumption, 20,000 final-ten observations each. Keep encounters and winners fixed across policies. Each player starts with four ordinary chests. Random eliminations reduce the lobby to 50, 25 and 10, with two additional chests per survivor at each checkpoint. That is 570 chests per lobby. Each winner has a 50% or 100% chance to inspect the defeated player's full rack, including guns acquired through previous fights. Unspent tokens disappear. The simulation does not recycle abandoned guns.

| Final ten with a Legendary | Current | Two pins | Two pins and combat bonus |
|---|---:|---:|---:|
| Half of defeated racks recovered | 60.4% | 25.5% | 28.7% |
| Every defeated rack recovered | 83.9% | 49.4% | 56.7% |
| No eliminations, either recovery rate | 27.5% | 12.0% | 12.0% |
| 1–2 eliminations, half recovery | 52.7% | 21.7% | 23.6% |
| 3+ eliminations, half recovery | 76.8% | 33.0% | 38.4% |

The optional bonus grants two extra matching credits on a sacrificed defeated weapon. Defer it initially. Even without it, combat and guaranteed prize chests retain a substantial advantage. If testing it, bind the bonus to the defeat and prevent repeated credit from exchanging or dropping a gun.

## Limits and next test

This is a loot model, not Unreal match telemetry. Independent chests use the default jade weights from Config/DefaultGame.ini, uniform models and gold classes, and the rarity thresholds in NightChest.cpp. It omits local biome overrides, movement, storm, teamwork, sightlines, preferred weapons, ammo demand and combat advantages from better gear. No first-party data from other games was used. Players accept the first five distinct models and replace their lowest tier only with a better one, breaking ties by oldest. Pinned players invest in the oldest two carried models, filling a vacancy on replacement. Actual players might optimize much more aggressively. The two defeated inventories in the encounter study each start from seven independent ordinary chests. The simulated lobby uses the same policy for all players and is a sensitivity test, not a forecast.

Before shipping, measure late-game Legendary counts by eliminations, direct versus crafted tiers, unused tokens on death, and guns still reachable 60 seconds after the first visitor. Compare against the same map seeds and split results by area. Watch for players abandoning an early bet too often or feeling locked out after finding a new favorite. Validate that ground loot remains useful to a second visitor.

## Reproduction

Run from the project root with Node. Both commands use seed 1324.

```sh
node Tools/salvage.mjs > salvage-results.csv
node Tools/salvage.mjs --lobbies > salvage-lobbies.csv
```

Policy names in the CSV use `combine` for current merges, `marked` for the proposed five-token pins, `tight` for four-token pins, `bounty` for pins plus the combat bonus and `ranked` for tier-weighted tokens without advance pins. Other policies give one token per sacrifice. Their costs, capacities and maximum simultaneous balances are listed in the simulator. Storage rejection counts at least one blocked attempt in a stream, excluding deliberate passes on unpinned models.
