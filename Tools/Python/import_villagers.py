"""
Imports the two Tripo villager characters (Tools/Art/Villagers/Villager_A/B.fbx, from Downloads 2026-12-13)
as skeletal meshes with their own skeletons into /Game/GDD/Villagers. Safe to re-run.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(ROOT, "Tools", "Art", "Villagers")
DEST = "/Game/GDD/Villagers"
EAL = unreal.EditorAssetLibrary


def log(m):
    unreal.log("GDDVILL " + str(m))


for name in ("Villager_A", "Villager_B"):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("create_physics_asset", False)
    ui.set_editor_property("automated_import_should_detect_type", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    d = ui.get_editor_property("skeletal_mesh_import_data")
    d.set_editor_property("import_morph_targets", False)
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", os.path.join(SRC, name + ".fbx"))
    t.set_editor_property("destination_path", DEST)
    t.set_editor_property("destination_name", "SK_" + name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    t.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    m = unreal.load_asset("%s/SK_%s" % (DEST, name))
    if not m:
        log("%s FAILED" % name)
        continue
    sk = m.get_editor_property("skeleton")
    b = m.get_bounds()
    log("%s skeleton=%s bounds origin=%s extent=%s" % (name, sk.get_path_name(), b.origin, b.box_extent))
    ref = unreal.AnimPoseExtensions.get_reference_pose(sk)
    for bn in unreal.AnimPoseExtensions.get_bone_names(ref):
        w = unreal.AnimPoseExtensions.get_bone_pose(ref, bn, unreal.AnimPoseSpaces.WORLD)
        l = unreal.AnimPoseExtensions.get_bone_pose(ref, bn, unreal.AnimPoseSpaces.LOCAL)
        log("  %s bone %s parent=%s world=(%.0f,%.0f,%.0f) localrot=%s" % (name, bn, unreal.AnimPoseExtensions.get_parent_bone_name(ref, bn) if hasattr(unreal.AnimPoseExtensions, "get_parent_bone_name") else "?",
            w.translation.x, w.translation.y, w.translation.z, l.rotation.rotator()))
