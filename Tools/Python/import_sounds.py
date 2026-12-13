"""
Imports the game's sound effects / music (Tools/Audio/source/*.mp3 -> /Game/GDD/Audio) and the R skill icon
(Tools/Art/T_HUD_Skill_R.png -> /Game/UI/HUD/T_HUD_Skill_R). Safe to re-run.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(ROOT, "Tools", "Audio", "source")
LOOPING = {"MUS_MainMenu", "SFX_E_Loop", "SFX_Steps_Castle", "SFX_Steps_Ground",
           "MUS_Combat_Boss", "MUS_Combat_Quarry", "MUS_Combat_River", "MUS_Combat_Forest"}
EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("GDDSOUND " + str(msg))


def import_file(path, dest, name):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    return unreal.load_asset("%s/%s" % (dest, name))


for f in sorted(os.listdir(SRC)):
    name, ext = os.path.splitext(f)
    if ext.lower() not in (".mp3", ".wav", ".ogg"):
        continue
    wave = import_file(os.path.join(SRC, f), "/Game/GDD/Audio", name)
    wave.set_editor_property("looping", name in LOOPING)
    log("%s duration=%.2fs looping=%s saved=%s" % (name, wave.get_editor_property("duration"), name in LOOPING,
                                                  EAL.save_loaded_asset(wave, False)))

# R skill icon, same texture settings as the Q icon
q = unreal.load_asset("/Game/UI/HUD/T_HUD_Skill_Q")
tex = import_file(os.path.join(ROOT, "Tools", "Art", "T_HUD_Skill_R.png"), "/Game/UI/HUD", "T_HUD_Skill_R")
for prop in ("compression_settings", "mip_gen_settings", "lod_group", "srgb"):
    tex.set_editor_property(prop, q.get_editor_property(prop))
log("T_HUD_Skill_R saved=%s" % EAL.save_loaded_asset(tex, False))
