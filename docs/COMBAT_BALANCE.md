# Combat difficulty and balance

Choose **Easy**, **Medium**, **Hard** or **Impossible** after selecting a hero and before opening the first door. Easy is the default and uses the previous version's exact enemy health and damage. The selected level is fixed until the descent ends and appears in the game HUD and journey results. Before starting, Escape or **Change difficulty** returns to the selection screen without losing the chosen hero.

![Difficulty selection](images/difficulty-selection.jpg)

Difficulty changes only enemy maximum Health and counterattack damage. Starting hero stats, class bonuses, stat rewards, critical-hit rules, strike counts, room choices, reputation, riddles, countdowns, loot and ending requirements are the same on every level. Enemies use fixed profiles; they do not secretly scale with the hero's class, current Health or damage. All four endings remain governed by their existing conditions.

## Enemy stats

Each cell is **Health / damage per counterattack**. The opening encounter is the shuffled battle among rooms 1–3. The later encounter is room 5 on floors 1 and 3, and room 8 on floor 2. Guardians include Malvel. Biome variants use the same combat profile.

| Floor | Encounter | Easy | Medium | Hard | Impossible |
| --- | --- | --- | --- | --- | --- |
| 1 | Opening | 18 / 1.75 | 24 / 2 | 30 / 2.5 | 34 / 2.75 |
| 1 | Later | 22 / 1.75 | 30 / 2 | 38 / 2.75 | 44 / 3 |
| 1 | Guardian | 45 / 2.25 | 85 / 3 | 115 / 3.75 | 135 / 4.25 |
| 2 | Opening | 50 / 2.25 | 90 / 2.5 | 115 / 4.5 | 120 / 4.75 |
| 2 | Later | 50 / 2.25 | 95 / 2.5 | 125 / 5 | 130 / 5.25 |
| 2 | Guardian | 190 / 3.5 | 460 / 4 | 630 / 6.25 | 670 / 6.5 |
| 3 | Opening | 195 / 4.5 | 310 / 6.75 | 360 / 7.75 | 410 / 8 |
| 3 | Later | 270 / 5 | 435 / 7.5 | 510 / 8.75 | 580 / 9.25 |
| 3 | Malvel | 750 / 6.5 | 1650 / 10.25 | 1990 / 11.5 | 2300 / 12 |

The profiles live in `BalanceConfig` in `src/DungeonDescent/sfml/DungeonRun.h` and `ENEMY_BALANCE` in `web/js/engine.js`. Raising a mode always increases enemy Health and never reduces its counterattack damage, and every guardian strictly scales across floors (`Floor 1 < Floor 2 < Malvel`). Combat previews and active fights show these values, including fractional damage. Killing blows still prevent retaliation. A failed ordinary fight still retreats with the existing penalty; a failed guardian never counts as a clear.

## Why the profiles differ by encounter

All four classes share flat `1.0x` primary stat growth and uniform `1.5x` Health growth on all-stat rewards (with `0.95x` all-stat reward scale, `Accuracy / 50` crit chance capped at `95%`, `floor(Agility / 10)` bonus strikes, and `+5%` 5-riddle streak bonus). Removing class-specific primary growth multipliers and tuning crit/strike scaling prevents Floor 2 and Floor 3 stat snowballing so Malvel and Floor 2 Guardians remain genuine threats rather than being defeated in 4 hits.

## Measured results

Validated across 768,000 runs (`1,000` seeds per biome route) via `tools/balance_optimizer.py` (6/6 Acceptance Gates passed). Under the intent-aware `smart` policy at 90% riddle accuracy:

| Difficulty | Warrior | Ranger | Mage | Rogue | Mean (@90%) | Mean (@100%) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Easy** | 99.3% | 99.4% | 99.5% | 99.9% | **99.5%** | **100.0%** |
| **Medium** | 64.8% | 60.1% | 74.4% | 88.0% | **71.8%** | **100.0%** |
| **Hard** | 22.0% | 16.2% | 28.6% | 58.4% | **31.3%** | **86.3%** |
| **Impossible** | 4.0% | 1.4% | 10.2% | 32.2% | **12.0%** | **52.0%** |

Death distribution is spread across all three floors: Hard (`F1 38% / F2 45% / F3 17%`) and Impossible (`F1 52% / F2 30% / F3 18%`). `CombatBalance` evaluates six policies (`power`, `reputation`, `survival`, `tactical`, `smart`, and `casual`):

- **Power:** attempts every battle using `Standard Strike`, takes encounter stat rewards, selects primary-stat books, and prefers class-relevant shop items. It drinks at respite below `45 * floor` Health and otherwise searches for stats.
- **Reputation:** attempts every battle using `Standard Strike`, makes all reputation choices, reads the lava diary, drinks on floor 1 and chooses its shop book. Elsewhere it uses the same book/item/healing policy as Power.
- **Survival:** uses Power choices, but skips an ordinary fight when its estimated hit count exceeds the minimum available strikes or would leave less than `25 * floor` Health. Guardians are always fought.
- **Tactical:** uses Power room choices, then selects turn-by-turn combat actions (`Standard Strike`, `Heavy Strike` for finishing bursts, `Guard Strike` to mitigate retaliation when low on Health, and the class's once-per-battle active ability).

The estimate uses the displayed enemy stats and the hero's expected critical-hit damage. It is a heuristic, not a search for the best route. Answer correctness uses a separate seeded generator, keeping the same accuracy policy across levels even when additional attacks consume different combat rolls.

## Reproduce the balance run

The simulator is optional and needs C++17/CMake, with no SFML or display:

```sh
cmake -S . -B build/balance -DCMAKE_BUILD_TYPE=Release -DDD_BUILD_GAME=OFF -DBUILD_TESTING=OFF -DDD_BUILD_BALANCE=ON
cmake --build build/balance --config Release
build/balance/dungeon_balance assets 1000 100 > build/balance/answers-100.csv
build/balance/dungeon_balance assets 1000 80 > build/balance/answers-80.csv
```

For a Visual Studio CMake generator, the executable is `build/balance/Release/dungeon_balance.exe`. CSV rows include per-policy/class floor-clear rates, completion, all-nine victories, perfect endings, mean guardian attack counts and remaining Health. Guardian attack means include all attempts that reached that guardian, including losses.

### Extended sweeps, overrides, and Google Colab optimization

`dungeon_balance` also supports multi-threaded parameter sweeps without recompiling, plus intent-aware `smart` and `casual` policies and per-encounter death telemetry:

```sh
# Print the active C++ BalanceConfig as JSON
build/balance/dungeon_balance --dump-config > balance.json

# Run a multi-threaded sweep across policies and riddle accuracies with JSON telemetry
build/balance/dungeon_balance --assets assets --seeds 500 --accuracies 60,80,100 \
  --policies casual,power,tactical,smart --format json --config balance.json

# Test single-parameter overrides inline (enemy HP/damage, growth multipliers, scaling divisors)
build/balance/dungeon_balance --assets assets --difficulties impossible --policies smart \
  --seeds 250 --extended --override hero_primary_growth=1.0,1.0,1.0,1.0 \
  --override enemy.3.2.2.hp=3200 --override enemy.3.2.2.dmg=28
```

For large 250,000 to 500,000+ run parameter sweeps and automated Optuna tuning against target win-rate curves, open [tools/balance_sweep.ipynb](../tools/balance_sweep.ipynb) in Google Colab (or locally in Jupyter). Once pushed to `main`, it can be launched directly via:
`https://colab.research.google.com/github/ArjunRamphal/Dungeon_Descent/blob/main/tools/balance_sweep.ipynb`

## Regression checks

`combat_difficulty_tests` plays 16,384 additional seeded full-battle attempts. It checks actual retaliation, killing blows, increasing profiles, floor carryover, locked difficulty, unchanged starting stats and non-combat rewards/timers, valid terminal states and genuine victories. The existing 800 first-floor and 1,600 three-floor regression runs continue to use Easy, as do the four-ending checks.

Actual SFML input/render checks select all modes, inspect battle previews and fights, carry the level through floor transitions, show it in results and reject in-run mode changes. They also preserve fullscreen/F11, lore selection and unpausable timed riddles. Linux builds and all four CTest checks pass; Windows compilation and audible playback still need testing on Windows.
