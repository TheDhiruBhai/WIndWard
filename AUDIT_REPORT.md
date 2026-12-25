# Audit report: Windward

Audited 2026-12-24 at commit f75b7e3, branch `feature/metrics-and-mechanics`. Source, Config, Tools and Scripts match that commit.
Static read only: nothing was built or run. Status per ID is in `HANDOVER.md`. Paths without a folder are in `Source/Builder/`.  
`cpp:` and `h:` alone mean `WindwardSimulation.cpp` and `.h`; `HUD.cpp` and `Controller.cpp` are `WindwardHUD.cpp` and `CityPlayerController.cpp`.

**Main finding:** the project works from another document, "Windward - Core Design" (WindwardSimulation.h:285): a 2025-2030, month-based budget game with four star goals. The GDD describes a 30-day, 10-minute energy transition. The hourly network simulation is a sound base, but goals, costs, pacing and win rule all differ. Decide which document leads before balancing.

## 1. Project map

- **Engine:** Unreal 5.8 (`Builder.uproject`). The setup guide says it was compiled on 5.8.4.
- **Module:** one runtime module, `Builder` (Core, CoreUObject, Engine, InputCore). No UMG or Slate dependency.
- **Plugins enabled:** ModelingToolsEditorMode, ModelContextProtocol, PythonScriptPlugin, EditorScriptingUtilities, AllToolsets, LandscapePatch. There is no `Plugins` folder.
- **Map:** `Content/Ma` is both editor start and game default. It uses World Partition external actors and a landscape.
- **Game mode:** `BP_CityGameMode`, a child of `ABuilderGameModeBase`.

| Class | Role | Connects to |
|---|---|---|
| ABuilderGameModeBase | Sets pawn, controller and HUD | All three below |
| ACityCameraPawn | Pan, zoom, orbit | None (finds the grid only for a console command) |
| ACityPlayerController | Input, tools, ghost preview, build menu | Finds grid and simulation, calls build functions |
| AGridManager | Cell size, bounds, occupancy, ground tiles | Used by simulation and controller |
| AWindwardSimulation | Time, weather, power, money, happiness, goals, visuals | Reads UWindwardBuildingData, broadcasts events |
| UWindwardBuildingData | One Data Asset per building type (14 assets) | Placed by the simulation |
| UWindwardCitizensComponent | Cosmetic walkers and cars | Component of the simulation |
| AWindwardHUD | Canvas-drawn UI | Listens to simulation events, calls its actions |

Flow: controller > simulation `PlaceBuilding` > network rebuild > `StepHour` > `StepMonth` > HUD events.

## 2. Wrong values

Building numbers come from `Tools/windward_setup.py`. The Data Assets were re-saved in f75b7e3, so confirm them in the editor.

| ID | Spec | Project | Path:line |
|---|---|---|---|
| S1 | 20 s per day (0.83 s/hour) | 120 s/hour (48 min per day) | WindwardSimulation.h:347 |
| S2 | 1x / 2x / 4x | 1x / 4x / 8x | CityPlayerController.cpp:712 |
| W2 | 64x64 grid | 48x32 | Tools/windward_setup.py:17 |
| W3-W5 | Population 500-1,500 | About 170 (42 lived-in homes x 4) | Tools/windward_setup.py:123 |
| E1 | 8,000-15,000 | 2,000 | WindwardSimulation.h:417 |
| G1 | Cost 300 | 50 | WindwardSimulation.h:448 |
| G1, G3 | Capacity factor 15%, 17% | 17.5% (0.35 for 12 h) | WindwardSimulation.h:369 |
| G2 | Cost 500, factor 25% | 80, about 38% | Tools/windward_setup.py:68 |
| G3 | Cost 3,000 | 600 | Tools/windward_setup.py:72 |
| G4 | Cost 4,500, 1x1, factor 30% | 900, 2x2, about 38% | Tools/windward_setup.py:70 |
| G7 | Coal fuel 40/MWh | 0.6/MWh | WindwardSimulation.h:426 |
| B2 | Cost 6,000, 2x2 | 700, 3x2 | Tools/windward_setup.py:74 |
| N1 | 20 per tile, 0.5 MW, 10% loss per 10 tiles | 2 per tile, no limit, no loss | WindwardSimulation.h:439 |
| E3 | Maintenance per day | Monthly, cost / 50 | WindwardSimulation.h:433 |
| M1 | Clean share target 100% | 70% | WindwardSimulation.h:490 |
| M3 | Liveability target 75 | Happiness target 60 | WindwardSimulation.h:496 |
| M6 | Neutral for one season, Liveability 60, Trust 50 | All four goals at 3 stars after 2030 | WindwardSimulation.cpp:1399 |
| M7 | Soft fail at -5,000, Reliability 80%, Trust 30 | Fail at 12 debt months or happiness under 20 | WindwardSimulation.cpp:1389 |

Already matching: G1-G4, B2 and coal capacities; 90% battery efficiency; coal 1.0 t/MWh; 80 coal jobs; insulation -30%.

Values the spec marks "Not specified" but the code sets: job tax 2 (h:420), fuel rise 10% a year (h:429), upkeep divisor 50 (h:433), milestone rewards (cpp:3300), embodied CO2 per building (setup script). They need team sign-off.

## 3. Bugs, stubs and dead code

**Bugs**
1. **Two simulation actors in `Ma`.** The original holds the starting town (`__ExternalActors__/Ma/2/2N/`). f75b7e3 added a second with no town (`Ma/E/NW/`). HUD.cpp:53 and Controller.cpp:56 use the first one found. If that is the empty one, the UI shows no population and nothing can be placed, because it has no roads. Both also write to the same grid, light and fog.
2. **Clock.** f75b7e3 changed 5 s per day to 120 s per hour. At 8x, 10 real minutes cover 40 game hours. Income is monthly (cpp:849), so none arrives. A community wind turbine takes 40 game hours to build (cpp:371), which is 80 minutes at 1x.
3. **F9 reset zeroes the carbon budget** (cpp:2968). It is only calculated in `BeginPlay` (cpp:166), so Goal 13 then shows 3 stars for free.
4. **F9 leaves stale state:** random seed, today's wind, smoke direction, last month's clean share and CO2 rate. The end banner also stays, because HUD.cpp:94 is never cleared.
5. **Shared random stream.** Weather and zone growth both call `NextRandom` (cpp:672, 1285), so player choices change later weather for the same seed.
6. **An isolated consumer counts as a town blackout.** Any network with demand and no source sets the blackout flag (cpp:781-795) and costs Goal 7 its third star.
7. **An empty battery counts as a power source** (cpp:1624), so its network shows as "powered" while it is dark.
8. **`ue.bat` points to UE_5.5**; the project needs 5.8.
9. **Debug drawing in the play view.** `bDrawDebugLayers` is on by default (h:640), and the selection outline uses `DrawDebugBox` (Controller.cpp:308). Neither appears in a Shipping build.

**Risks**
- f75b7e3 also switched the default graphics API from DX12 to Vulkan (`Config/DefaultEngine.ini`). Confirm it was intended.
- Demand is tiny: about 120 kW in the starting town against a 5 MW coal plant. One 500 kW turbine covers it on a medium-wind day, so storage matters only on calm days.
- Energy buildings provide no jobs, so closing coal removes 80 with no green replacement.

**Stubs**
- School, clinic and town hall only use power; their descriptions call them scenery.
- Noise terrain and unbounded world exist but are off (h:309, h:313).
- F10 "clean energy" places free buildings with no embodied CO2 or upkeep, and closes coal before they finish building.

**Dead or fallback code**
- `PlaceBuildingAtCell` (Controller.cpp:587) runs only when no simulation or building is selected.
- `ShowDebugText` (cpp:2457) is switched off by the HUD (HUD.cpp:64).
- `bShowDebugWindArrows` and `bShowPollutionDots` are off and replaced by the HUD.
- `Docs/Windward-Simulation-Setup.md` is out of date: it says there are no overlays, no road bulldozing, no day/night and 1/2/4/8x speeds.

No TODO or FIXME comments were found in `Source`.

## 4. Check in the editor

| Asset | Look for |
|---|---|
| `Ma` (Outliner) | Two `WindwardSimulation` actors. Keep the one with Starting Roads and Starting Buildings filled |
| `BP_GridManager` | Grid Size X/Y. The placed actor overrides only Tile Size, so these defaults decide whether the town fits. Expect 48 x 32 |
| `DA_*` (14 assets) | Cost, output, battery and noise values against section 2; Mesh slots filled or placeholder |
| `BP_CityPlayerController` | Build Menu has 5 entries |
| `BP_CityGameMode`, `BP_CityCameraPawn`, `BP_CityPlayerController`, `BP_GridManager` | Event Graphs. Names suggest only the default empty events, so no row was marked `?` |
| `MI_PP_CelShading` (post process volume) | Overlay colours and SDG colours are still readable |
| `Substation`, `Port_harbour`, `Fishing_Boat` meshes | Not named in any C++ file; check whether they are placed as scenery |

Only the small external actor files in `Ma` (under 15 KB) were searched. Larger ones were not opened.

## 5. What blocks the 10-minute prototype

In dependency order:
1. **Which design leads,** GDD or Core Design. Costs, goals and pacing depend on it.
2. **One simulation actor** in `Ma` (bug 1).
3. **Clock and money pacing:** 20 s per day, 2x speed, daily income and upkeep (S1, S2, E2, E3).
4. **Demand and weather:** peaks, hourly wind and cloud (S7, S4). Without them there is no "Calm Night". Demand kW is a team decision.
5. **Grid rules:** losses, line capacity, priority shedding (S9, N1, N6). Without them the grid lesson is missing.
6. **Content:** T3 generation, B1 and B3 storage, N2 and N3 lines, materials (G5, G6, E4-E6, E11).
7. **Score:** SDG indexes, SQ, carbon-neutral check (M1-M6).
8. **Conversions and events:** coal plant, cannery, Calm Spell, Storm (R1, R2, S5).
9. **Session flow:** Field Notes, beats, debrief (D1-D3).
10. **Procedural island and town** (W3, W5). Both are Must have, but the fixed town can stand in while items 2-9 are built.

## 6. Tests and history

**Tests:** no automated tests. `Scripts/test_unreal.py` only confirms that headless Python runs. Manual aids are the console commands `WindwardTestTown`, `WindwardSkip` and `WindwardTerrainSample`, and the `-WindwardShot` launch flag.

**Last 10 commits** (14 in total):

| Commit | Date | Message |
|---|---|---|
| f75b7e3 | 2026-12-17 | CelShading |
| 8692063 | 2026-12-14 | Track Unreal binaries with Git LFS |
| 3074d5a | 2026-12-14 | Add citizens, construction, linked metrics and milestones |
| 7fbfd77 | 2026-12-14 | Add inspect panel, info views and UN goals panel |
| a6c1cdf | 2026-12-14 | Add coal-linked smoke, wind-driven turbines and placement feedback |
| b48be75 | 2026-12-14 | Add low-poly placeholder models and a camera framing command |
| 2856b17 | 2026-12-14 | Add road-driven grid, game HUD and flat placeholder colours |
| 8b545c6 | 2026-12-12 | Keep WindwardSimulation always loaded; include UI in -WindwardShot |
| 0a2dbf1 | 2026-12-12 | Add wind dial, plume preview and sparse (infinite-ready) grid |
| cd50988 | 2026-12-12 | Add wind-blown pollution |
