"""
Sets the English on-screen texts of the GDD Level Director in each map (nothing else is touched).
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal

TEXTS = {
    # map: (start title, start subtitle, objective, cleared title, cleared subtitle)
    "/Game/Maps/Village/Lvl_StylizedVillage": ("VILLAGE", "Find your sword", "Find the sword under the red light and pick it up with [F]", "", ""),
    "/Game/Maps/Forest/Lvl_ForestPath": ("DARK FOREST", "Wipe out the bandits in the forest", "Defeat the bandits", "FOREST CLEARED", "Go to the light!"),
    "/Game/Maps/River/Lvl_RiverMill": ("MILL ROAD", "Soldiers are waiting along the river", "Clear the mill road", "ROAD CLEARED", "Go to the light! It awaits you in front of the mill"),
    "/Game/Maps/Quarry/Lvl_Quarry": ("QUARRY", "Armored knights block your path", "Defeat the knights", "QUARRY CLEARED", "Go to the light... Abi is waiting for you"),
    "/Game/Maps/Castle/Lvl_Castle": ("CASTLE", "Abi is waiting for you...", "Enter the hall and face Abi", "ABI DEFEATED", "Congratulations, you beat the game!"),
}
PROPS = ("start_title", "start_subtitle", "objective_text", "clear_title", "clear_subtitle")

for path, texts in TEXTS.items():
    world = unreal.EditorLoadingAndSavingUtils.load_map(path)
    n = 0
    for d in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.GDDLevelDirector):
        for prop, value in zip(PROPS, texts):
            d.set_editor_property(prop, value)
        d.set_editor_property("start_message", "")
        d.set_editor_property("cleared_message", "")
        n += 1
    ok = unreal.EditorLoadingAndSavingUtils.save_map(world, path) if n else False
    unreal.log("GDDTEXTS %s directors=%d saved=%s" % (path, n, ok))
