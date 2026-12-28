# Dungeon Descent

A dark-fantasy adventure combining timed riddles, tactical combat, branching moral choices, and the truth beneath Aethoria. Choose a hero and descend through a cursed dungeon to rescue a princess believed to have been captured by the sorcerer Malvel.

Play through **all three connected floors**, from the flickering candlelit intro and animated main menu to Malvel's domain, four branching endings, and the unlockable 3-Act prequel campaign **Ashes of Falkreath**. Your hero, stats, health, reputation, and choices carry across the entire descent.

- **Play in your browser:** [dungeondescent.duckdns.org](https://dungeondescent.duckdns.org): full Web Edition (`web/`) with same-origin Global Leaderboards, optional player accounts, Cloud Codex sync, all 1,050 route-aware riddles, all 10 unique monster battle traits + 5 boss intents, Riddle Gauntlet pause/save/resume, and *Ashes of Falkreath*.
- **Download for Windows:** Grab the standalone single-file `Dungeon_Descent-Windows-x64.exe` from [GitHub Releases](https://github.com/ArjunRamphal/Dungeon_Descent/releases) (no DLLs or asset folders required). The desktop game starts in **fullscreen** (configurable in Settings and persisted between launches; press **F11** anytime to toggle fullscreen/windowed).

![Main Menu](docs/images/main-menu.jpg)

## Features

- **Four Distinct Heroes**: Warrior (*Cassio*), Ranger (*Halt*), Mage (*Elian*), and Rogue (*Asher*), each with a 6-stat hero selection breakdown, hero lore cards, balanced **1.5x primary-stat and Health** reward multipliers, and a unique once-per-battle tactical ability (**Shield Bash**, **Precision Shot**, **Arcane Surge**, **Shadow Step**).
- **Five Biomes Across Three Floors**: **The Frozen Depths (Ice) / The Overgrown Halls (Jungle)** on Floor 1, **The Sunken Sands (Desert) / The Haunted Halls (Ghost)** on Floor 2, and **Malvel's Domain (Lava)** on Floor 3, twenty-seven rooms in total with deterministic per-seed shuffling for opening rooms, Library books, and Shop items.
- **Tactical Combat: 10 Unique Monster Battle Traits & 5 Telegraphed Boss Intents**: Choose between **Standard Strike**, **Heavy Strike** (2 strikes), **Guard Strike** (25% counterattack), and your hero's **Class Ability**. Pre-fight **Combat Forecasts** and live hovered/focused action previews show exact normal damage, crit damage, and expected counterattack. Every single battle encounter has its own unique characteristic across all four difficulties:
  - **Ordinary Monster Traits (10 encounters):**
    - *Glacier Troll (Ice)*: **Runic Frost Club**: 1.5x counterattack on every even turn.
    - *Ice Golem (Ice)*: **Glacial Shell**: 30% damage reduction vs Standard/Guard; Heavy Strike, Crits, or Class Abilities pierce and permanently shatter the shell.
    - *Jungle Troll (Jungle)*: **Moss Regeneration**: Regenerates 10% Max HP after every exchange it survives.
    - *Jungle Golem (Jungle)*: **Tangled Vines**: Drains 1 strike on unguarded counterattacks on turn 2 and every 3rd turn after.
    - *The Sandwyrm (Desert)*: **Sandstone Ambush & Armored Scales**: Turn 1 eruption hits for 1.35x counterattack, and armored plates cut non-crit Standard/Guard hits by 25% (pierced by Heavy/Crit/Ability).
    - *Giant Scorpion (Desert)*: **Venomous Stinger**: Unguarded counterattacks inject Venom stacks (up to x3), dealing +20% base counter damage per stack after each surviving exchange.
    - *Restless Zombie (Ghost)*: **Undying Resilience**: Clings to 1 HP once on a killing blow unless slain by Heavy Strike, Critical Hit, or Class Ability.
    - *The Werewolf (Ghost)*: **Blood Frenzy**: Below 50% HP gains 1.45x counterattack and 100% counter lifesteal.
    - *Lava Mini Dragon (Lava)*: **Searing Scales**: Heavy Strikes provoke +30% extra counter backlash; favor Standard, Guard, or Class Ability.
    - *The Lava Knight (Lava)*: **Volcanic Stance**: Alternates odd turns (**Volcanic Plate**, 35% dmg reduction, Heavy/Ability pierce) and even turns (**Molten Cleave**, 1.65x counterattack).
  - **Telegraphed Boss Intents (5 guardians):**
    - *The Yeti (Ice)*: **Glacial Slam** (`2x` counterattack every 3rd turn)
    - *The Jungle Warden (Jungle)*: **Thorned Carapace** (`1.6x` counterattack on unguarded strikes; Guard/Ability bypasses thorns)
    - *Ahmose the Pharaoh (Desert)*: **Curse of the Sands** (`1.75x` counterattack + drains 1 strike unless Guarded/negated)
    - *Count Dracula (Ghost)*: **Blood Siphon** (`1.5x` counterattack + heals `2x` damage dealt)
    - *Malvel (Lava)*: **Arcane Ward** (`50%` damage reduction vs Standard/Guard; Heavy/Ability pierces) and **Obsidian Cataclysm** (`2.25x` counterattack)
- **1,050 Route-Aware Riddles & Pauseable Riddle Gauntlet**: Eight timed riddles per floor drawn without replacement from **1,050 dark-fantasy riddles** (**350 Easy**, **350 Medium**, **350 Hard**). Floors 1, 2, and 3 dynamically filter their riddle pools so you only encounter riddles matching your chosen biomes, hero lore, or general lore, never routes you did not visit. Consecutive correct answers build a **Riddle Streak Bonus**; high Observation (`> 30`) eliminates one false answer, and Wisdom extends timers by `floor(Wisdom / 2)` seconds. Challenge a random **90-riddle draw** (30 Easy, 30 Medium, 30 Hard sampled from all 1,050 riddles) with 3 lives in the standalone **Riddle Gauntlet** mode, complete with **Pause**, **Save & Exit (Resume Later)**, and **Discard**.
- **Easy, Medium, Hard & Impossible Difficulties**: Enemy health and counterattack profiles scale per tier while hero stats, rewards, riddles, and ending thresholds remain consistent.
- **Multi-Factor Final Score**: Final score accounts for **Hero Stats** (`x5`), **Ending Health** (`x10`), **Strikes Leftover in Battles** (`x10`), and a **Victory Completion Time Bonus** (`max(0, 1800 - seconds) x 2` on victorious runs), with a full 4-part score breakdown displayed after every descent.
- **Global & Local Leaderboards with Clickable Run Stats & Seed Replay**: Defaults to **All Difficulties** (with individual Easy / Medium / Hard / Impossible tabs), **Hero** and **Ending** filters preserving true board rank, multi-page pagination, and one-click **Replay seed**. **Click any recorded run row** to open its **Run Stats** overlay showing all 6 final hero attributes, 4-part score breakdown, biome route, battles won, leftover strikes, riddles solved, best streak, reputation, abilities used, playtime, and seed.
- **Chronicles of Aethoria (Codex, 22 Milestones, Cloud Sync & Ending Gallery)**: Persistent career statistics, per-hero records, Riddle Gauntlet high scores, an **Ending Gallery (`0/4`–`4/4`)** to revisit unlocked ending artwork, stories, and orchestral themes, and **22 unlockable milestones** (including *Ruthless Descent*, *Pure Steel* and *Duelist vs Malvel* across all four difficulties, *Seal Breaker*, *Ashes of Falkreath*, and *Iron Chronicle*). On the Web Edition, optional username/password accounts automatically merge and sync your Codex across devices.
- **Unlockable 3-Act Prequel Campaign: *Ashes of Falkreath***: Unlocked by earning the **Perfect Ending on Impossible difficulty** (*Seal Breaker*). Play through **15 narrative chapters** across three acts (*Eldred*, *Malvel*, and *Sophie*) with timed Parley encounters, tactical prequel battles, two branching Codas (*Last Doubt* and *Hollow Crown*), and a dedicated 9-track OGG soundtrack.
- **Custom Seeds, Daily Runs & Suspend Save**: Play with random seeds, alphanumeric custom seeds, or the deterministic Daily Run seed. Between timed riddles, pause (`Esc`) to adjust Audio & Display Settings, **Save & quit to menu (Suspend run)** with full mid-combat trait persistence, or discard back to the menu.
- **Four Branching Endings with Dedicated Orchestral Themes**: Good (*Hero of Aethoria?*), True (*Justice for Falkreath*), Bad (*Dungeon Demise*), and Perfect (*A Crown in Ashes*: win all **9 battles**, solve all **24 riddles**, and earn **9 reputation**).

See the [floor-one](docs/FLOOR_ONE.md), [floor-two](docs/FLOOR_TWO.md), and [floor-three](docs/FLOOR_THREE.md) guides for routes and rewards, and the [combat balance guide](docs/COMBAT_BALANCE.md) for stat tables and simulation results.

## Screenshots

| Hero Selection & Stat Breakdown | Floor 1 Combat & Active Monster Trait |
| --- | --- |
| ![Hero selection with 6-stat breakdown](docs/images/hero-selection.jpg) | ![Glacier Troll with active Runic Frost Club trait and live counter preview](docs/images/floor-one-combat.jpg) |

| Floor 2 Guardian (Ahmose the Pharaoh) | Final Confrontation with Malvel |
| --- | --- |
| ![Ahmose the Pharaoh boss battle](docs/images/floor-two-desert.jpg) | ![Malvel with Obsidian Cataclysm telegraph](docs/images/floor-three-lava.jpg) |

| High Scores (All Difficulties & Filters) | Clickable Run Stats Overlay |
| --- | --- |
| ![High Scores defaulting to All Difficulties with Hero and Ending filters](docs/images/leaderboard-filters.jpg) | ![Full Run Stats overlay showing attributes, score breakdown, and route](docs/images/leaderboard-run-stats.jpg) |

| Chronicles of Aethoria (Codex & Milestones) | Ashes of Falkreath (3-Act Prequel Campaign) |
| --- | --- |
| ![Codex Career Summary and Milestones](docs/images/codex-milestones.jpg) | ![Ashes of Falkreath prequel campaign Act I](docs/images/prequel-act1.jpg) |

## Build and run on Windows

Prebuilt standalone executables are published automatically under [GitHub Releases](https://github.com/ArjunRamphal/Dungeon_Descent/releases). To build locally from source:

1. Install Visual Studio 2022 with **Desktop development with C++**, the MSVC v143 toolset and a Windows SDK.
2. Open `Dungeon_Descent.sln`.
3. Select **Standalone | x64** and build to make a single executable. The first build requires Git, CMake 3.24+ (or Visual Studio's **C++ CMake tools for Windows**) and an internet connection to compile the pinned dependencies.
4. Run with **Ctrl+F5**, or share just **`dist/Dungeon_Descent.exe`**.

Standalone includes SFML, the Visual C++ runtime, images, fonts, OGG music/narration, window/EXE icon, and story files. No additional DLLs or asset folders need to accompany the EXE. On first launch it prepares a private asset cache under `%LOCALAPPDATA%\DungeonDescent\assets`; later launches verify and reuse it. See [standalone builds](docs/STANDALONE.md) for details and the PowerShell build command.

For faster development builds, **Debug | x64** and **Release | x64** use the bundled SDK and copy assets and DLLs beside the game in `build/x64/<configuration>/`. Keep that entire output together when running those builds.

The desktop client is native C++17 / SFML 3.0.0. For CMake, Linux, tests, asset paths, and troubleshooting, see [development setup](docs/SETUP.md). For running the Web Edition & Global API server (`server/`), see [server/README.md](server/README.md).

## Controls

| Input | Action |
| --- | --- |
| Left click | Select a button, filter pill, stat tooltip target, or click any leaderboard run row to view its full stats. |
| `1`–`4` | Select a displayed numbered choice or tactical combat action. |
| `Tab`, `Shift+Tab`, Up/Down | Move between controls. |
| `Enter` / `Space` | Activate the selected control; quick Standard Strike in combat. |
| Left/Right, Page Up/Down, mouse wheel | Turn story pages or leaderboard pages. |
| `I` | Cycle through hero stat tooltips on the HUD. |
| `M` | Open/close the floor map between timed riddles. |
| `Esc` | Pause/resume between timed riddles (or pause Riddle Gauntlet to save/discard), close an overlay, or go back. |
| `V` | Mute/unmute music, sound effects and intro narration. |
| `F11` | Toggle fullscreen (saved automatically). |

Timed descent riddles cannot be paused. Pause, save & quit, discard-to-menu, settings, map and hero-lore controls are disabled while a dungeon riddle countdown runs; switching windows or opening the quit confirmation does not stop it. (Standalone **Riddle Gauntlet** runs can be paused and saved to resume later.)

After reading an ending, **View your journey** (or `Esc`) opens your final results and multi-factor score breakdown alongside the leaderboard. On Desktop, type **three letters**, use **Backspace** to edit, and press **Enter** to save (or `Esc` to skip). On Web, sign in to post globally under your username or save locally as a guest. Click any saved run on the leaderboard (or navigate with `Tab` and press `Enter` on **Stats**) anytime afterward to revisit its full statistics. See [leaderboards](docs/LEADERBOARDS.md) for storage, filtering, seed replay, and ranking details.

**Accessibility:** Both Desktop and Web Editions support **Reduced Motion** (disabling candle flicker, animated menus, screen shake, and combat flashes, auto-detected from OS preferences on Web) and full keyboard navigation including leaderboard Run Stats inspection. Players using screen readers or assistive technologies are encouraged to use the **Web Edition**, which includes WCAG 2.1 AA contrast, modal focus trapping, ARIA progress/status announcements, a skip-to-content link, and an option in Settings to disable single-key shortcuts.

## Repository layout

| Path | Contents |
| --- | --- |
| `Dungeon_Descent.sln` | Native SFML Visual Studio solution. |
| `CMakeLists.txt` | Portable desktop game, standalone packer, and CTest build. |
| `.github/workflows/ci.yml` | GitHub Actions CI validating Linux SFML builds/tests and Windows MSVC solution + rules tests. |
| `.github/workflows/pages.yml` | GitHub Pages deployment workflow for the Web Edition. |
| `.github/workflows/release.yml` | GitHub Actions release workflow building and attaching the standalone Windows x64 EXE + SHA-256 checksum to GitHub Releases. |
| `src/DungeonDescent/StartScreen.cpp` | Entry point, asset discovery and startup errors. |
| `src/DungeonDescent/AppIcon.rc` | Windows executable & taskbar icon resource script. |
| `src/DungeonDescent/sfml/` | SFML interface (`GameApp`), three-floor run rules (`DungeonRun`), prequel campaign (`PrequelRun`), procedural SFX (`SoundEffects`), and local leaderboards (`Leaderboards`). |
| `src/DungeonDescent/portable/` | Embedded assets (`AssetBundle`), OS file locking (`FileLock`), suspend-save (`SuspendSave`), settings (`Settings`), and Codex/Gallery persistence (`Codex`). |
| `web/` | Browser-playable Web Edition (full parity engine, candle intro, animated menu, prequel campaign, Gauntlet save/resume, Global & Local Leaderboards, and Cloud Codex). |
| `server/` | Zero-dependency Node.js + built-in SQLite (`node:sqlite`) backend for Player Accounts, Global Leaderboards (with full run stats), Cloud Codex sync, and static Web Edition hosting. |
| `assets/` | Full-bleed 1:1 artwork, fonts, candle & menu animation frames, OGG music/narration, window icon, and story + 1,050 route-tagged riddle files. |
| `tests/` | C++ rules, 16,384-run combat balance, suspend-save, codex/settings, prequel, asset-bundle, leaderboard, and headless SFML graphics tests, plus Node.js Web Engine and Global API test suites. |
| `tools/CombatBalance.cpp` | Reproducible simulation of the real combat/run rules. |
| `tools/Build-Standalone.ps1` | Windows single-executable build, DLL-import validation, and isolated smoke check. |
| `third_party/SFML-3.0.0/` | Bundled Windows SDK and original notices. |
| `docs/` | Setup, standalone builds, routes and rules for each floor, leaderboards, combat balance, and screenshots. |
| `build/` | Ignored generated output. |
| `dist/` | Ignored standalone executable, ready to share. |

## Authors

Developed as a **COMP315 Group 7** project.

- Lokadi Naicker
- Arjun Ramphal
- Darian Robert
- Ashutosh Maraj
- Zaid Kajee
- Sikhulile Dlamini
- Keolin Naicker
- Zaheera Ganie
- Nafees Abdulla

SFML and its bundled files retain their original notices. See [third-party information](third_party/README.md).
