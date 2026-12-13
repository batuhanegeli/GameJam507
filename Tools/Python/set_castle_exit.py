"""
Puts Lvl_Castle's exit light (shown after Abi dies, leads back to the main menu) on the throne dais,
in front of the seat (throne = SM_border_619..623 at the end of the hall). Safe to re-run.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal

MAP = "/Game/Maps/Castle/Lvl_Castle"
EXIT = unreal.Vector(0.0, 19420.0, 1900.0)  # on the dais (top ~1882), 340 cm in front of the seat

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.EditorLevelLibrary.get_editor_world()
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.GDDLevelDirector):
    a.set_editor_property("exit_location", EXIT)
    unreal.log("GDDEXIT %s exit_location=%s next=%s" % (a.get_actor_label(), a.get_editor_property("exit_location"), a.get_editor_property("next_level_name")))
unreal.log("GDDEXIT saved=%s" % unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, False))
