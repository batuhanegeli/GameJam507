"""
Imports Tools/Art/T_HUD_Potion.png as /Game/UI/HUD/T_HUD_Potion (UI texture). Safe to re-run.
Regenerate the PNG with Tools/Art/make_potion_icon.py.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import os
import unreal

png = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools", "Art", "T_HUD_Potion.png")
task = unreal.AssetImportTask()
task.set_editor_property("filename", png)
task.set_editor_property("destination_path", "/Game/UI/HUD")
task.set_editor_property("destination_name", "T_HUD_Potion")
task.set_editor_property("replace_existing", True)
task.set_editor_property("automated", True)
task.set_editor_property("save", False)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

tex = unreal.load_asset("/Game/UI/HUD/T_HUD_Potion")
tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
tex.set_editor_property("srgb", True)
unreal.log("GDDPOTION imported %s saved=%s" % (tex.get_path_name(), unreal.EditorAssetLibrary.save_loaded_asset(tex, False)))
