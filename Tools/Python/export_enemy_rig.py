import unreal
m = unreal.load_asset("/Game/Enemies/Characters/Level3_SwordShield/SK_Enemy_L3_SwordShield")
t = unreal.AssetExportTask()
t.set_editor_property("object", m)
t.set_editor_property("filename", unreal.Paths.project_saved_dir() + "RigTransfer/SK_Enemy_L3.fbx")
t.set_editor_property("automated", True)
t.set_editor_property("replace_identical", True)
t.set_editor_property("prompt", False)
o = unreal.FbxExportOption()
o.set_editor_property("export_morph_targets", False)
try:
    o.set_editor_property("bake_material_inputs", unreal.FbxMaterialBakeMode.DISABLED)
except Exception as e:
    unreal.log("RIGEXP bake opt %s" % e)
t.set_editor_property("options", o)
ok = unreal.Exporter.run_asset_export_task(t)
unreal.log("RIGEXP ok=%s" % ok)
unreal.SystemLibrary.quit_editor()
