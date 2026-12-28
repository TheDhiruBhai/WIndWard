"""
Windward one-click setup. Safe to re-run: existing assets are updated, not duplicated.

Creates the building Data Assets, sets the grid size, places the WindwardSimulation actor with the
starting town, and fills the player controller's build menu. Values follow "Windward - Core Design"
and the browser playtest (see Docs/Windward-Simulation-Setup.md).

Run with the editor closed:
  UnrealEditor-Cmd.exe Builder.uproject -run=pythonscript -script="<repo>/Tools/windward_setup.py" -unattended -nullrhi
Or from the editor: Tools > Execute Python Script.
"""
import unreal

BASE = "/Game/CityBuilder/Buildings"
MAP = "/Game/Ma"
CONTROLLER_BP = "/Game/CityBuilder/Blueprints/BP_CityPlayerController"
GRID_X, GRID_Y = 48, 32

R = unreal.WindwardRole
eal = unreal.EditorAssetLibrary
log = unreal.log


def setp(obj, name, value):
    """Set a property by its C++ name, falling back to the Python (snake_case) name."""
    try:
        obj.set_editor_property(name, value)
        return
    except Exception:
        pass
    keys = {name.lower()}
    if name.startswith("b") and name[1:2].isupper():
        keys.add(name[1:].lower())
    for attr in dir(obj):
        if attr.replace("_", "").lower() in keys:
            obj.set_editor_property(attr, value)
            return
    raise RuntimeError("Property not found: %s on %s" % (name, obj.get_name()))


# name, display name, one-line description, role, footprint, cost, extra properties
BUILDINGS = [
    ("DA_House", "Terraced house", "A family home. Insulate it to cut its power use and cheer it up.", R.HOME, (1, 1), 0,
     {"PowerUseKW": 1.0, "Residents": 4, "bPlayerCanPlace": False, "PlaceholderHeight": 0.5}),
    ("DA_FlatBlock", "Flat block", "Twelve people on the footprint of four houses.", R.HOME, (2, 2), 0,
     {"PowerUseKW": 3.0, "Residents": 12, "bPlayerCanPlace": False, "PlaceholderHeight": 1.2}),
    ("DA_Workshop", "Workshop", "Small industry: jobs and income, a little smoke and noise.", R.INDUSTRY, (2, 2), 0,
     {"PowerUseKW": 80.0, "Jobs": 10, "MonthlyIncome": 30, "Pollution": 20.0, "PollutionRadius": 2,
      "NoisePenalty": 5, "NoiseRadius": 2, "bPlayerCanPlace": False, "PlaceholderHeight": 0.6}),
    ("DA_Factory", "Factory", "Big employer. Keep it away from homes, or plant parks in between.", R.INDUSTRY, (3, 3), 0,
     {"PowerUseKW": 160.0, "Jobs": 30, "MonthlyIncome": 80, "Pollution": 40.0, "PollutionRadius": 3,
      "NoisePenalty": 10, "NoiseRadius": 3, "bPlayerCanPlace": False, "PlaceholderHeight": 0.9}),
    ("DA_Park", "Park", "Cheap way to cheer up streets and soak up smoke.", R.PARK, (1, 1), 20,
     {"HappinessBonus": 10, "HappinessRadius": 3, "PollutionCleaning": 5.0, "PollutionCleaningRadius": 2,
      "PlaceholderHeight": 0.1}),
    ("DA_Market", "Market square", "Fills up as the town gets happier: busy at 60 or more.", R.MARKET, (3, 3), 0,
     {"PowerUseKW": 20.0, "Jobs": 15, "HappinessBonus": 10, "HappinessRadius": 10,
      "bPlayerCanPlace": False, "bPlayerCanRemove": False, "PlaceholderHeight": 0.3}),
    ("DA_TownHall", "Town hall", "A town service. Part of the scenery in this phase.", R.SERVICE, (3, 3), 0,
     {"PowerUseKW": 20.0, "bPlayerCanPlace": False, "bPlayerCanRemove": False, "PlaceholderHeight": 1.0}),
    ("DA_School", "School", "A town service. Part of the scenery in this phase.", R.SERVICE, (3, 2), 0,
     {"PowerUseKW": 20.0, "bPlayerCanPlace": False, "bPlayerCanRemove": False, "PlaceholderHeight": 0.7}),
    ("DA_Clinic", "Clinic", "A town service. Part of the scenery in this phase.", R.SERVICE, (2, 2), 0,
     {"PowerUseKW": 20.0, "bPlayerCanPlace": False, "bPlayerCanRemove": False, "PlaceholderHeight": 0.7}),
    ("DA_CoalPlant", "Coal power station", "Fills any gap the sun and wind leave. Smoky and costly.", R.COAL_PLANT, (6, 6), 0,
     {"MaxOutputKW": 5000.0, "CO2PerMWh": 1.0, "Jobs": 80, "Pollution": 80.0, "PollutionRadius": 6,
      "NoisePenalty": 10, "NoiseRadius": 4, "bPlayerCanPlace": False, "bPlayerCanRemove": False, "PlaceholderHeight": 1.6}),
    ("DA_SmallWind", "Small wind turbine", "Output follows the wind: calm 10%, medium 30%, strong 60%.", R.WIND, (1, 1), 350,
     {"MaxOutputKW": 10.0, "EmbodiedCO2Tonnes": 2.0, "PlaceholderHeight": 1.5}),
    ("DA_CommunityWind", "Community wind turbine", "Big clean output, but noisy for close neighbours.", R.WIND, (2, 2), 4000,
     {"MaxOutputKW": 500.0, "NoisePenalty": 10, "NoiseRadius": 3, "EmbodiedCO2Tonnes": 120.0, "BuildMonths": 4, "PlaceholderHeight": 3.0}),
    ("DA_CommunitySolar", "Community solar", "Works in daylight only.", R.SOLAR, (3, 3), 2700,
     {"MaxOutputKW": 250.0, "EmbodiedCO2Tonnes": 60.0, "BuildMonths": 2, "PlaceholderHeight": 0.15}),
    ("DA_Battery", "Community battery", "Charges from spare sun and wind, then powers the town when they fall short.", R.BATTERY, (3, 2), 3500,
     {"BatteryCapacityKWh": 2000.0, "BatteryRateKW": 500.0, "BatteryEfficiency": 0.9, "EmbodiedCO2Tonnes": 40.0,
      "BuildMonths": 2, "PlaceholderHeight": 0.5}),
]

# Money values on the simulation actor. Keep them the same as the C++ defaults in WindwardSimulation.h.
MONEY = {"StartingMoney": 2000, "CheapPricePerMWh": 1.0, "FairPricePerMWh": 2.0, "FullCostPricePerMWh": 3.5,
         "CoalFuelCostPerMWh": 3.5, "UpkeepDivisor": 200.0, "MarketIncomePerHomeInRing": 0,
         "RepairCost": 100, "InsulateCost": 100, "RooftopSolarCost": 220}

BUILD_MENU = ["DA_Park", "DA_CommunitySolar", "DA_CommunityWind", "DA_SmallWind", "DA_Battery"]


def make_assets():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    assets = {}
    for name, display, desc, role, (w, h), cost, extra in BUILDINGS:
        path = "%s/%s" % (BASE, name)
        if eal.does_asset_exist(path):
            asset = eal.load_asset(path)
        else:
            factory = unreal.DataAssetFactory()
            factory.set_editor_property("data_asset_class", unreal.WindwardBuildingData)
            asset = tools.create_asset(name, BASE, unreal.WindwardBuildingData, factory)
        setp(asset, "DisplayName", display)
        setp(asset, "Description", desc)
        setp(asset, "Role", role)
        setp(asset, "Footprint", unreal.IntPoint(w, h))
        setp(asset, "Cost", cost)
        for key, value in extra.items():
            setp(asset, key, value)
        eal.save_loaded_asset(asset, only_if_is_dirty=False)
        assets[name] = asset
        log("Windward setup: %s ready" % name)
    return assets


def road(x0, y0, x1, y1):
    seg = unreal.WindwardRoadSegment()
    setp(seg, "Start", unreal.IntPoint(x0, y0))
    setp(seg, "End", unreal.IntPoint(x1, y1))
    setp(seg, "bWithPowerLine", True)
    return seg


def building(asset, x, y, lived=True):
    s = unreal.WindwardStartingBuilding()
    setp(s, "Data", asset)
    setp(s, "Origin", unreal.IntPoint(x, y))
    setp(s, "bRotated", False)
    setp(s, "bLivedIn", lived)
    return s


def starting_town(a):
    roads = [road(8, 15, 33, 15), road(13, 10, 13, 20), road(20, 10, 20, 20), road(13, 10, 20, 10)]
    town = [building(a["DA_Market"], 14, 11), building(a["DA_TownHall"], 17, 11), building(a["DA_School"], 14, 17),
            building(a["DA_Clinic"], 21, 17), building(a["DA_CoalPlant"], 27, 9)]
    house = a["DA_House"]
    for x in range(8, 27):
        if x in (13, 20):
            continue
        town.append(building(house, x, 14, x < 23))   # houses nearest the coal plant start run-down
        town.append(building(house, x, 16, x < 24))
    for y in range(11, 14):
        town += [building(house, 12, y), building(house, 21, y)]
    for y in range(17, 21):
        town += [building(house, 12, y), building(house, 19, y, y < 20)]
    town += [building(house, 21, 19), building(house, 21, 20)]
    return roads, town


def setup_level(a):
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    actor_sys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = actor_sys.get_all_level_actors()

    grids = [x for x in actors if isinstance(x, unreal.GridManager)]
    if not grids:
        raise RuntimeError("No GridManager in %s" % MAP)
    for g in grids:
        setp(g, "GridSizeX", GRID_X)
        setp(g, "GridSizeY", GRID_Y)
    log("Windward setup: grid set to %dx%d" % (GRID_X, GRID_Y))

    sims = [x for x in actors if isinstance(x, unreal.WindwardSimulation)]
    sim = sims[0] if sims else actor_sys.spawn_actor_from_class(unreal.WindwardSimulation, unreal.Vector(0, 0, 0))
    sim.set_actor_label("WindwardSimulation")
    roads, town = starting_town(a)
    setp(sim, "StartingRoads", roads)
    setp(sim, "StartingBuildings", town)
    setp(sim, "GrowHouse", a["DA_House"])
    setp(sim, "GrowFlatBlock", a["DA_FlatBlock"])
    setp(sim, "GrowWorkshop", a["DA_Workshop"])
    setp(sim, "GrowFactory", a["DA_Factory"])
    for key, value in MONEY.items():
        setp(sim, key, value)
    log("Windward setup: simulation placed with %d roads and %d starting buildings" % (len(roads), len(town)))

    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)


def setup_controller(a):
    bp = eal.load_asset(CONTROLLER_BP)
    cdo = unreal.get_default_object(bp.generated_class())
    menu = [a[n] for n in BUILD_MENU]
    setp(cdo, "BuildMenu", menu)
    setp(cdo, "SelectedBuilding", menu[0])
    eal.save_loaded_asset(bp, only_if_is_dirty=False)
    log("Windward setup: build menu set (%s)" % ", ".join(BUILD_MENU))


assets = make_assets()
setup_controller(assets)
setup_level(assets)
log("Windward setup: DONE")
