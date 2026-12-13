"""
Places the Tripo villagers (AGDDVillager, meshes in /Game/GDD/Villagers) at house doors in Lvl_StylizedVillage,
along the path from the PlayerStart to the sword. Removes earlier GDD_Villager_* actors first (safe to re-run).
SK_Villager_B = small monkey-like character sitting on the ground (faces +Y in the model),
SK_Villager_A = cat (faces -X, scaled to ~45 cm).
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import math
import unreal

MAP = "/Game/Maps/Village/Lvl_StylizedVillage"
FOLDER = "GDD/Villagers"
KINDS = {
    "B": dict(mesh="/Game/GDD/Villagers/SK_Villager_B", yaw_offset=-90.0, head="Head", chest="Spine02", scale=1.0),
    "A": dict(mesh="/Game/GDD/Villagers/SK_Villager_A", yaw_offset=180.0, head="Head_0", chest="Spine_3", scale=0.55),
}
# (door actor label, kind, sideways offset along the wall from the door centre, distance out from the wall, extra yaw)
SPOTS = [
    ("SM_wall_door_14", "B", -130.0, 60.0, 15.0),
    ("SM_wall_door_4", "B", 130.0, 60.0, -20.0),
    ("SM_wall_door_10", "B", -130.0, 60.0, 10.0),
    ("SM_wall_door_12", "B", -130.0, 60.0, 15.0),
    ("SM_wall_door_23", "A", 120.0, 140.0, 35.0),
    ("SM_wall_door_17", "A", -120.0, 150.0, -30.0),
]


def log(m):
    unreal.log("GDDPLACE " + str(m))


def rot2d(v, yaw):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return unreal.Vector(v.x * c - v.y * s, v.x * s + v.y * c, v.z)


unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.EditorLevelLibrary.get_editor_world()
actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
for a in actors:
    if a.get_actor_label().startswith("GDD_Villager_"):
        a.destroy_actor()
by_label = {a.get_actor_label(): a for a in actors if isinstance(a, unreal.StaticMeshActor)}
roofs = [a.get_actor_bounds(False)[0] for a in actors
         if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh
         and a.static_mesh_component.static_mesh.get_name().startswith("SM_roof")]

cams = []
for i, (label, kind, side, out, extra_yaw) in enumerate(SPOTS):
    door = by_label[label]
    yaw = door.get_actor_rotation().yaw
    base = door.get_actor_location()
    centre = base + rot2d(unreal.Vector(200, 0, 0), yaw)
    along = rot2d(unreal.Vector(1, 0, 0), yaw)
    normal = rot2d(unreal.Vector(0, 1, 0), yaw)
    house = min(roofs, key=lambda r: (unreal.Vector(r.x, r.y, 0) - unreal.Vector(centre.x, centre.y, 0)).length())
    if (unreal.Vector(house.x - centre.x, house.y - centre.y, 0)).dot(normal) > 0:
        normal = normal * -1.0
    spot = centre + along * side + normal * out
    hit = unreal.SystemLibrary.line_trace_single(world, spot + unreal.Vector(0, 0, 150), spot - unreal.Vector(0, 0, 600),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    ground = hit.to_tuple()[4] if hit else spot
    face_yaw = math.degrees(math.atan2(normal.y, normal.x)) + extra_yaw
    k = KINDS[kind]
    v = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.GDDVillager, ground, unreal.Rotator(0, 0, face_yaw))
    v.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=face_yaw), False)
    v.set_editor_property("mesh", unreal.load_asset(k["mesh"]))
    v.set_editor_property("mesh_yaw_offset", k["yaw_offset"])
    v.set_editor_property("head_bone", k["head"])
    v.set_editor_property("chest_bone", k["chest"])
    v.set_actor_scale3d(unreal.Vector(k["scale"], k["scale"], k["scale"]))
    half = max(unreal.load_asset(k["mesh"]).get_bounds().box_extent.z, 20.0) * k["scale"]
    v.set_actor_location(ground + unreal.Vector(0, 0, half + 1), False, False)
    v.set_actor_label("GDD_Villager_%d_%s" % (i + 1, kind))
    v.set_folder_path(FOLDER)
    cam = ground + normal * 380 + along * (side * 0.6) + unreal.Vector(0, 0, 150)
    d = ground + unreal.Vector(0, 0, 55) - cam
    pitch = math.degrees(math.atan2(d.z, math.hypot(d.x, d.y)))
    cyaw = math.degrees(math.atan2(d.y, d.x))
    cams.append("%.0f,%.0f,%.0f,%.1f,%.1f" % (cam.x, cam.y, cam.z, pitch, cyaw))
    log("%s at %s door=%s ground=%.0f,%.0f,%.0f yaw=%.0f" % (v.get_actor_label(), kind, label, ground.x, ground.y, ground.z, face_yaw))
log("CAMS " + ";".join(cams))
log("saved=%s" % unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, False))
