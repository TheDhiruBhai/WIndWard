"""Sets BuildMonths on the three building Data Assets that take longer than the default of 1 month.

Run from the repo root with the editor closed: .\\ue.bat Scripts\\set_build_months.py
Touches only these assets, not the level. Keep the values the same as in Tools/windward_setup.py.
"""
import unreal

BASE = "/Game/CityBuilder/Buildings"
BUILD_MONTHS = {"DA_CommunityWind": 4, "DA_CommunitySolar": 2, "DA_Battery": 2}

for name, months in BUILD_MONTHS.items():
    asset = unreal.EditorAssetLibrary.load_asset("%s/%s" % (BASE, name))
    if not asset:
        raise RuntimeError("Data Asset not found: %s" % name)
    asset.set_editor_property("build_months", months)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("Could not save %s" % name)

for path in sorted(unreal.EditorAssetLibrary.list_assets(BASE, recursive=False)):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if isinstance(asset, unreal.WindwardBuildingData):
        unreal.log("BuildMonths %s = %d" % (asset.get_name(), asset.get_editor_property("build_months")))
