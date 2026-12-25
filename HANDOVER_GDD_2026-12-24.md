# HANDOVER: Windward (Unreal, isometric island energy city builder)

**Goal:** a 10-minute prototype. The player takes a fossil-powered town to mostly clean power and can explain why storage and the grid matter.
**Rules and numbers:** `GDD_SPEC.md`. Grep the ID or section you need; do not read the PDF.
**Last updated:** 2026-12-24 (audit) | **Last audited commit:** f75b7e32ca3a6d88d5dd9b265333c755fc355319

## How to update this file
After every feature added, changed or removed:
1. Change that row's `St` and `Evidence / gap` (file or asset path, plus what is missing).
2. Add one line at the top of the Change log.
3. Update "Last updated" and "Next up".

Edit only the rows that changed. Never mark `x` without evidence. A new feature that is not in the GDD goes under "Not in GDD".

- **St:** `x` done and matches the spec, `~` partial or wrong values, `-` missing, `?` not checked, or needs a check in the Unreal Editor
- **Pri** (from the GDD scope table): `M` must have, `S` should have, `L` later/full game, `.` described in the GDD but absent from its scope table

## Next up
1. Remove the empty second `WindwardSimulation` actor from `Ma`, then check the town loads (see Known bugs).
2. S1/S2: set the clock to 20 s per day and add 2x speed (now 120 s per game hour).
3. S7, S4, S9, N1: demand peaks, hourly wind and cloud, line losses, priority shedding. Demand kW needs a team decision.
4. E1, E4-E6, E11, then G5, G6, B1, B3, N2, N3: budget, materials, CSV stats, missing tiers.
5. M1-M5, then R1, R2, S5, D1-D3: SQ score, conversions, storm, beats and debrief.

## Features

### World
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| W1 | . | ~ | Isometric camera: 4 rotations, 3 zooms, pan, double-click focus | CityCameraPawn.cpp:167 free orbit, perspective; no snaps, preset zooms, edge-pan, focus |
| W2 | . | ~ | Tile grid (64x64) and structure placement | Tools/windward_setup.py:17 grid 48x32 not 64x64; actor, not subsystem |
| W3 | M | ~ | Seeded procedural island: coast, hills, flat land, harbour bay | WindwardSimulation.cpp:1568 seeded noise land/water/hill, off by default; no coast, bay |
| W4 | . | - | Per-tile wind and solar resource maps | No per-tile wind or solar; output is global WindwardSimulation.cpp:1652 |
| W5 | M | - | Town generator: harbour, centre, plant, roads, 4 district types | No generator; one fixed hand-placed town Tools/windward_setup.py:123 |
| W6 | . | ~ | Modular building kit with condition states | WindwardPlaceholderArt.cpp placeholder models; WindwardSimulation.cpp:1981 run-down/closed grey only |
| W7 | . | ~ | Decay pass: condition values, derelict lots, damaged lines | Tools/windward_setup.py:131 fixed run-down homes; no condition values, line damage |
| W8 | . | - | Fairness check with reroll and headless validation | No trace: fairness, reroll, validate |
| W9 | S | - | 2 road styles (grid / organic) | Only straight grid roads CityPlayerController.cpp:823 |
| W10 | . | - | Save / load | No trace: SaveGame, serialize |
| W11 | L | - | Multiple island sizes, campaign of islands | Single map Content/Ma.umap; no trace of campaign |

### Simulation
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| S1 | . | ~ | Fixed-step hourly tick, independent of frame rate, repeatable per seed | WindwardSimulation.h:347 fixed hourly step; 120 s/hour, spec 0.83 s |
| S2 | . | ~ | Pause and 1x / 2x / 4x speed | CityPlayerController.cpp:712 pause works; speeds 1/4/8x, 2x missing |
| S3 | . | - | 7-day seasons that change sun, wind and heating demand | No trace: season, summer, winter, heating |
| S4 | M | ~ | Hourly wind and cloud from seed, season and smooth noise | WindwardSimulation.cpp:672 seeded daily 3-level wind; no cloud, season, hourly noise |
| S5 | M | ~ | Calm Spell event and Storm event | WindwardSimulation.cpp:673 random calm days only; no events, no storm |
| S6 | S | - | 24-hour forecast | No trace: forecast |
| S7 | . | - | Daily demand curve with morning and evening peaks | Demand is constant all day WindwardSimulation.cpp:1631 |
| S8 | . | x | Grid network graph; separate networks; unconnected = no use | WindwardSimulation.cpp:979 flood-fill networks; isolated sources supply nothing |
| S9 | M | ~ | Hourly dispatch: losses, priorities, surplus order, deficit order | WindwardSimulation.cpp:732 no losses or priorities; sheds furthest first, no export |
| S10 | . | ~ | Wind power curve and solar output formulas | WindwardSimulation.cpp:1652 daily wind factor, flat daylight solar; no curves, cloud, irradiance |
| S11 | S | - | Wake effect | No trace: wake |
| S12 | . | x | Turbine noise radius lowers happiness | WindwardSimulation.cpp:1109 noise ring lowers happiness at :1172; radius 3 |
| S13 | S | - | Demand response (needs N5) | No trace: demand response, smart meter |
| S14 | . | ~ | Headless sim mode for tests and batch balancing | WindwardSimulation.cpp:289 AdvanceHours only; no batch runner or tests |
| S15 | L | - | Full event deck (Cloudy Week, Heatwave), sea-level rise | No trace: event deck, heatwave, sea level |

### Generation
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| G1 | M | ~ | T1 rooftop solar | WindwardSimulation.h:448 5 kW ok; cost 50 not 300; no materials |
| G2 | M | ~ | T1 small wind turbine | Tools/windward_setup.py:68 10 kW ok; cost 80 not 500; no materials |
| G3 | M | ~ | T2 community solar array | Tools/windward_setup.py:72 250 kW, 3x3 ok; cost 600 not 3,000 |
| G4 | M | ~ | T2 community wind turbine | Tools/windward_setup.py:70 500 kW ok; cost 900 not 4,500; 2x2 not 1x1 |
| G5 | M | - | T3 solar farm with trackers | No trace: solar farm, tracker, 2 MW |
| G6 | M | - | T3 onshore wind farm turbine | No trace: onshore, 3 MW, wind class |
| G7 | . | ~ | Legacy coal plant and diesel shed: fuel cost, CO2, rising price | Tools/windward_setup.py:65 coal output, CO2 ok; fuel 0.6 not 40; no diesel |
| G8 | L | - | T4 offshore floating wind, agrivoltaics | No trace: offshore, agrivoltaics |

### Storage
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| B1 | M | - | T1 lead-acid bank, degrades 1% per day | No trace: lead-acid, degradation |
| B2 | M | ~ | T2 community lithium-ion battery | Tools/windward_setup.py:74 2 MWh/500 kW/90% ok; cost 700 not 6,000; 3x2 |
| B3 | M | - | T3 grid-scale battery park | No trace: 20 MWh, battery park |
| B4 | S | - | T3 pumped hydro | No trace: pumped, hydro, reservoir |
| B5 | L | - | T4 green hydrogen | No trace: hydrogen |

### Transmission
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| N1 | M | ~ | T1 repaired low-voltage poles | WindwardSimulation.cpp:513 one line type; cost 2 not 20; no capacity/loss/range |
| N2 | M | - | T2 medium-voltage lines and substation | Mesh Content/Model/StaticMesh/Substation exists; no code uses it |
| N3 | M | - | T3 high-voltage lines and transformer station | No trace: high voltage, transformer |
| N4 | S | - | T3 underground option | No trace: underground |
| N5 | S | - | T3 smart meters | No trace: smart meter |
| N6 | . | - | Line capacity, congestion and storm damage | No trace: line capacity, congestion, storm damage |
| N7 | L | - | T4 smart grid centre, HVDC interconnector, export markets | No trace: smart grid, HVDC, interconnector |

### Economy, materials and research
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| E1 | . | ~ | Credits: starting budget, balance, debt | WindwardSimulation.h:417 start 2,000 not 8,000-15,000; debt months counted |
| E2 | . | ~ | Income: taxes, energy bills, milestone grants, salvage sales | WindwardSimulation.cpp:865 job tax, industry, market; no bills, grants, salvage |
| E3 | . | ~ | Costs: construction, daily maintenance, fuel, material imports | WindwardSimulation.cpp:866 fuel plus monthly upkeep, not daily; no material imports |
| E4 | M | - | 4 materials: Steel, Concrete, Copper, Glass/Silicon | No trace: steel, copper, glass, silicon stock |
| E5 | M | - | Salvage: demolish or strip buildings for materials | Demolish refunds 50% coins only WindwardSimulation.cpp:432; no materials |
| E6 | M | - | Import materials by ship | No trace: material import, ship |
| E7 | S | - | Local production from repurposed industry | No trace: local production |
| E8 | . | ~ | Embodied CO2 per material source | WindwardSimulation.cpp:380 embodied CO2 per building, not per material source |
| E9 | . | - | Innovation Points; tiers unlock separately per category | No trace: innovation, research, tier, unlock |
| E10 | . | ~ | Milestones: 3 thresholds per metric with rewards | WindwardSimulation.cpp:3300 10 linear coin milestones, not 3 per metric |
| E11 | . | ~ | Structure stats, costs and materials in Data Tables (CSV) | WindwardBuildingData.h:43 Data Assets, not CSV; no material fields |
| E12 | S | - | Policies: carbon tax, retraining scheme | No trace: policy, carbon tax, retraining scheme |
| E13 | L | - | Policies: feed-in tariff, community ownership, building code | No trace: tariff, community ownership, building code |
| E14 | L | - | Full material list, blade recycling | No trace: material list, blade recycling |

### Town and repurposing
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| R1 | M | - | Repurpose coal plant into grid hub and battery park | Coal plant only closes/reopens WindwardSimulation.cpp:638; no conversion |
| R2 | M | - | Repurpose cannery into solar panel factory | No trace: cannery, panel factory |
| R3 | S | - | Repurpose quarry into pumped hydro reservoir | No trace: quarry |
| R4 | L | - | Remaining legacy conversions | No trace: legacy conversions |
| R5 | . | ~ | Build actions: place, repair, upgrade, demolish | WindwardSimulation.cpp:355 place/demolish; :597 repairs homes only; :611 insulate; no tiers |
| R6 | . | ~ | Roads: track, paved, cycle lane; needed to build | WindwardSimulation.cpp:469 one road type; needed to build at :340 |
| R7 | . | ~ | Housing upgrade path | WindwardSimulation.cpp:597 repair, insulate -30% ok; no eco apartments |
| R8 | . | ~ | Civic: school, clinic, market, community centre | Tools/windward_setup.py:56 market works; school, clinic inert; no community centre |
| R9 | . | - | Energy Office and Training Centre | No trace: Energy Office, Training Centre |
| R10 | . | - | Transport: bus stop, e-bus depot, EV hub | No trace: bus, e-bus, EV; cars are cosmetic |
| R11 | . | - | Nature restoration (carbon sinks), coastal defence, port upgrades | No trace: sinks, coastal defence; parks only clean smoke |

### Citizens
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| C1 | M | ~ | Household satisfaction from 6 needs | WindwardSimulation.cpp:1167 per-home happiness; no Warmth, Housing or Services needs |
| C2 | . | ~ | Satisfaction drives Public Trust, migration and tax | WindwardSimulation.cpp:908 migration follows happiness; no Public Trust; tax follows jobs |
| C3 | . | ~ | Jobs: losses, retraining, green jobs | WindwardSimulation.cpp:1191 80 coal jobs lost on closure; no retraining, green jobs |
| C4 | M | ~ | 3 named citizens with story arcs | WindwardSimulation.cpp:402 one-off role lines; no names or story arcs |
| C5 | S | ~ | News ticker (The Island Courier) | WindwardHUD.cpp:97 toast messages only; no Island Courier ticker |
| C6 | L | ~ | All 6 archetypes, voice lines | WindwardSimulation.cpp:402 all 6 roles speak one line; no arcs, voice |

### Metrics and win/fail
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| M1 | M | ~ | SDG 7 Energy index (4 metrics) | WindwardSimulation.cpp:1314 clean share, blackout months; no bills, access, index |
| M2 | M | ~ | SDG 9 Industry index (4 metrics) | WindwardSimulation.cpp:1204 jobs % only; no retrofit, green jobs, efficiency |
| M3 | M | ~ | SDG 11 City index (4 metrics) | WindwardSimulation.cpp:1199 happiness only, target 60; no separate four metrics |
| M4 | M | ~ | SDG 13 Climate index (4 metrics) | WindwardSimulation.cpp:1375 carbon budget only; no sinks, payback total, resilience |
| M5 | M | - | SQ headline score with weights | No trace: SQ, headline score, weights |
| M6 | . | ~ | Carbon Neutral check over a full season; win state | WindwardSimulation.cpp:1399 win = 12 stars after 2030; no carbon-neutral check |
| M7 | . | ~ | Medals, soft-fail warnings, hard fail | WindwardSimulation.cpp:1389 fail: 12 debt months or happiness <20; no medals, warnings |
| M8 | S | - | Metric history and sparklines | No trace: history, sparkline |

### UI
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| U1 | M | ~ | Top bar: Credits, Population, Power balance, CO2/day, SQ | WindwardHUD.cpp:314 money, people, power, CO2/year; no CO2/day, SQ |
| U2 | . | ~ | Build menu by category, tier tabs, locked tiers with cost | WindwardHUD.cpp:486 flat 5-item palette; no categories, tiers, locks |
| U3 | . | ~ | SDG dashboard: 4 dials with drill-down | WindwardHUD.cpp:927 4 goal cards with stars; no dials or drill-down |
| U4 | . | ~ | Bottom bar: time controls, day/season, forecast strip | WindwardHUD.cpp:464 pause/speed; date in top bar; no season, forecast |
| U5 | . | ~ | 6 overlays on hotkeys 1-6 | CityPlayerController.cpp:869 4 overlays cycled by O; keys 1-6 are tools |
| U6 | . | ~ | Ghost preview: output, cost, materials, noise, wake; invalid reason | CityPlayerController.cpp:351 tint, cost, reason; no output, materials, noise, wake |
| U7 | . | ~ | Accessibility: colour-blind-safe overlays, scalable text, TTS hook | WindwardHUD.h:39 UI scale property only; no colour-blind mode, TTS |

### Education and session flow
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| D1 | M | ~ | About 10 Field Notes, 40 words max, triggered by first events | WindwardSimulation.cpp:824 2 of ~10 notes (also :963); toasts, not dismissable cards |
| D2 | M | - | Debrief report card per SDG | One-line end banner only WindwardHUD.cpp:301; no report card |
| D3 | . | - | Scripted 10-minute beats: Arrival, Calm Night, Storm, Debrief | No trace: beats, arrival, calm night, storm, debrief |
| D4 | S | - | Materials Cards | No trace: Materials Cards |
| D5 | S | - | Pre/post quiz | No trace: quiz |
| D6 | . | - | "In the real world" cards, milestone postcards | No trace: real-world cards, postcards |
| D7 | . | - | Text in String Tables; telemetry | Text hard-coded in C++; no String Tables or telemetry |
| D8 | L | - | Energy Almanac | No trace: almanac |

### Art and audio
| ID | Pri | St | Feature | Evidence / gap |
|---|---|---|---|---|
| A1 | . | ~ | Low-poly kit drawn with instanced meshes (HISM) | WindwardSimulation.cpp:1844 one actor per building; ISM for ground, smoke, citizens only |
| A2 | . | ~ | Colour grade and smog follow Air Quality | WindwardSimulation.cpp:2919 fog switches on coal open/closed, not Air Quality |
| A3 | . | ~ | Streetlights and dark districts follow power; blades follow wind | WindwardSimulation.cpp:3000 blades follow wind; no streetlights; dark homes only in overlay |
| A4 | . | - | Ambience, adaptive music stems, feedback sounds | No audio code; no project sound assets |

## Not in GDD
| Feature | Evidence | Keep? |
|---|---|---|
| 2025-2030 campaign in months, with yearly fuel price rise | WindwardSimulation.h:353 | Team to decide |
| Homes/Industry zoning with automatic growth | WindwardSimulation.cpp:1208 | Team to decide |
| Town carbon budget and 0-3 stars per goal | WindwardSimulation.cpp:1364 | Team to decide |
| Smoke plume that drifts with the wind, with preview | WindwardSimulation.cpp:76 | Team to decide |
| Construction time for new buildings | WindwardSimulation.cpp:3237 | Team to decide |
| Buildings snap to roads and face them | WindwardSimulation.cpp:2259 | Team to decide |
| Market state: Empty / Partly open / Busy | WindwardSimulation.cpp:891 | Team to decide |
| Parks that raise happiness and clean smoke | WindwardSimulation.cpp:1111 | Team to decide |
| Ambient walkers and cars | WindwardCitizens.cpp:257 | Team to decide |
| Day/night lighting | WindwardSimulation.cpp:2841 | Team to decide |
| Demo hotkeys: F9 reset, F10 clean energy | CityPlayerController.cpp:93 | Team to decide |
| Cel-shading post process | Content/Material/MI_PP_CelShading | Team to decide |

## Known bugs and risks
Paths without a folder are in `Source/Builder/`. Details: `AUDIT_REPORT.md`.
- **Two simulations in `Ma`:** f75b7e3 added a second `WindwardSimulation` with no town (`Content/__ExternalActors__/Ma/E/NW/`). HUD, controller and grid code take whichever is found first.
- **Clock 144x too slow:** WindwardSimulation.h:347 is 120 s per game hour. Money arrives monthly, so a 10-minute session earns none.
- **F9 reset breaks Goal 13:** WindwardSimulation.cpp:2968 zeroes the carbon budget and never recalculates it, so Goal 13 shows 3 stars.
- **F9 leaves old state:** random seed, wind, last month's figures and the end banner are not reset.
- **Different design source:** WindwardSimulation.h:285 follows "Windward - Core Design", not this GDD. Costs, goals and win rule differ throughout.
- **Weather is not repeatable per seed alone:** wind and zone growth share one random stream (WindwardSimulation.cpp:1285).
- **Starting town is about 170 people** by the setup script; the spec says 500-1,500.
- **Asset values unverified:** building numbers above come from `Tools/windward_setup.py`; the Data Assets were re-saved later.

## Team decisions needed
- [ ] T3 wind turbine needs Composite, but Composite is a full-game material
- [ ] Exports: "Tier 3+" income, but the interconnector is T4 and export markets are "Later"
- [ ] Economy values the GDD never sets (list: `GDD_SPEC.md` section E, "Not specified")
- [ ] Household and industry demand in kW is never set
- [ ] Prototype win condition: fixed clean-energy target, or free SQ score?
- [ ] Does the prototype have fail states?
- [ ] PC only, or tablets too?

## Change log
| Date | ID | Change | Files |
|---|---|---|---|
