# Inventory and recovery trials

## Recommendation

Keep the fixed right-hand rack, separate health and shield stacks, and allow two bottles per slot. Keep 55 HP after 2.05 seconds as the control. If testing a new tradeoff, compare it against **40 HP after 2.05 seconds with two per slot**. Only trial a full heal as a scarce alternative that consumes a slot. Test it with the 40 HP variant so players have a reason to carry it.

The fixed layout keeps drag targets stationary. A short summary follows selection. On request the full comparison covers the left side. The bottom belt matched the hotbar but obscured nearby ground loot. The opposite-edge layout required longer pointer movements. Inline expansion moved neighbours while browsing. The earlier two-column layout is strongest for deliberate comparison, with the greatest cost to visibility.

## Stack behavior

Use `node Tools/healing-caps.mjs` for the [paired routes](HealingCaps.md). At 12 chests with a single bottle stack and one fruit stack, taking the first available fruit effect and keeping only matching refills reduced expected recovery from 77.63 to 73.20 across three breaks. One bottle per slot with separate effects reduced it to 59.50. Letting a player spend a third slot for the other fruit effect raised it to 85.47 with two bottles. The two-fruit-slot policy uses 2.57 utility slots on average, versus 1.94 for the single-fruit-slot policies. Each family still has a three-item ceiling. Recovery includes shield and uses health fruit before Nectar.

In Fukuoka's split-stack solo exercise, seed 324 with storm tempo 5, the loot audit reconciled 99 eliminations, 162 guns, 56 bottles and 147 ammo piles. No carried fruit dropped. The rendered inventory and orchard exercises checked fruit handling separately. This is functional evidence, with no estimate of multiplayer win rates.

## Does a long full heal earn a slot?

Mean HP restored starting at 20 HP with one fully stocked slot. Columns give the mean time before interruption under three assumptions. The final column gives the chance of receiving nothing with six seconds of mean safety.

| Contents and timing | 2.5 s | 6 s | 12 s | Zero at 6 s |
|---|---:|---:|---:|---:|
| Two 25 HP fruit, instant | 47.37 | 48.85 | 49.40 | 0% |
| Two 55 HP bottles, 2.05 s each | 29.22 | 51.67 | 64.04 | 29% |
| One 55 HP bottle, 2.05 s | 24.36 | 39.08 | 46.29 | 29% |
| Two 40 HP bottles, 2.05 s each | 25.50 | 48.58 | 62.06 | 29% |
| Two 55 HP bottles, 3.25 s each | 16.84 | 40.42 | 56.44 | 42% |
| Full after 4 s | 16.19 | 40.98 | 57.24 | 49% |
| Full after 6 s | 7.35 | 29.49 | 48.47 | 63% |
| Full after 8 s | 3.30 | 21.15 | 41.12 | 74% |
| 20 HP every 1.2 s up to 100 | 27.76 | 49.73 | 62.59 | 18% |

Two standard bottles can fill any surviving health bar in 4.1 seconds and pay out the first 55 HP halfway through. A single six-second full heal loses that comparison, even in cover. A four-second full heal offers little extra speed. Gradual recovery avoids most zero outcomes but overlaps both fruit and bottles. The 40 HP pair creates a real gap below 20 HP, and a 45 HP deficit requires two doses instead of one.

Stock matters across fights. With two independent 80 HP deficits and six seconds mean safety, two regular doses restored 74.62 HP in total versus 58.78 from two six-second full heals. At twelve seconds mean safety, the full-heal pair overtook regular doses 97.08 to 80.31. A stackable full heal is a strong supply of recovery in cover. Track time in cover, cancelled uses, item depletion, and slots sacrificed before increasing its availability.

## Method

Run `node Tools/recovery.mjs` and `node Tools/recovery.mjs --twice`. Each profile sees the same 100,000 sampled interruptions at each pressure setting. Single breaks start with 20, 55 or 80 HP. The paired test resets the deficit to 80 HP twice while preserving remaining stock. Safe times are exponential, truncated at 12 seconds. These are scenario assumptions. Each player starts immediately and keeps using items until full, empty or interrupted. Fruit applies immediately with 0.28 seconds between uses. Completed bottles chain without input latency. Full heals pay only on completion. Interrupted uses retain the item except for gradual recovery, which spends the item on start and retains completed pulses. The model excludes movement, damage during use, death, loot rarity, inventory switching and restocking. It measures restored HP, not survival.
