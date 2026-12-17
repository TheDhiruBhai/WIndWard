import unreal

unreal.log("Headless Unreal Python is working")
assets = unreal.EditorAssetLibrary.list_assets("/Game", recursive=True, include_folder=False)
unreal.log("Asset count under /Game: %d" % len(assets))
