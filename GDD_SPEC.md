Uses old GDD IDs. Current status is in HANDOVER.md.

# GDD_SPEC: condensed Windward design rules
IDs match `HANDOVER.md`. Condensed from the GDD (Nov 30, 2026). Grep an ID or section; do not read it all.

## W World
- W1: 2:1 dimetric, orthographic (or very narrow FOV) on a spring arm; 90-degree snaps; zooms island/district/street; edge-pan, WASD, drag.
- W2: one tile grid owned by a C++ subsystem.
- W3-W5 order: island noise > resource maps > anchors > roads > districts > decay > fairness check.
- W4: wind highest on coasts, ridges, open sea. Solar highest on south slopes and flat open land.
- W5: harbour in most sheltered bay, centre beside it, one large plant on flat land near coast. Districts: Residential, Industrial, Harbour, Town Centre, Farmland (prototype needs 4).
- W6: Residential = 3 condition states x 2 roof styles. Legacy industry = working/failing/closed.
- W7: dilapidation 30-80%, some derelict lots, random line damage.
- W8: at least 3 tiles Good+ wind, 2 open plots Good+ solar, 1 legacy industry repurposable in first 5 min, Carbon Neutral reachable with T1-T3 (headless run). Else reroll.
- Start ranges: population 500-1,500; budget 8,000-15,000; 3-5 of 6 legacy types; clean share 0-10%; wind and solar potential each Low/Medium/High.

## S Simulation
- S1: 1 tick = 1 game hour. 1 day = 20 real seconds. 10 min = about 30 days.
- S3: season = 7 days. Summer strong sun, lighter wind. Winter weak sun, strong wind, more heating.
- S5: Calm Spell = low wind 1-2 days. Storm = damages overhead lines and exposed structures; turbines cut out at extreme speed.
- S7: low at night, morning peak, evening peak. kW values not specified.
- S9 per network, each hour:
  1. Sum wind + solar (weather, condition, wake)
  2. Subtract line losses (tier, distance)
  3. Serve demand: Critical > Homes > Industry > Other
  4. Surplus: charge storage > export (if interconnector) > curtail (tracked)
  5. Deficit: discharge storage > fossil backup > shed load, lowest priority first
- S10: wind = capacity x f(speed) x condition x (1 - wake). f = 0 below cut-in, rises steeply to rated, flat, 0 above cut-out.
  solar = capacity x tile irradiance x (1 - cloud) x daylight(h) x condition.
- S11: turbine within 3 tiles downwind of another = -10%.
- S13: shifts 10% of flexible demand to sunny or windy hours.

## G Generation
| ID | Size | Capacity | Cap. factor | Cost | Materials | Rule |
|---|---|---|---|---|---|---|
| G1 | roof | 5 kW | 15% | 300 | Glass 2, Copper 1 | roof repaired first |
| G2 | 1x1 | 10 kW | 25% | 500 | Steel 3, Copper 1 | salvaged steel ok |
| G3 | 3x3 | 250 kW | 17% | 3,000 | Glass 10, Steel 4, Copper 3 | |
| G4 | 1x1, noise 3 | 500 kW | 30% | 4,500 | Steel 12, Concrete 6, Copper 3 | |
| G5 | 5x5 | 2 MW | 22% | 15,000 | Glass 40, Steel 15, Copper 8 | trackers |
| G6 | 1x1, noise 4 | 3 MW | 35% | 18,000 | Steel 40, Concrete 25, Copper 8, Composite 6 | High wind class |
- Wind turbines need a minimum wind class for their tier.
- G7: coal 5 MW, ~1.0 t CO2/MWh, fuel 40/MWh. Diesel 1 MW, ~0.7 t, 90/MWh. Both fuel prices rise.
- G8 (T4): offshore 12 MW, 45%, 70,000. Agrivoltaics 1 MW, 18%, 9,000.

## B Storage
| ID | Size | Energy | Power | Efficiency | Cost | Rule |
|---|---|---|---|---|---|---|
| B1 | 1x1 | 100 kWh | 25 kW | 75% | 600 | degrades 1%/day |
| B2 | 2x2 | 2 MWh | 500 kW | 90% | 6,000 | lithium only in full game |
| B3 | 4x4 | 20 MWh | 5 MW | 90% | 30,000 | ideal on old coal site |
| B4 | hill or quarry | 80 MWh | 10 MW | 75% | 45,000 | needs height difference |
| B5 (T4) | 4x4 | 300 MWh | 3 MW | 35% | 60,000 | seasonal |

## N Transmission
| ID | Capacity | Loss per 10 tiles | Storm risk | Cost per tile | Rule |
|---|---|---|---|---|---|
| N1 | 0.5 MW | 10% | High | 20 | max 6 tiles from transformer |
| N2 | 5 MW | 5% | Medium | 60 | substation every 15 tiles |
| N3 | 30 MW | 2% | Medium | 150 | |
| N4 | as N3 | as N3 | none | 3x N3 | underground |
| N5 | - | - | - | 1,000 per district | enables S13 |
- N7 (tier 4): smart grid centre 20,000. HVDC 100 MW, 1%, Low, 80,000.

## E Economy
- E2 income: household and business taxes, energy bills, exports (Tier 3+), one grant per SDG target hit, salvage sales.
- E3 costs: construction (Credits + materials), maintenance per structure per day, rising fuel, carbon tax if enabled, imports.
- E5/E6/E7 cost and embodied CO2: salvage low / very low; import high / high; local medium / medium, falling as the grid gets cleaner.
- E9: IP from school, Energy Office, repurposed industry, milestones. Unlocks generation, storage and transmission tiers separately.
- E10: each threshold gives a reward, a Field Note and a citizen story.
- E12: carbon tax = fossil dearer, Trust -5 at first, industry costs up. Retraining = faster move to green jobs, ongoing cost.
- E13: feed-in tariff = citizens add rooftop solar, more spend per kWh. Community ownership = half noise penalty, +Trust, less wind profit. Building code = homes use 30% less energy, construction +15%.
- **Not specified (never invent silently; make it a Data Table value and flag it):** tax rates, energy price, maintenance, fuel price growth, IP income and unlock costs, grant sizes, import and salvage prices, embodied CO2 values, material costs of storage and lines, policy costs.

## R Town and repurposing
- All conversions: about 60% of new-build cost, fewer imports, large Trust boost, keeps some jobs.
- R1: operators retrain as grid/battery technicians. R2: makes local Glass/Silicon, factory jobs return. R3: ready-made reservoir.
- R4: diesel shed > museum or hydrogen backup (T4); cement works > low-carbon concrete; oil depot > EV/hydrogen depot; fishing harbour > offshore wind port.
- R7: Derelict > Repaired > Insulated (heating -30%) > Eco apartments.
- R8: school generates IP. R9: Energy Office unlocks tiers; Training Centre retrains workers.

## C Citizens
- C1 needs: Power, Warmth, Jobs, Housing, Air, Services.
- C3: coal plant = 80 jobs. Closing it without a plan drops Trust and causes emigration.
- C6 archetypes: plant technician, fisher, pensioner, student, shop owner, sceptic. Names are procedural, arcs fixed.

## M Metrics
- Index = average of its metrics, each normalised from start value (0) to target (100). Typical start SQ 10-20.
- M1: Clean Energy Share 100%; Reliability >= 99% of hours without shedding; bill/income <= 8%; Access 100%.
- M2: Industry Retrofit 100%; Green Jobs 40% of workforce; Innovation Level T3; Grid Efficiency >= 90% = 1 - (losses + curtailment)/generation.
- M3: Liveability >= 75; Air Quality >= 90; Housing Quality >= 80%; Public Trust >= 60.
- M4: net operational CO2 <= 0; embodied carbon paid back in session; carbon sinks grow; Climate Resilience >= 80%.
- M5: SQ = 0.30 Energy + 0.20 Industry + 0.25 City + 0.25 Climate. Weights tunable.
- M6: (operational - sinks - avoided by export) <= 0 for a full season. Win also needs Liveability >= 60 and Trust >= 50.
- M7: Bronze 40, Silver 60, Gold 80, Platinum 100. Soft fail: debt below -5,000, Reliability < 80%, Trust < 30. Hard fail (campaign only): 3 seasons of debt, or Trust 0.

## U UI
- U1-U4: top bar; left = build menu; right = collapsible SDG dashboard; bottom = time and forecast (icon per 3 h); bottom-left ticker; bottom-right Field Notes, non-blocking.
- U5: 1 wind (blue), 2 solar (yellow), 3 network (green/amber/red, animated flow), 4 emissions, 5 liveability, 6 noise and land use.
- U6: e.g. output "0.9 MWh/day". Invalid tile = red tint and one-line reason.
- SDG colours in UI only, never in the world.

## D Session flow
| Time | Beat | Target |
|---|---|---|
| 0:00 | Arrival: intro, camera sweep, open overlays | |
| 1:00 | First light: repair road, rooftop solar, small wind, LV lines | 3:00 clean share 10-20%, first storage affordable |
| 3:00 | Calm night: brownout, build battery | 5:00 first brownout solved |
| 5:00 | New jobs: repurpose cannery or coal plant, MV lines | 7:30 one conversion, SQ about 40 |
| 7:30 | Scale up: wind farm, solar farm, retire diesel, storm | |
| 9:30 | Debrief | 10:00 clean share 60-90%, SQ 55-75 |
- D1: one sentence on what happened, one on the concept. Dismissable.
- D2: grade per SDG, biggest win, biggest missed opportunity, one reflection question.

## Build order (GDD)
Grid and camera > generator (fixed seed) > network graph and dispatch, headless first > weather and seasons > T1-T3 structures from CSV > metrics, SQ, HUD > citizens > repurposing, materials, salvage > Field Notes, beats, debrief > art and audio.
