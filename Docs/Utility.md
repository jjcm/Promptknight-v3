# Weapons and utility in five slots

Trial five interchangeable slots with up to two Nectar bottles or two mixed fruit per stack. Keep ammo and Tidebreaker separate. Retain the existing limits of three bottles and three fruit. A third bottle or third fruit would cost another slot. This is an offline proposal only.

## What the choice costs

Means over 50,000 paired 12-chest routes. Recovery adds health and shield actually restored in three simulated breaks. Players fill unused utility slots with guns.

| Packing preference | Guns | Distinct classes | Recovery |
|---|---:|---:|---:|
| Separate supplies today | 5.00 | 4.35 | 124.11 |
| One stack of each, three per stack | 3.06 | 3.05 | 124.11 |
| One stack of each, two per stack | 3.06 | 3.05 | 104.27 |
| One stack of each, singles | 3.06 | 3.05 | 61.50 |
| Two bottles only | 4.03 | 3.94 | 63.96 |
| Two fruit only | 4.03 | 3.95 | 40.53 |
| Two bottles and up to three fruit | 2.45 | 2.44 | 116.97 |

Three per stack preserves all recovery with three guns. Singles halve recovery for the same weapon coverage. Pairs give up 16% at 12 chests and 21% at 24 (112.95 vs 142.30). A fully supplied player needs four utility slots to keep all six heals with pairs. Test whether players actually sacrifice a second weapon for that last fruit stack. Track slot choices, heals used, loot left behind and survival by squad size. The model gives no estimate of win rate or the combat value of another gun.

## Reproduce

Run `node Tools/utility.mjs > utility.csv` from the game root. Seed 1324, 50,000 routes each for 6, 12 and 24 chests. Stack zero denotes current storage. Other rows set maximum stacks for each family, always leaving at least one weapon. Full stock means three of each. Mean stock is potential points before overheal.

- Each chest rolls one weapon with Default Any class weights, 5% uniform gold rolls and three equally likely models per class. Duplicate models count once. Assume ideal selection for class coverage, ignoring rarity and upgrades.
- Assume 22% trail chests, one bottle in a third of the rest, and independently one fruit opportunity per four chests on average, equally likely health or shield. Keep the first three fruit. These are exposure assumptions, not measured player routes.
- Every policy sees the same loot and three independent deficits of 10–90 health and 0–100 shield with equally likely 1, 2.5 or 5 second breaks. No restocking, passive regeneration or interruptions. Treat Nectar as 55 health in 2.05 seconds and fruit as 25 points in 0.28 seconds. Drink first if missing at least 25 health, then use fruit for the larger remaining deficit when possible, then finish small health deficits with spare Nectar. Carry remaining items forward. This fixed policy can waste healing and does not anticipate future fights.
