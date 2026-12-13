"""
Lvl_RiverMill: entering the exit light (after the map is cleared) plays the Level 2 cinematic
(Content/Movies/Level2Cinematic.mp4, with fades) before the next map. Sets the Level Director's ExitMovie. Safe to re-run.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal

unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/River/Lvl_RiverMill")
world = unreal.EditorLevelLibrary.get_editor_world()
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.GDDLevelDirector):
    a.set_editor_property("exit_movie", "Level2Cinematic.mp4")
    unreal.log("GDDRIVER %s next=%s exit_movie=%s" % (a.get_actor_label(), a.get_editor_property("next_level_name"), a.get_editor_property("exit_movie")))
unreal.log("GDDRIVER saved=%s" % unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, False))
