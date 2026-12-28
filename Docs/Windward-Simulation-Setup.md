# Windward simulation: setup guide

This branch adds the game's metrics and mechanics, following *Windward: Core Design*. The rules match the browser demo, which was playtested for balance.

> **Status:** compiles on Unreal 5.8.4. The Data Assets, grid size, simulation actor, starting town and build menu have already been set up by `Tools/windward_setup.py`, and a headless test run ticked through 2025 as expected. The manual steps below are only needed to redo or change the setup. Re-running the script is safe, because it updates assets instead of duplicating them:
>
> `E:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe Builder.uproject -run=pythonscript -script="<repo>/Tools/windward_setup.py" -unattended -nullrhi` (with the editor closed).

## What was added

| File | What it does |
| --- | --- |
| `Source/Builder/WindwardBuildingData.h/.cpp` | A Data Asset per building type: footprint, cost, power, jobs, pollution, noise, rings, embodied CO₂, mesh |
| `Source/Builder/WindwardSimulation.h/.cpp` | The town simulation actor: time, weather, power networks, batteries, blackouts, pollution, noise, happiness, jobs, money, zone growth, carbon budget, goal stars, citizen messages |
| `Source/Builder/CityPlayerController.h/.cpp` | Now places buildings and roads through the simulation, plus power lines, zones and bulldoze. Old behaviour still works if no simulation is in the level |

## Setup in the editor

1. **Build the project.** Close the editor, open `Builder.slnx` in Visual Studio, and build `BuilderEditor` (Development Editor).
2. **Make the grid big enough.** Select the `BP_GridManager` in the level and set `GridSizeX = 48`, `GridSizeY = 32` (the doc's final map is 128 × 128). The current tile size is 200 units, while the doc says 800; see "Open questions".
3. **Create the building Data Assets.** In the Content Browser: right-click → Miscellaneous → Data Asset → `WindwardBuildingData`. Make one per row below, in `Content/CityBuilder/Buildings/`.
4. **Place the simulation.** Drag `WindwardSimulation` from the Place Actors panel (search "Windward") into the level. Fill in:
   - **Zone Growth:** `GrowHouse = DA_House`, `GrowFlatBlock = DA_FlatBlock`, `GrowWorkshop = DA_Workshop`, `GrowFactory = DA_Factory`.
   - **Starting Town:** roads and buildings (see below).
5. **Set the build menu.** Open `BP_CityPlayerController` → Class Defaults → Windward → `BuildMenu`. Add the player-buildable assets: Park, Community Solar, Community Wind, Small Wind, Battery.
6. **Press Play.** The top-left shows the date, the four goals with stars, power right now and money. Zones, power lines and pollution are drawn with debug lines until real overlays exist.

## Building Data Assets (starting values)

| Asset | Role | Footprint | Cost | Power use (kW) | Max output (kW) | Jobs | Residents | Income | Pollution / radius | Noise / radius | Happiness bonus / radius | Other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| DA_House | Home | 1×1 | 0 | 1 | | | 4 | | | | | |
| DA_FlatBlock | Home | 2×2 | 0 | 3 | | | 12 | | | | | |
| DA_Workshop | Industry | 2×2 | 0 | 80 | | 10 | | 30 | 20 / 2 | 5 / 2 | | |
| DA_Factory | Industry | 3×3 | 0 | 160 | | 30 | | 80 | 40 / 3 | 10 / 3 | | |
| DA_Park | Park | 1×1 | 20 | | | | | | | | 10 / 3 | Pollution cleaning 5 / 2 |
| DA_Market | Market | 3×3 | 0 | 20 | | 15 | | | | | 10 / 10 | Untick Player Can Place / Remove |
| DA_TownHall | Service | 3×3 | 0 | 20 | | | | | | | | Untick Player Can Place / Remove |
| DA_School | Service | 3×2 | 0 | 20 | | | | | | | | Untick Player Can Place / Remove |
| DA_Clinic | Service | 2×2 | 0 | 20 | | | | | | | | Untick Player Can Place / Remove |
| DA_CoalPlant | Coal Plant | 6×6 | 0 | | 5000 | 80 | | | 80 / 6 | 10 / 4 | | CO₂ per MWh 1.0. Untick Player Can Place / Remove |
| DA_SmallWind | Wind | 1×1 | 350 | | 10 | | | | | | | Embodied CO₂ 2 |
| DA_CommunityWind | Wind | 2×2 | 4000 | | 500 | | | | | 10 / 3 | | Embodied CO₂ 120 |
| DA_CommunitySolar | Solar | 3×3 | 2700 | | 250 | | | | | | | Embodied CO₂ 60 |
| DA_Battery | Battery | 3×2 | 3500 | | | | | | | | | Capacity 2000 kWh, rate 500 kW, efficiency 0.9, embodied CO₂ 40 |

The factory and workshop use half the doc's power, matching the browser playtest. Without this, even 7 turbines and 6 batteries couldn't keep the lights on.

## Starting town (same layout as the browser demo, needs a 48 × 32 grid)

**Starting Roads** (all with power lines ticked):

| Start | End |
| --- | --- |
| (8, 15) | (33, 15) |
| (13, 10) | (13, 20) |
| (20, 10) | (20, 20) |
| (13, 10) | (20, 10) |

**Starting Buildings:** Market at (14, 11), Town hall at (17, 11), School at (14, 17), Clinic at (21, 17), Coal plant at (27, 9). Add houses along the streets, for example y = 14 and y = 16 for x = 8 to 26 (skipping x = 13 and 20). Untick **Lived In** for the few nearest the coal plant, so they start run-down.

## Controls

| Key | Action |
| --- | --- |
| 1 | Place building (Q / E switch building, R rotates) |
| 2 | Road: click start, click end |
| 3 | Power line: click start, click end |
| 4 / 5 | Homes zone / Industry zone: click two corners |
| 6 | Bulldoze: click two corners (buildings, power lines, zones) |
| Space | Pause |
| T | Speed 1× → 2× → 4× → 8× |
| Esc | Cancel |

## Hooking up the UI (UMG)

Everything the HUD needs is Blueprint-ready on the `WindwardSimulation` actor:

- **Events:** `On Hour Passed` and `On Month Passed` give the full `Windward Metrics` struct. `On Message` gives citizen lines and Field Notes (Speaker, Message). `On Game Ended` gives Won and Reason.
- **Goal bar:** `Get Metrics`, then `Get Goal Stars` for 0 to 3 stars per goal.
- **Hover card:** the controller's `Get Hovered Cell`, then `Get Building At`. The building struct has Happiness, `Happiness Factors` (the "why" list), Connected To Power and Dark. `Get Output Now KW` and `Get Carbon Payback Months` cover energy buildings.
- **Inspect actions:** `Repair Home`, `Insulate Home`, `Add Rooftop Solar`, `Set Coal Plant Open`.
- **Overlays:** `Get Pollution At`, `Get Noise At`, `Is Cell Powered`, `Get Zone At`.
- **Testing:** `Advance Hours` runs time forward instantly (24 hours = 1 month).

## What it does (in one breath)

Every in-game hour, sun and wind power go to the town first. Spare power charges batteries, batteries cover gaps, and coal fills whatever is left. If there's still not enough, buildings furthest from power go dark. Once a month the game:

- Works out pollution and noise rings, then each home's Happiness with a reason list.
- Works out jobs and money.
- Updates the market.
- Grows homes or industry in zones.
- Adds coal CO₂ to the carbon budget.
- Checks win and lose.

## Wind and smoke

Pollution drifts with the wind instead of spreading in a circle. It reaches twice as far downwind and half as far upwind, based on the previous month's average wind. A calm month gives a round, heavier cloud; a strong, steady month gives a long, thin plume.

- **Settings:** on the simulation actor under Windward → Tuning → Wind and Pollution. `PrevailingWindTowardDegrees` is the usual direction the wind blows toward, on the grid: 0 = +X, 90 = +Y, 180 = -X. The default of 180 blows the coal plant's smoke over the starting town. The other settings are the daily wobble, the downwind stretch, the upwind shrink and the calm boost.
- **For the UI:** `Wind Toward Degrees`, `Smoke Drift Degrees` and `Smoke Push` in Windward Metrics, and `Get Plume Shape` for the placement preview.
- **Debug view:** two arrows near the grid corner. White is today's wind; brown is where smoke drifts this month.
- **Wind dial (in game):** `AWindwardHUD` draws a dial in the top-right corner. The white arrow is today's wind, and the brown arrow is where smoke drifts this month (longer means stronger). The arrows follow the camera. It's the default HUD of `BuilderGameModeBase`.
- **Plume preview (in game):** brown squares show where smoke lands when you place a polluting building, or hover over one that already exists. Bigger squares mean more smoke. Settings are on the player controller under Windward → Plume Preview.

## Infinite maps

The simulation stores only cells that hold something, and never loops over the whole map, so its cost grows with the town, not the map size.

- **`bUnboundedWorld`** on the simulation removes the grid edges.
- **`bUseNoiseTerrain`** generates land, water and hills from Perlin noise (seeded by `RandomSeed`), worked out per cell on demand. `GuaranteedLandRadius` keeps the start flat.
- What's still needed for a truly endless map (chunked ground and building meshes, removing the controller's bounds clamps, saving) is listed in the handover doc.

## Console test commands

Open the console with the backtick (`) key in Play:

| Command | Does |
| --- | --- |
| `WindwardTestTown` | Builds a road with a power line, Homes and Industry zones beside it, and a wind turbine |
| `WindwardTerrainSample` | Prints a patch of noise-generated terrain to the log (`~` water, `^` hills, `.` land) |

Launch flag `-WindwardShot` saves one screenshot to `Saved/Screenshots/WindwardShot.png` after 12 seconds (for checking visuals without a person watching).

## Not done yet

- Real UI widgets: the on-screen debug text stands in for them.
- Real overlays and placement rings: debug lines stand in.
- Bulldozing roads: road meshes belong to the road tool, so roads are left alone.
- Day/night lighting, smog effects, lit windows.
- Saving.

## Open questions

- **Tile size:** the repo uses 200 units, the doc says 800 (8 m). All rules count in cells, so either works. Pick one before art starts.
- **Roads carrying power:** this is off by default (the doc says power lines are separate). `bRoadsCarryPower` on the simulation turns it on, as a Phase 1 shortcut.
