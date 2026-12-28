"""Sets Cost on the four energy building Data Assets.

Run from the repo root with the editor closed: .\\ue.bat Scripts\\set_building_costs.py
Touches only these assets, not the level. Keep the values the same as in Tools/windward_setup.py.
"""
import unreal

BASE = "/Game/CityBuilder/Buildings"
COSTS = {"DA_CommunityWind": 4000, "DA_CommunitySolar": 2700, "DA_Battery": 3500, "DA_SmallWind": 350}

for name, cost in COSTS.items():
    asset = unreal.EditorAssetLibrary.load_asset("%s/%s" % (BASE, name))
    if not asset:
        raise RuntimeError("Data Asset not found: %s" % name)
    asset.set_editor_property("cost", cost)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("Could not save %s" % name)

for path in sorted(unreal.EditorAssetLibrary.list_assets(BASE, recursive=False)):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if isinstance(asset, unreal.WindwardBuildingData):
        unreal.log("Cost %s = %d" % (asset.get_name(), asset.get_editor_property("cost")))
