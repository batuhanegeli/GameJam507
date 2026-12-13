# Imports Abi with the LEGACY FBX importer (same path as the enemies) using its OWN skeleton.
# Important: do not import onto SKEL_Enemy -- when the hierarchy doesn't match, UE REGENERATES the skeleton from Abi and breaks all enemies.
# Animations play via "compatible skeleton" mapping (added by setup_gdd.py).
import unreal
L = lambda s: unreal.log("ABILEG " + str(s))
EAL = unreal.EditorAssetLibrary
NAME = "SK_AbiEnemyRig5"
FBX = unreal.Paths.project_content_dir() + "Abi UE5/Abi_rigged.fbx"  # output of Tools/Blender/rig_transfer_abi.py: enemy bone axes + Abi bind pose
ui = unreal.FbxImportUI()
ui.set_editor_property("import_mesh", True)
ui.set_editor_property("import_as_skeletal", True)
ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
ui.set_editor_property("import_animations", False)
ui.set_editor_property("import_materials", False)
ui.set_editor_property("import_textures", False)
ui.set_editor_property("create_physics_asset", False)
ui.set_editor_property("automated_import_should_detect_type", False)
ui.set_editor_property("skeleton", unreal.load_asset("/Game/Enemies/Characters/SKEL_Enemy"))
d = ui.get_editor_property("skeletal_mesh_import_data")
d.set_editor_property("import_uniform_scale", 1.0)   # Abi_rigged 1.8 m -> 180 cm
d.set_editor_property("import_morph_targets", False)
d.set_editor_property("convert_scene", True)
d.set_editor_property("convert_scene_unit", True)
t = unreal.AssetImportTask()
t.set_editor_property("filename", FBX)
t.set_editor_property("destination_path", "/Game/Abi")
t.set_editor_property("destination_name", NAME)
t.set_editor_property("automated", True)
t.set_editor_property("replace_existing", False)
t.set_editor_property("save", True)
t.set_editor_property("factory", unreal.FbxFactory())
t.set_editor_property("options", ui)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
m = unreal.load_asset("/Game/Abi/" + NAME)
if m:
    sk = m.get_editor_property("skeleton")
    pz = unreal.AnimPoseExtensions.get_bone_pose(unreal.AnimPoseExtensions.get_reference_pose(sk), "pelvis", unreal.AnimPoseSpaces.WORLD).translation.z
    L("importdata=%s height=%.1f skeleton=%s pelvis_z=%.1f" % (m.get_editor_property("asset_import_data").get_class().get_name(), m.get_bounds().box_extent.z * 2, sk.get_path_name(), pz))
    mat = unreal.load_asset("/Game/Abi/M_Abi")
    mats = m.get_editor_property("materials")
    for i in range(len(mats)):
        sm = mats[i]; sm.set_editor_property("material_interface", mat); mats[i] = sm
    m.set_editor_property("materials", mats)
    EAL.save_loaded_asset(m, False)
EAL.save_directory("/Game/Abi/", only_if_is_dirty=False, recursive=True)
