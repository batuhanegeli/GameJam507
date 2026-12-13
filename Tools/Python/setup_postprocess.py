"""
Clearer look for every game map (safe to re-run):
 - a "GDD_PostProcess" volume (unbound, priority 10) on top of each map's own post process volume:
   no depth of field blur, no motion blur / chromatic aberration / film grain, softer bloom & vignette,
   lighter ambient occlusion and a bit more bounce light (softer shadows)
 - the sun is a little weaker, casts lighter shadows and its light-shaft glare is halved
 - the height fog is thinner and starts further away
 - the shadow tones of each map's colour grading are brightened (lift), keeping the map's tint
Sharpening is the r.Tonemapper.Sharpen CVar in Config/DefaultEngine.ini.
To undo the post process part, delete the GDD_PostProcess actor in a map.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal

# map: (sun intensity, fog density, fog start distance, volumetric fog extinction, shadow lift)
MAPS = {
    "/Game/Maps/Village/Lvl_StylizedVillage": (7.0, 0.03, 2500.0, 0.8, 1.3),
    "/Game/Maps/Forest/Lvl_ForestPath": (7.0, 0.03, 2500.0, 0.9, 1.3),
    "/Game/Maps/River/Lvl_RiverMill": (7.0, 0.03, 2500.0, 0.8, 1.3),
    "/Game/Maps/Quarry/Lvl_Quarry": (7.0, 0.03, 2500.0, 0.8, 1.3),
    "/Game/Maps/Castle/Lvl_Castle": (6.6, 0.0027, 3500.0, 0.8, 1.45),
}
SHADOW_AMOUNT = 0.75
SHAFT_BLOOM_SCALE = 0.08

PP = {
    "depth_of_field_focal_distance": 0.0,  # 0 = depth of field off
    "motion_blur_amount": 0.0,
    "scene_fringe_intensity": 0.0,          # chromatic aberration
    "film_grain_intensity": 0.0,
    "vignette_intensity": 0.2,
    "bloom_intensity": 0.45,
    "ambient_occlusion_intensity": 0.3,
    "indirect_lighting_intensity": 1.4,
}


def log(msg):
    unreal.log("GDDPOST " + str(msg))


def comp(actor, cls):
    return actor.get_component_by_class(cls)


for path, (sun, fog_density, fog_start, vol_ext, lift) in MAPS.items():
    world = unreal.EditorLoadingAndSavingUtils.load_map(path)
    log("== " + path)

    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DirectionalLight):
        c = comp(a, unreal.DirectionalLightComponent)
        log("  sun %s: intensity %.2f -> %.2f, shadow %.2f -> %.2f" % (a.get_actor_label(), c.get_editor_property("intensity"), sun,
                                                                 c.get_editor_property("shadow_amount"), SHADOW_AMOUNT))
        c.set_editor_property("intensity", sun)
        c.set_editor_property("shadow_amount", SHADOW_AMOUNT)
        c.set_editor_property("bloom_scale", SHAFT_BLOOM_SCALE)

    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.ExponentialHeightFog):
        c = comp(a, unreal.ExponentialHeightFogComponent)
        log("  fog %s: density %.4f -> %.4f, start %.0f -> %.0f" % (a.get_actor_label(), c.get_editor_property("fog_density"), fog_density,
                                                              c.get_editor_property("start_distance"), fog_start))
        c.set_editor_property("fog_density", fog_density)
        c.set_editor_property("start_distance", fog_start)
        c.set_editor_property("volumetric_fog_extinction_scale", vol_ext)

    volumes = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume)
    ppv = next((a for a in volumes if a.get_actor_label() == "GDD_PostProcess"), None)
    # Softer shadows: brighten the shadow tones of the map's own grading (keeps its tint)
    base = next((a for a in volumes if a.get_actor_label() != "GDD_PostProcess" and a.get_editor_property("unbound")), None)
    shadow_gain = unreal.Vector4(1.0, 1.0, 1.0, 1.0)
    if base and base.get_editor_property("settings").get_editor_property("override_color_gain_shadows"):
        shadow_gain = base.get_editor_property("settings").get_editor_property("color_gain_shadows")
    lifted = unreal.Vector4(shadow_gain.x * lift, shadow_gain.y * lift, shadow_gain.z * lift, shadow_gain.w)
    if not ppv:
        ppv = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
        ppv.set_actor_label("GDD_PostProcess")
        log("  added GDD_PostProcess")
    ppv.set_editor_property("unbound", True)
    ppv.set_editor_property("priority", 10.0)
    ppv.set_editor_property("blend_weight", 1.0)
    ppv.set_editor_property("enabled", True)
    settings = ppv.get_editor_property("settings")
    for name, value in PP.items():
        settings.set_editor_property("override_" + name, True)
        settings.set_editor_property(name, value)
    settings.set_editor_property("override_color_gain_shadows", True)
    settings.set_editor_property("color_gain_shadows", lifted)
    ppv.set_editor_property("settings", settings)
    log("  shadow gain %s -> %s" % ((round(shadow_gain.x, 2), round(shadow_gain.y, 2), round(shadow_gain.z, 2)),
                                     (round(lifted.x, 2), round(lifted.y, 2), round(lifted.z, 2))))

    log("  saved=%s" % unreal.EditorLoadingAndSavingUtils.save_map(world, path))
