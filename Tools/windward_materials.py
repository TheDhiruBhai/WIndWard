"""
Creates M_WW_Flat: a plain lit material whose base colour comes from a "Color" vector parameter.
The Windward simulation uses it to colour placeholder buildings by type, roads and the road-side tiles.
Safe to re-run (the material is rebuilt).

Run with the editor closed:
  UnrealEditor-Cmd.exe Builder.uproject -run=pythonscript -script="<repo>/Tools/windward_materials.py" -unattended
"""
import unreal

FOLDER = "/Game/CityBuilder/Materials"
NAME = "M_WW_Flat"
PATH = FOLDER + "/" + NAME

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

if eal.does_asset_exist(PATH):
    eal.delete_asset(PATH)

mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())

color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -400, 0)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(0.8, 0.8, 0.8, 1.0))
mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)

rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 220)
rough.set_editor_property("r", 0.85)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

# Road-side tiles are instanced meshes: without this flag the engine swaps in its default grey material.
for usage in (unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES,):
    try:
        mel.set_material_usage(mat, usage)
    except Exception:
        mat.set_editor_property("used_with_instanced_static_meshes", True)

mel.recompile_material(mat)
eal.save_asset(PATH, only_if_is_dirty=False)
unreal.log("Windward materials: saved %s" % PATH)
