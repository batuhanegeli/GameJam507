"""
Gives the Tripo villagers their textures (Tools/Art/Villagers/T_Villager_A/B.jpg = the jpgs from the
tripo_convert_*.fbm folders: 213f... -> Villager_A (cat), 0717... -> Villager_B). Creates M_Villager
(BaseColor texture parameter) and MI_Villager_A/B, and assigns them to SK_Villager_A/B. Safe to re-run.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(ROOT, "Tools", "Art", "Villagers")
DEST = "/Game/GDD/Villagers"
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary


def log(m):
    unreal.log("GDDTEX " + str(m))


def import_tex(name):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", os.path.join(SRC, name + ".jpg"))
    t.set_editor_property("destination_path", DEST)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    AT.import_asset_tasks([t])
    return unreal.load_asset("%s/%s" % (DEST, name))


# Master material: BaseColor from a texture parameter, matte
mpath = DEST + "/M_Villager"
mat = unreal.load_asset(mpath) if EAL.does_asset_exist(mpath) else AT.create_asset("M_Villager", DEST, unreal.Material, unreal.MaterialFactoryNew())
MEL.delete_all_material_expressions(mat)
tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -400, 0)
tex.set_editor_property("parameter_name", "BaseColor")
tex.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
MEL.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 250)
rough.set_editor_property("r", 0.85)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mat.set_editor_property("used_with_skeletal_mesh", True)
MEL.recompile_material(mat)
EAL.save_loaded_asset(mat, False)

for name in ("A", "B"):
    t = import_tex("T_Villager_" + name)
    ipath = "%s/MI_Villager_%s" % (DEST, name)
    mi = unreal.load_asset(ipath) if EAL.does_asset_exist(ipath) else AT.create_asset("MI_Villager_" + name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, mat)
    MEL.set_material_instance_texture_parameter_value(mi, "BaseColor", t)
    EAL.save_loaded_asset(mi, False)
    mesh = unreal.load_asset("%s/SK_Villager_%s" % (DEST, name))
    mats = []
    for m in mesh.get_editor_property("materials"):  # rebuild the slots (editing the returned structs only changes copies)
        mats.append(unreal.SkeletalMaterial(material_interface=mi, material_slot_name=m.get_editor_property("material_slot_name"),
                                            uv_channel_data=m.get_editor_property("uv_channel_data")))
    mesh.modify()
    mesh.set_editor_property("materials", mats)
    log("  now: %s" % [x.get_editor_property("material_interface").get_name() for x in mesh.get_editor_property("materials")])
    log("SK_Villager_%s: %d slot(s) -> %s, texture %dx%d, saved=%s" % (name, len(mats), mi.get_name(), t.blueprint_get_size_x(), t.blueprint_get_size_y(), EAL.save_loaded_asset(mesh, False)))
