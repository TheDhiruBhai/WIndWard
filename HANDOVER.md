# HANDOVER: Windward

Source of truth for feature status. Feature IDs follow the team feature list of 2026-12-24.
The older GDD tracking table (different IDs, same letters) is in `HANDOVER_GDD_2026-12-24.md`; `GDD_SPEC.md` uses those older IDs.

**Status:** Done = coded, connected and tested. Untested = coded, no proof it was tested. Partial = something is missing. Missing = no code found.
**Paths:** files are in `Source/Builder/`. `Sim` = WindwardSimulation.cpp, `Sim.h` = WindwardSimulation.h, `HUD` = WindwardHUD.cpp, `PC` = CityPlayerController.cpp.
Line numbers in section 2 are from the 2026-12-24 audit, except rows T1-T4, N1, E1, E2, E3, E4, E5, E6, E7, E8, E10, W2, U1, U2, U7, X6, V2, X8, X10 and X13; if one is off, search by function name.

## 1. Snapshot

| Item | Value |
|---|---|
| Date | 2026-12-28 (features audited 2026-12-24) |
| Branch | `feature/metrics-and-mechanics` |
| Commit and uncommitted files | See `git log` and `git status` |
| Compiles | Yes. Editor build command run 2026-12-28 after the community shares and developers change (E7, E8), in a separate git worktree because the editor was open: succeeded, no compile errors |
| Headless run | Passed 2026-12-25 on UE 5.8. `.\ue.bat Scripts\test_unreal.py`: exit code 0, 583 assets under /Game (does not test game rules). `Ma` started with `-game -nullrhi`: "Windward started, grid 48x32, 55 buildings, demand 122 kW, carbon budget 4809 t (3206 t since the 48-month term, 2026-12-27), happiness 53, people 168", no "does not fit" warnings |
| Tested | 2026-12-27: the user's 9-step play test all passed, and headless runs in `Ma` covered X2, X5, X10 and E1 (see the rows). F9 reset, carbon budget, power, blackout and upkeep tested headless 2026-12-25. No automated tests |
| No actions | Headless 2026-12-28, seeds 1 and 424242, Fair price: 1 month = 2036 coins, 88 t CO2; 12 months = 2432 coins; 36 months = 2156 coins. Net per month: 36 in year 1, 5 in year 2, -28 in year 3. Climate emergency halfway through month 37 at 3206 t, so CO2 stops there. After it the town has no power, no jobs and no income: 2049 coins to the end of month 48 |

Older test evidence: commit 0a2dbf1 (2026-12-12) records a headless run with matching monthly numbers. WindwardSimulation.cpp has changed in 7 commits since, so it does not prove the current build and does not count as a test for Done.

## 2. Features

### Time and rules
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| T1 | One day = one month, with fuel, sales and CO2 x30 | Done | Sim:768 `StepHour`, Sim:1795 `MonthScale`, Sim:1788 `HoursSimulatedInMonthOf`; Sim.h:383 `DaysPerMonth` = 1, Sim.h:387 `HoursPerCalendarMonth` = 720 | Nothing found missing | Headless in `Ma`, 2026-12-27: month 1 (16 hours, x45) and later months (24 hours, x30) each give 88 t and +157 coins. 6 months, reset, 1 month = the same month line and the same 55 buildings (all fields) as a fresh start. Turbine CO2 saved 133.44 t = 128 kW x 16 h x 30 + 300 kW x 8 h x 30, as by hand. Town dark for all of month 1 = 100% of income lost, not 16/24 |
| T2 | 15-second day | Done | Sim:333 `Tick`; Sim.h:380 `SecondsPerGameHour` = 0.625 | Nothing found missing | Headless in `Ma` in real time at 1x, 2026-12-27: months ended 15.0 s apart; the first took 10 s because it starts at 08:00 |
| T3 | 48-month term | Done | Sim:1512 `CheckGameEnd`; Sim.h:393 `EndYear` = 2028 | Nothing found missing. Win/lose rules are still the old ones (T4) | Headless in `Ma`, 2026-12-27: 48 month lines, the last after December 2028; skipping 3 more months did nothing |
| T4 | New win/lose rules | Partial | Sim:1586 `CheckGameEnd`, Sim:1575 `UpdateBankruptcy`, Sim:1536 `CheckCarbonBudget`, Sim:746 `SetCoalPlantOpen`, HUD:822 (Reopen button); tuning in Sim.h: `DebtLimit` 1000, `BankruptAfterMonths` 6, `BankruptcyWarningMonths` 1, 3, 5, `CarbonWarningAtBudgetShare` 0.8 | Election. Until then low happiness cannot lose the game, and the end of month 48 still checks the four goals | Headless in `Ma`, 2026-12-27. `StartingMoney` -2000: warnings in months 1, 3 and 5, game over at the end of month 6 (-1058 coins). -1900: month 6 ends at -958, no game over, 48 months played. Emergency: one warning in month 30 (80%), coal closed once in month 37, 48 rows; reopening through `SetCoalPlantOpen` refused, no coins taken. Reset after the emergency, then 1 month = same month line and same 55 buildings as a fresh start, coal open. Hidden button and messages not checked on screen |

### Energy
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| N1 | Hourly power, batteries, blackouts | Done | Sim:733 `StepHour`, Sim:1056 `RebuildNetworks`, Sim:1691 `IsSource`; `bEverPowered` in Sim.h | Nothing found missing | Headless in `Ma`, 2026-12-25: one unconnected market for 200 h and to month end = 0 blackout months; four new flat blocks that never had power, on a network with one small turbine = blackout in their first hour; coal closed in the first hour with no other source = blackout; battery with no generator = not connected; with solar it charged by day and gave 20 kW at night. Play test by the user, 2026-12-27: step 9 passed |
| N2 | Night lighting demand | Missing | Sim:1631 `PowerUse` is the same every hour | All of it | - |
| N3 | LED streetlights and smart meters | Missing | None | All of it | - |
| N4 | Household solar programmes | Partial | Sim:624 `AddRooftopSolar`, HUD:719 `DrawInspectPanel` | Only one home at a time, paid by the town; no programme | Not tested |
| N5 | Solar on public roofs | Missing | `AddRooftopSolar` accepts homes only (Sim:627) | All of it | - |

### Economy
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| E1 | Tax, industry income, coal fuel, upkeep | Done | Sim:1089 `StepMonth` | Nothing found missing. Values since 2026-12-28: coal fuel 3.5 a MWh, upkeep = cost / 200, market income 0. Upkeep only for Town and Community buildings (E4) | Headless in `Ma`, 2026-12-28: Nothing month 1 = tax 168, sales 176, coal fuel -308, total 36; upkeep of a 4000-coin turbine = 20 a month. With the older values: Headless in `Ma`, 2026-12-27: 14 months with `WindwardTestTown` worked out by hand from the hourly coal figures; all 14 match the log. Example, month 6: tax 200 + industry 110 + market 50 - coal 105.6 MWh x 0.6 (63.36) - turbine upkeep 18 = 278.64, log +279. In months 4 and 7 families moved after the money was counted, so those use the people count from before the move. Yearly fuel rise fixed 2026-12-27: December pays the old price (month 12 +157, month 13 +152). 2026-12-25: no upkeep while a turbine is 30% built. Income lost to blackouts: a fully dark month 1 loses all of it (headless 2026-12-27) |
| E2 | Milestone cash removed | Done | Sim:3801 `CheckMilestones`, HUD:1243 `DrawMilestonePanel` | Nothing found missing | Headless in `Ma`, 2026-12-27: WindTest seed 1, turbine milestone reached in month 5 with no coins; money = start - turbine + monthly nets in all 48 months. Nine milestones reached in a scripted town, none paid. Panel without the coins text not checked on screen |
| E3 | Electricity sales and 3 tariffs | Done | Sim:869 `StepHour` (adds each hour at the current price, without developers' power, E4), Sim:2156 `SetTariff`, `GetTariffPrice`, `EWindwardTariff`, `CheapPricePerMWh` 1, `FairPricePerMWh` 2 and `FullCostPricePerMWh` 3.5 in Sim.h, HUD:1026 `DrawTownHallPanel` (Power price section) | Nothing found missing in what was asked. The price has no effect on people yet (E11), so Full cost is always the best choice | Headless in `Ma`, 2026-12-28: month 1 = +36 on Fair, -52 on Cheap, +168 on Full cost. 8 hours on Cheap then 8 on Full cost = +58, as by hand; after a reset it is Fair again (+36). 8 homes with rooftop solar: their own use is not sold. Coal plant closed: power not delivered is not sold. Price section and highlight seen in a rendered screenshot, set by console command; clicking the buttons and the new Money hover text not tried |
| E4 | Generator owner: town, community, developer | Done | `EWindwardOwner`, `Owner`, `DeveloperChargeKWh` and `GetPowerOwner` in Sim.h (rooftop solar = Household, the home itself stays Town), Sim:524 `PlaceBuilding` (takes an owner), Sim:418 `GetBuildCost`, Sim:869 `StepHour` (developers' part of sales and of battery charge), Sim:1089 `StepMonth` (upkeep), Sim:605 `CanRemoveBuilding` (gives the reason), HUD:803 `DrawInspectPanel` | Nothing found missing. Power is mixed on a network: a developer's share of the power used, stored and wasted is its share of the clean output that hour. Rooftops are in that mix too, so with a developer and rooftops together the town's sales are slightly low in hours with spare power | Headless in `Ma`, 2026-12-28: all seven older plans, seeds 1-5, give the same files as before. DevTurbine: see X13. With a temporary test command, 24 months each: developer wind + battery = the town sells only the coal power; town + developer wind + battery = coal + exactly half of the clean power, and half of the battery charge is the developer's; town wind + battery = everything. Developer turbine: 0 coins, 120 t build CO2, CO2 saved counted, first milestone reached, no upkeep, can't be demolished; town turbine still gives 2000 back. After a reset every building is owned by Town. Inspect panel and the bulldoze message seen in rendered screenshots |
| E5 | Loan and repayments | Done | Sim:2078 `TakeLoan`, Sim:2123 `RepayLoan`, Sim:2145 `StepLoan` (monthly interest and payment, called by `StepMonth`), `CanTakeLoan` and `CanRepayLoan` (give the reason), `LoanMaxOwed` 4000, `LoanInterestPerYear` 0.05, `LoanPayments` 48 and `LoanButtonAmount` 1000 in Sim.h, HUD:1026 `DrawTownHallPanel` (Green loan section) | Nothing found missing. The ledger uses whole coins, so a 92.12 payment is 92 or 93 and the rest is carried over. The payment counts in the monthly net; borrowing and early repayment are one-off lines | Headless in `Ma`, 2026-12-28: 4000 borrowed in month 3, 45 payments from month 4, 274.34 still owed at the end. Borrowing 4000 more on top of 1000 refused; a second 1000 doubles the payment (23.03 to 46.06) and has no interest in its first month; repaying 500 of 1943.26 lowers it to 34.21; repaying 9999 takes only what is owed and clears the loan. With 3 payments set, the loan ends at 0 after the third. All 0 after `ResetDemoTown`. Section seen in rendered screenshots; clicking the buttons not tried |
| E6 | Clean Islands Grant and clawback | Done | Sim:2235 `ApplyForGrant`, Sim:2196 `CanApplyForGrant` (gives the reason), Sim:2249 `CheckGrantPromise` (month end, before the ledger closes), `GetPublicBacking` in Sim.h (returns Happiness until districts exist), `Grant...` tuning values in Sim.h, HUD:1026 `DrawTownHallPanel` (Clean Islands Grant section) | Nothing found missing. The promise counts as kept at the first month end it is true, so coal can be reopened afterwards, and a promise that is already true can still be picked. "Coal closed" can't be picked once an emergency has closed the plant | Headless in `Ma`, 2026-12-28: refused in month 5, with too little money and with too little backing. 50% promise missed at month 30, -1500; kept in month 8 or 9 with a turbine (seeds 1-5). Coal promise kept at the month end after the plant was closed; closed by the emergency instead, it was missed at month 30. Taken in month 31, the deadline is month 48 and it is checked before the game ends. Not taken again after `ResetDemoTown`. Section seen in rendered screenshots; clicking the buttons not tried |
| E7 | Community shares and dividends | Done | Sim:437 `CanPayAs` (backing and money, gives the reason), Sim:418 `GetBuildCost`, Sim:524 `PlaceBuilding`, Sim:3827 `UpdateConstruction` (raising, then building), Sim:1089 `StepMonth` (Dividend line), `SharesRaised`, `RaisingHoursLeft`, `FinishedAtHour` and the `Windward > Tuning > Ownership` values in Sim.h, HUD:437 `DrawToolbar` (Town, Shares, Developer buttons), HUD:1346 `DrawConstruction`, PC:646 `GetBuildOwner` | Nothing found missing in what was asked. Which buildings offer a choice is the list `OwnerChoiceBuildings` in Sim.h (community wind and solar, by Data Asset name). Build CO2 counts when the building is placed, not when building starts. Backing is only checked when it is placed. Upkeep starts at the end of the month the turbine is finished (as for every building), the dividend one month later. The residents' part never enters the town's money. `AddSupport` (Sim:465, +15) only writes to the log until districts exist | Headless in `Ma`, 2026-12-28: SharesTurbine, see X13. Community solar placed 10 hours into month 2: 1620 paid, 1080 raised, raising 72 hours, then building 48, dividend 5.4 a month (5 in the ledger). Refused with backing exactly at the limit, with too little money, and for small wind and battery. Can't be demolished, also while raising. A reset while raising leaves nothing behind. In a rendered run (`-RenderOffscreen`, clicks sent by a temporary test command): buttons, ghost, status line, label above the site, hover card and inspect panel all right; not played by hand |
| E8 | Private developers and community fund | Partial | Same functions as E7, with owner Developer; the rules for a developer's power are in E4 | No community fund. `AddSupport` (+5) only writes to the log until districts exist | Headless in `Ma`, 2026-12-28: free, also while the town is in debt; building starts at once; owner Developer. DevTurbine: see X13. Button and placing clicked in the same rendered run as E7 |
| E9 | Local fundraising | Missing | None | All of it | - |
| E10 | Monthly income and cost breakdown | Done | Sim:2269 `AddLedger` (the only place money changes after the start), Sim:986 `StepMonth`, `FWindwardLedger` and `FWindwardLedgerLine` in Sim.h, `LedgerMonthsKept` 48, HUD:1026 `DrawTownHallPanel` (add sections, rows or buttons there; since 2026-12-28 two columns: ledger left, decisions right, and a blocked button shows why under it), PC:885 `ToggleTownHallPanel` (M) | Nothing found missing. `Net` is monthly income minus costs, without one-off lines, as on the Money card. Lines that are 0 are not stored or shown | Headless in `Ma`, 2026-12-28: old money + all lines = new money in every month of all six runs (X13), no line is 0. 2026-12-27, older values: Nothing month 1 = tax 168, market 42, coal fuel -53, total 157. Nothing and WindTest seed 1: old money + all lines = new money in all 48 months, and both main CSV files are identical to before the ledger. Reset with 2 finished months, roads -30 and a building -900 in the ledger left it empty. Repairs, insulation, rooftop solar, power lines, refunds and reopening coal use the same function but were not run. Panel seen in rendered screenshots, opened by console command, and it closed the Goals panel; M key, mouse clicks and the other way round not tried |
| E11 | Energy bills and energy poverty | Missing | None (bills appear only in message text) | All of it | - |

### Jobs and coal
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| J1 | Jobs by sector | Partial | Sim:1079 `RecalculateEnvironment` | One town-wide total; no sector split | Not tested |
| J2 | Retraining centre | Missing | One message line only (Sim:655) | All of it | - |
| J3 | Four-stage coal closure and repurposing | Partial | Sim:638 `SetCoalPlantOpen` | Instant close/reopen only; no stages, no repurposing | Not tested |
| J4 | Factory retrofit | Missing | None | All of it | - |

### People and politics
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| P1 | Districts, Support and Awareness | Missing | None (happiness per home only) | All of it | - |
| P2 | Planning consultations | Missing | None | All of it | - |
| P3 | Pledges, political capital, policies | Missing | None | All of it | - |
| P4 | Elections and opposition | Missing | None | All of it | - |
| P5 | Named citizens and messages | Partial | Sim:1416 `Say`, HUD:87 `HandleSimMessage` | Messages work by role ("Fisher"); no names or stories | Not tested |

### Climate and events
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| V1 | Pollution plumes and wind | Done | Sim:76 `ForEachPlumeCell`, Sim:1327 `UpdatePlumeFromMonth`, PC:974 `UpdatePlumePreview` | Nothing found missing | Play test by the user, 2026-12-27: step 8 passed. Smoke drift and push change every month in the headless logs |
| V2 | Carbon budget | Done | Sim:127 `StartNewGame`, Sim:1430 `GetGoalStars` | Nothing found missing | Headless in `Ma`, 2026-12-27: budget is 3206 t (48 months) at the start and again after a reset; using it all triggers the climate emergency (T4). 2026-12-25: CO2 used adds up monthly and Goal 13 stars change with it |
| V3 | Flood, heatwave, windless week, fuel shock | Missing | None (random calm days at Sim:673, steady fuel rise at Sim:864) | All four events | - |
| V4 | Boiler failure and story beats | Missing | None | All of it | - |
| V5 | Investor proposals and greenwashing | Missing | None | All of it | - |
| V6 | Trees and flood defences | Missing | None (tree shapes in the park model are visual only) | All of it | - |

### World
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| W1 | Roads, zones, placement, power lines | Done | Sim:300 `CanPlaceBuilding`, 355 `PlaceBuilding`, 469 `AddRoadCells`, 513 `AddPowerLineCells`, 569 `PaintZone` | Nothing found missing | Play test by the user, 2026-12-27: step 4 and 7 passed |
| W2 | Construction time | Done | Sim:3339 `UpdateConstruction`, Sim:461 `PlaceBuilding`, `BuildMonths` in WindwardBuildingData.h, HUD:1029 `DrawConstruction`, Scripts/set_build_months.py | Nothing found missing. `BuildMonths`: community wind 4, community solar 2, battery 2, everything else 1 | Headless in `Ma`, 2026-12-27: community wind turbine 75% after 3 months, finished after 4 (96 hours), no power before that. All 14 Data Asset values read back; solar and battery not built in a test. Play test of the progress bar the same day, before this change: step 4 passed |
| W3 | Bus routes and EV chargers | Missing | None (cars are cosmetic) | All of it | - |
| W4 | Energy Office research | Missing | None | All of it | - |

### UI and polish
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| U1 | HUD, build menu, time controls | Done | HUD:323 `DrawTopBar`, HUD:427 `DrawToolbar`, PC:707 `CycleSpeed` | Nothing found missing | Play test by the user, 2026-12-27: step 2 (and 9, power bar) passed |
| U2 | Inspect card and overlays | Done | HUD:728 `DrawInspectPanel`, HUD:873 `DrawOverlayPanel`, Sim:3075 `RefreshOverlay` | Nothing found missing; 4 overlays | Play test by the user, 2026-12-27: step 6 and 8 passed. Penalty "No power this month" (-15) confirmed headless 2026-12-25 |
| U3 | Goal scores and Sustainability Quotient | Partial | Sim:1364 `GetGoalStars`, HUD:927 `DrawGoalsPanel` | No Sustainability Quotient | Not tested |
| U4 | Scorecard, monthly report, debrief | Partial | HUD:70 `HandleMonthPassed`, HUD:92 `HandleGameEnded` | One-line monthly message and end banner; no scorecard or debrief | Not tested |
| U5 | Tutorial and Field Notes | Partial | Sim:824, Sim:963 | Two Field Notes only; no tutorial | Not tested |
| U6 | Save and load | Missing | None | All of it | - |
| U7 | Final meshes, day/night, smoke, night lights | Partial | Sim:3001 `UpdateDayNightAndFog`, Sim:2649 `UpdateSmoke`, WindwardPlaceholderArt.cpp | No night lights; no final meshes: Mesh is empty on all 14 building Data Assets, so every building uses a placeholder model | Mesh fields read in editor 2026-12-25. Sun: play test by the user, 2026-12-27: step 3 passed, before the 15-second day. Holding the midday look at 4x and 8x (`HoldSunAtSpeed`, `HeldSunHour`): seen steady in play by the user, 2026-12-27 |

### Not on the list
| ID | Feature | Status | Files and main function | What is missing | Tested how |
|---|---|---|---|---|---|
| X1 | Zones grow homes and industry by themselves | Done | Sim:1208 `GrowZones`, Sim:1231 `GrowOne` | Nothing found missing | Play test by the user, 2026-12-27: step 7 passed. Headless the same day: `WindwardTestTown` grew from 56 to 64 buildings in 4 months, homes and industry |
| X2 | Market state: empty, partly open, busy | Done | Sim:891 `StepMonth` | Nothing found missing | Headless in `Ma`, 2026-12-27, thresholds forced with `set`: empty = 80 jobs in town, 0 homes near a market, net +107; partly open = 85 jobs, 42 homes, +157; busy = 95 jobs, 42 homes, +157. Reopened after being empty. The new state affects money from the next month |
| X3 | Parks raise happiness and clean smoke | Done | Sim:1079 `RecalculateEnvironment` | Nothing found missing | Play test by the user, 2026-12-27: step 5 passed |
| X4 | Repair and insulate homes | Done | Sim:597 `RepairHome`, Sim:611 `InsulateHome` | Nothing found missing | Play test by the user, 2026-12-27: step 6 passed |
| X5 | Families move out or in | Done | Sim:901-937 `StepMonth` | Nothing found missing | Headless in `Ma`, 2026-12-27: `MoveOutBelowHappiness` 100 = lived-in homes 42, 28, 20, 18; back at 25 = stayed 18; `MoveInAboveHappiness` 0 = 25, 31, 33; back at 60 = stayed 33. Also seen with the normal values in the 14-month test town run: 2 families moved in when happiness reached 60, 1 left later |
| X6 | 10 milestones with tracker panel | Done | Sim:3503 `MilestoneValue`, Sim:3801 `CheckMilestones`, Sim:1562 `AverageCleanPercent`, HUD:1243 `DrawMilestonePanel` | Nothing found missing. See the risk about milestone 10 after an emergency | Play test by the user, 2026-12-27: step 8 passed, before the cash was removed. Headless the same day, scripted town with `CleanPowerTarget` 30: clean power was 42% and 32% in months 1 and 2, but both clean-power milestones waited for 3 full months. Closing coal by hand completed milestone 9; closing by emergency, with milestones 1-8 done, did not. Milestone 9 after an emergency (headless 2026-12-27, budget 200 t, tracker set with `set WindwardSimulation MilestoneIndex 8`): "Milestone missed: the climate emergency closed the plant for you" once, then milestone 10, both when the tracker was already there and when it got there later. Milestone 10 not tested |
| X7 | Cosmetic walkers and cars | Done | WindwardCitizens.cpp:257 `TickComponent` | Nothing found missing | Play test by the user, 2026-12-27: step 1 passed |
| X8 | Demo keys: F9 reset, F10 clean energy | Done | PC:890 `ResetDemoTown` (also a console command), Sim:2993 `ResetToStartingTown`, Sim:127 `StartNewGame`, HUD:98 and WindwardCitizens.cpp:100 `HandleGameReset`, PC:902 `DemoCleanEnergy` | Nothing found missing | Headless in `Ma`, 2026-12-25: 6 months, reset, 1 month gave the same month line and the same 55 buildings (all fields) as a fresh start; same result (58 buildings) with player roads, zones and a turbine. Reset after game over cleared the end banner, toasts, walkers and cars. F9 and F10 both confirmed working in play by the user, 2026-12-25 |
| X9 | Noise terrain and unbounded map, off by default | Untested | Sim:1568 `GetTerrainAt`; Sim.h:309, 313 | Nothing found missing in the rules code | Not tested |
| X10 | Build CO2 and carbon payback | Done | Sim:461 `PlaceBuilding`, Sim:1622 `GetCarbonPaybackMonths` | Nothing found missing | Changed 2026-12-27 to months, with output capped at the town's demand: play test by the user the same day showed 1.4 months, which matches 120 t / (122 kW x 720 h x 1 t/MWh) = 1.37. Before the change, headless in `Ma`, 2026-12-27: the `WindwardTestTown` turbine took CO2 used from 0 to exactly 120 t; month 1 then read 134 t = 120 + 13.6 t of coal. Payback starts at 26.3 days = 120 / (500 kW x 0.38 x 24 h x 1 t/MWh), as by hand, and is 0 once the saved CO2 passes 120 t |
| X11 | Developer commands and screenshot flag | Untested | PC:845 `WindwardSkip`, PC:1078 `WindwardTestTown`, HUD:257 | Nothing found missing | Partly, headless 2026-12-27: `WindwardSkip` and `WindwardTestTown` work. Screenshot flag not tested |
| X12 | Cel-shading look | Done | `Content/Material/MI_PP_CelShading` (parent `M_PP_CelShading`), applied by the PostProcessVolume in `Ma` | Nothing found missing; no code, so it only affects `Ma` | Play test by the user, 2026-12-27: step 1 passed. Setup read in editor 2026-12-25 (see Editor values) |
| X13 | Repeatable economy test | Done | PC:1293 `WindwardEconTest` (also writes `<Plan>_<Seed>_ledger.csv`: Month, Key, Amount, OneOff), PC:1184 `GetEconPlans` (plan table, with an optional `StartingMoney` per plan), Sim:405 `AdvanceToMonthEnd`, `FWindwardMonthReport` in Sim.h, Sim:2040 `NextWeatherRandom` | Nine plans so far: Nothing, WindTest (starts with 6000 coins), Cheap and FullCost (Nothing at that price), OneTurbine (month 3: borrow 4000, one community wind turbine), GrantMissed (month 6: grant with the 50% promise, nothing built), GrantKept (both), DevTurbine (month 3: a developer builds the OneTurbine turbine, no loan) and SharesTurbine (month 3: borrow 1000, the same turbine with community shares). SharesTurbine builds nothing with seed 5: smoke lowers backing to 47 at the start of month 3, so the shares are refused | Headless in `Ma`, 2026-12-28, SharesTurbine seeds 1-4: 10729, 11863, 11156 and 10201 coins, never below 708; 2400 paid in month 3, first power in month 10, dividend 8 a month in months 10-48. Seed 5: refused, 2013 coins; with `SharesMinBacking` set to 45 it is 11068, never below 708. All older plans and DevTurbine unchanged. Old money + all lines = new money in every month of all 45 runs. Before shares: Headless in `Ma`, 2026-12-28, DevTurbine seeds 1-5: 8412, 9082, 8641, 8209 and 8726 coins, same coal as OneTurbine and exactly the turbine's MWh less sold in every month, no building or upkeep lines. Old money + all lines = new money in every month of all 40 runs. After the loan and grant: Nothing, WindTest, Cheap and FullCost give the same files as before, apart from the new last column LoanOwed. OneTurbine seeds 1-5: 10018, 11184, 10390, 9663 and 10571 coins, never below 1920. GrantMissed seed 1: 5352 at month 29, 3824 at month 30, 3549 at the end. GrantKept: exactly 3000 more than OneTurbine for each seed. Old money + all lines = new money in every month of all 17 runs. Before the loan and grant: Headless in `Ma`, 2026-12-28, seed 1: Nothing 2049 coins, WindTest 14535, FullCost 6855, Cheap bankrupt after 42 months (-1151). WindTest seed 2: 15715. WindTest months with no coal: +324, later 329 to 356 as families move in and the market gets busy. New column SoldMWh. Before the new prices: Headless in `Ma`, 2026-12-27: Nothing = 48 rows, 7477 coins, 3206 t since the climate emergency rule (before it 9140 coins, 4216 t, identical file in a second run). WindTest seeds 1-5: turbine at (16,8), first power in month 5; from month 6 clean power is 39-41% in every calm month and 100% in every medium and strong month. The wind differs between all five seeds, the files are identical when repeated in reverse order, and Nothing has the same wind as WindTest (seeds 1 and 3). Demand = coal + clean in every row. 6 months, reset, 1 month still equals a fresh start |

## 3. Known bugs and risks

**Bugs**
- None known. The fuel price rising one month early (E1) was fixed 2026-12-27.

**Risks**
- **CO2 rate lags by up to a month.** It now shows last month's rate, so closing the coal plant changes the rate and the Goal 13 stars only at the next month end.
- **Editor hung when starting play on 2026-12-25.** Start Play through Unreal MCP timed out and the editor stopped responding; cause not known. The headless game run of the same saved level worked.
- **Milestone 10 looks out of reach after a climate emergency.** It needs 3 stars on every goal, but Goal 13 gives 3 only while CO2 is within the budget, and the emergency starts when the budget is used up. From reading `GetGoalStars`, not tested.
- **Goal 7 stars and the figure beside them differ.** Stars use the 12-month average, but the top bar and goals panel still show this month's clean power, so 100% can appear with few stars.
- **An empty town scores 3 stars for jobs.** With nobody left there are no workers, so Jobs reads 100% (seen after the emergency, months 47-48).
- **The no-action budget is hit exactly.** The budget equals 36.5 months of starting coal use, so rounding decides whether coal closes at 3206 t or one hour later at about 3210 t.
- **Power overlay still shows never-connected buildings in blackout red.** `bDark` is checked before the "not connected" orange (WindwardSimulation.cpp, `RefreshOverlay` colours); only the hover card and inspect panel were changed.
- **Numbers inside logic.** Milestone targets (WindwardSimulation.cpp, `MilestoneValue`), the 12 months of history (`StepMonth`), speeds (CityPlayerController.cpp:712).
- **Carbon payback can still be optimistic (X10).** Each building is capped at the whole town's demand, so with several turbines or panels they each count the same demand.
- **HLOD warning at startup.** The game run cannot load `HLODBuilderInstancingSettings` for `Content/Ma_HLOD0_Instancing`. No effect seen on the game rules.
- **GameFeatureData error at startup.** The headless run logs two errors: Asset Manager settings have no entry for GameFeatureData. The run still exits 0.
- **Graphics API is Vulkan** (Config/DefaultEngine.ini:13), changed from DX12 in f75b7e3. Confirm this was intended.

**Design notes**
- One wind level a month. Milestones and scores must use an average over several months, not one month.

## 4. Editor values

Read through Unreal MCP on 2026-12-25 at b1968cc, level `Ma`; actor and grid rows updated the same day after the level fix.

| Check | Result |
|---|---|
| WindwardSimulation actors | 1. The empty duplicate (`..._UAID_C01850FD4E22C11D03_2071963423`) was deleted; no other actor referred to it |
| GridManager actors | 1 (`BP_GridManager`) |
| Simulation (`..._UAID_88AEDD24A372AA1D03_1892916375`) | 55 StartingBuildings (market, town hall, school, clinic, coal plant, 50 houses of which 8 empty) and 4 StartingRoads, as in the setup script. GrowHouse, GrowFlatBlock, GrowWorkshop and GrowFactory are set to their Data Assets. Every other tuning value equals the C++ default |
| Grid | 48x32 cells (was 24x24), same as the setup script. TileSize 800. `BP_GridManager` default is still 24x24, TileSize 1000; C++ default 12x12, 200 |
| Alignment after resize | The grid is centred on (0,0), so the town moved 9,600 units toward -X and 3,200 toward -Y. Ground is flat at Z = 0 at every point sampled and the landscape extends past the grid. No placed scenery except the sky sphere. PlayerStart (-200, 0) was not moved: it is now over cell (23,16), about 2,300 units from the town centre (before: cell (11,12)). View not checked on screen |
| 14 building Data Assets | Costs changed 2026-12-28 with Scripts/set_building_costs.py and read back: community wind 4000, community solar 2700, battery 3500, small wind 350. On 2026-12-25 Cost, MonthlyIncome, Jobs, PowerUseKW and MaxOutputKW all match `Tools/windward_setup.py`; other fields not compared |
| Data Assets with a Mesh | 0 of 14 (Material is also empty on all 14) |
| Cel-shaded look | `MI_PP_CelShading`, an instance of the post-process material `M_PP_CelShading` with no scalar, vector or texture overrides. Applied as a post-process material (weight 1) on the one PostProcessVolume in `Ma`, which is enabled and unbound, so it covers the whole level. Runs before depth of field |

## 5. Next up

- Press Play and check on screen: milestone panel without coins, debt and climate messages, no Reopen button after the emergency (T4, E2).
- Press Play and click the loan and grant buttons in the Town Hall panel (E5, E6).
- Make `GetPublicBacking()` use districts once they exist (E6).
- Press Play and check the Town Hall panel: the three power price buttons (E3), M key, clicking the Money card, the x, and that it and the Goals panel close each other (E10).
- Decide whether milestone 10 should still be reachable after an emergency (X6).
- Decide whether SharesTurbine should wait for enough backing: with seed 5 the shares are refused in month 3 (X13).
- Press Play and try the Town, Shares and Developer buttons for community wind and solar (E7, E8).
- Community fund for private developers (E8); no rule for it yet.
- Make `AddSupport()` change district support once districts exist (E7, E8).
- Give the power price an effect on people (E11); no rule for it yet.
- Election, to finish T4.

## 6. Change log
- 2026-12-28: Added community shares (E7) and private developers (E8) as ways to pay for community wind and solar, with three buttons in Build mode. New ledger line for dividends. `AddSupport()` only logs for now. Economy test: new plan SharesTurbine (X13). Built and rules tested headless; buttons, placing and bulldozing clicked by a test command in a rendered run, not played by hand.
- 2026-12-28: Added generator owners (E4): Town, Community, Developer and Household. The town no longer sells developers' power (also when it comes out of a battery), pays no upkeep for it and can't demolish it. Inspect panel shows the owner (U2). Economy test: new plan DevTurbine (X13). Built and rules tested headless; panel checked in rendered screenshots, clicks not tried.
- 2026-12-28: Added the green loan (E5) and the Clean Islands Grant (E6), each with a section in the Town Hall panel, which now has two columns and shows why a button is blocked (E10). Economy test: new plans OneTurbine, GrantMissed and GrantKept, new column LoanOwed (X13). Built and rules tested headless; panel checked in rendered screenshots, clicks not tried.
- 2026-12-28: Added electricity sales with three power prices (E3), a Power price section in the Town Hall panel and new money values (E1): coal fuel 3.5, upkeep divisor 200, market income 0, repair 100, insulation 100, rooftop solar 220, and higher costs for wind, solar and batteries (Scripts/set_building_costs.py). Zero ledger lines hidden (E10). Economy test: WindTest starts with 6000 coins, new plans Cheap and FullCost, new column SoldMWh (X13). Built and rules tested headless; panel checked in a rendered screenshot, clicks not tried.
- 2026-12-27: Added the money ledger, the Town Hall panel (M or the Money card) and the ledger CSV from `WindwardEconTest` (E10, X13). No money rules changed. After a climate emergency the "Close the coal plant" milestone is shown as missed and the tracker moves on (X6). Built and rules tested headless; panel checked in rendered screenshots, keys and clicks not tried.
- 2026-12-27: Recorded the play check of the sun: steady at 4x and 8x (U7). U7 stays Partial (no night lights or final meshes). No game code changed.
- 2026-12-27: Bankruptcy after 6 months in a row past the debt limit and climate emergency when the carbon budget runs out; low-happiness loss removed (T4). Milestones pay no coins (E2). Clean-power milestones use the last 3 full months, Goal 7 stars the last 12 or as many as exist (X6). Town messages and game over are now written to the log. Built and rules tested headless; HUD not checked on screen.
- 2026-12-27: Added the `WindwardEconTest <Plan> [Seed]` command, which writes one CSV row a month (X13). Wind has its own random stream from `RandomSeed`, so building choices no longer change the weather; the same seed gives different wind than before this change. One wind level a month is now a design note. Payback in months confirmed in play (X10 Done). Built and tested headless.
- 2026-12-27: One simulated day now stands for one month, over 48 months (T1, T2, T3). Energy and coal CO2 are scaled once, in `StepHour`; the CO2 rate shows last month's figure; blackout share uses the hours simulated that month. Fixed the fuel price rising a month early (E1). Carbon payback is in months and capped at the town's demand (X10). `ConstructionHoursPerCell` replaced by `BuildMonths` on the building Data Assets (W2). Sun holds its midday look at 4x and 8x (U7). Built and rules tested headless; sun and payback text not checked on screen.
- 2026-12-27: Recorded test results. Play test (9 steps) passed: V1, W1, W2, U1, U2, X1, X3, X4, X6, X7 and X12 marked Done; N1 and the U7 sun confirmed in play. Headless: X2, X5, X10 and E1 marked Done, 12-month run added to Snapshot. Found one bug (fuel price a month early) and two risks. No game code changed; not rebuilt.
- 2026-12-25: Blackout rule changed (N1): a building without power counts if its network has a source or it had power before; never powered with no source still does not count. Hover card and inspect panel show "Not connected to power" for never-connected buildings, and the happiness penalty is now called "No power this month" (U2). Built and rules tested headless; HUD text not checked on screen.
- 2026-12-25: Fixed seven bugs: power bar no longer subtracts wasted power (U1); a battery is not a power source (N1); an unconnected building is no longer a town blackout, new `bEverPowered` set in `StartNewGame()` (N1); upkeep only for finished buildings (E1); HUD uses `InsulatedPowerMultiplier` (U2); sun no longer jumps at 15:00 (U7); clean-power milestones use last month's share (X6). Built and rules tested headless; HUD and sun not checked on screen.
- 2026-12-25: X8 marked Done: the user confirmed F9 and F10 work in play. No code changed.
- 2026-12-25: Fixed the F9 reset. `StartNewGame()` now sets all state for both the first start and the reset, frees the grid cells first, and restores the seed, wind, smoke, month figures and carbon budget; speed also goes back to 1x. `GridManager` no longer clears cells after the town is placed. Added the `OnGameReset` event (HUD and citizens) and the `ResetDemoTown` console command. Built and tested headless (rows X8, V2).
- 2026-12-25: Level `Ma`: grid set to 48x32 and the empty duplicate WindwardSimulation actor deleted. Checked with a headless game run (55 buildings, 122 kW, 4809 t); not checked on screen. No code changed.
- 2026-12-25: Read editor values through Unreal MCP and added "Editor values"; updated Snapshot, U7, X12 and the risks (two simulation actors confirmed, grid too small for the starting town). No game code or assets changed; not built.
- 2026-12-25: Build command and headless run both succeeded (see Snapshot). `ue.bat` now logs full output (script lines were missing); `CLAUDE.md` uses `.\ue.bat`. No game code changed.
- 2026-12-25: Added `Claude outputs/` and `cc_logs/` to `.gitignore`.
- 2026-12-25: Moved `settings.json` to `.claude/`; checked it is valid with 19 Read deny rules, and that `Docs/` matches the commit. Build and headless run still to do.
- 2026-12-25: Project setup: `ue.bat` to UE 5.8, Commands section in `CLAUDE.md`, `Docs/` and `.antigravityignore` put back, ID note in `GDD_SPEC.md`. Not built or run.
- 2026-12-24: Audited all features against the new list; replaced this file and archived the GDD version as `HANDOVER_GDD_2026-12-24.md`.
- 2026-12-24: Added project rules to `CLAUDE.md`.
- 2026-12-17: f75b7e3 CelShading (also F9/F10 demo keys, day/night, 120 s hours, starter content).
- 2026-12-14: 8692063 Track Unreal binaries with Git LFS.
- 2026-12-14: 3074d5a Add citizens, construction, linked metrics and milestones.
- 2026-12-14: 7fbfd77 Add inspect panel, info views and UN goals panel.
- 2026-12-14: a6c1cdf Add coal-linked smoke, wind-driven turbines and placement feedback.
- 2026-12-14: b48be75 Add low-poly placeholder models and a camera framing command.
- 2026-12-14: 2856b17 Add road-driven grid, game HUD and flat placeholder colours.
- 2026-12-12: 8b545c6 Keep WindwardSimulation always loaded.
- 2026-12-12: 0a2dbf1 Add wind dial, plume preview and sparse grid.
- 2026-12-12: cd50988 Add wind-blown pollution.
- 2026-12-12: d60015d Update handover PDF.
- 2026-12-12: 91939ba Add Windward simulation: metrics, power, zones and goals.
- 2026-12-10: 5f95e31 Grid_Snap.
- 2026-12-10: 10ab08f Initial commit.
