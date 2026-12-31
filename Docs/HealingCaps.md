# Healing capacity and positional quick use

**Follow-up** — The [split-stack trial](Recovery.md) now uses two bottles per slot and separate pairs of health and shield fruit. The mixed-stack results below are the original baseline. In the CSV, split-2b-1f means two bottles per stack and room for one fruit effect. Split-2b-2f allows both effects in separate slots.

**Original proposal** — Trial one Nectar bottle per slot and two mixed fruit per slot. This keeps one slot worth up to 55 health in bottles or 50 points in fruit. With three guns and the other two slots split between those families, the change reduced simulated recovery by 18% at 12 chests while preserving one-second fruit recovery. A second bottle would cost another slot. Leave the three-bottle and three-fruit inventory ceilings intact. This study changes no game rules.

## What fits in one slot?

Means from 50,000 paired 12-chest routes. Stock is potential health plus shield before use. Recovery sums points actually restored over three breaks using only the quick-use button, fruit ahead of Nectar. The last column isolates first breaks lasting one second. Caps list bottles, green fruit and blue fruit. Green and blue share a stack, separate from bottles.

| Caps | Stock | Health restored | Shield restored | Total | One second |
|---|---:|---:|---:|---:|---:|
| 2 / 2 / 2, current | 146.15 | 59.84 | 17.79 | 77.63 | 20.55 |
| 1 / 2 / 2 | 98.79 | 47.53 | 16.26 | 63.79 | 20.55 |
| 1 / 3 / 2 | 101.40 | 48.78 | 16.26 | 65.04 | 21.12 |
| 1 / 2 / 3 | 101.37 | 47.53 | 17.43 | 64.95 | 20.85 |
| 1 / 3 / 3 | 114.11 | 51.69 | 21.60 | 73.29 | 27.27 |
| 2 / 3 / 2 | 148.76 | 60.84 | 17.79 | 78.63 | 21.12 |
| 2 / 2 / 3 | 148.73 | 59.84 | 19.18 | 79.02 | 20.85 |
| 2 / 3 / 3 | 161.47 | 62.90 | 23.31 | 86.21 | 27.27 |

Allowing three fruit of just one color adds only about one point over 1 / 2 / 2. Allowing three mixed fruit adds 33% to one-second recovery and almost erases the total reduction on dense routes. That makes fruit density a poor way to offset a bottle nerf if the aim is to reduce mid-fight healing.

| Chests | Current recovery | 1 / 2 / 2 | Paired change and approximate 95% interval | 1 / 3 / 3 |
|---:|---:|---:|---:|---:|
| 6 | 59.01 | 51.05 | −7.96 ± 0.15 | 53.70 |
| 12 | 77.63 | 63.79 | −13.85 ± 0.19 | 73.29 |
| 24 | 83.19 | 67.44 | −15.75 ± 0.20 | 82.34 |

## Position changes what fits into a short break

At 12 chests and current caps, putting Nectar first reduced one-second recovery from **20.55 to 6.35**. In 16.36% of all breaks, the next bottle took too long even though a green fruit would have fit. Three-break recovery fell from 77.63 to 73.02. Keeping direct numbered use alongside positional quick use lets players override this choice.

Quick use looks for health items in slot order while wounded. At full health it seeks shield fruit. If wounded with only shield supplies, using them via a separate manual action is still useful. Allowing an automatic shield fallback when health supplies run out increased recovery from 77.63 to 78.89 at current caps and from 63.79 to 66.97 at 1 / 2 / 2, fruit first.

## Reproduce and interpret

Run `node Tools/healing-caps.mjs > healing-caps.csv` from the game root. The script includes assertions for stack fit, timing, ordering and meter selection. Seed 1324, 50,000 independent routes per density, 150,000 total. The same loot and break sequence are replayed across all 32 combinations per route. CSV deltas use the current caps at matching density, order and shield rule. The half-width is 1.96 times the standard error of the paired differences. It measures simulation noise only.

- Like [the shared-slot study](Utility.md), assume a 26% bottle chance and a separate 25% fruit opportunity per chest, equally likely green or blue. Reserve up to one slot per family, take each item that fits in encounter order and ignore overflow. Each fruit costs the reciprocal of its color cap. With green at three and blue at two, one of each fits but a third mixed fruit does not. No weapon rolls or adaptive repacking.
- Three independent breaks have equal chances of lasting 1, 2.5 or 5 seconds. To test the full-health branch, one third start with full HP. Otherwise 10–90 HP are missing. Shield deficits range from 0 to 100. This differs from the earlier study, which always started wounded and used a different drinking strategy.
- Repeat quick use until the desired meter has no eligible item or the next action would overrun the break. Budget 2.05 seconds for 55 health from Nectar and 0.28 seconds for each 25-point fruit, including its lockout. Fruit applies immediately in game, so this timing convention is conservative. Excess points are lost. Unused items carry over.
- These are synthetic exposures, not live matches. There is no restocking, shield regeneration, player aim, interruption or tactical switching during a break. Compare recovery within this model. Before adopting caps, measure whether players actually trade a gun for a second bottle and how often they use fruit under fire.
