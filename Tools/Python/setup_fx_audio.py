"""
GDD effect materials and sounds.
- /Game/GDD/FX/M_GDD_FXRing : flat ground ring / warning circle / sword trail (on a Plane)
- /Game/GDD/FX/M_GDD_FXGlow : volume glow, bright center with soft edges (sphere / cylinder)
- /Game/GDD/Audio/SFX_*     : sounds synthesized by Tools/Audio/gen_sfx.py
"""
import unreal, os

L = lambda s: unreal.log("GDDFXSETUP " + str(s))
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary

RING_CODE = r"""
float2 d = UV - 0.5;
float r = length(d) * 2.0;
float ang = abs(atan2(d.y, d.x));
float arcMask = (Arc >= 6.28) ? 1.0 : saturate((Arc * 0.5 - ang) * 6.0 + 0.5) * saturate(1.0 - ang / max(Arc * 0.5, 0.01) * 0.6);
float ring = saturate(1.0 - abs(r - Radius) / max(Width, 0.001));
ring = ring * ring;
float fill = Fill * saturate((Radius - r) * 20.0) * (0.3 + 0.7 * saturate(r / max(Radius, 0.01)));
float edge = saturate((1.0 - r) * 30.0);
return Color * Intensity * (ring + fill * 0.55) * arcMask * edge;
"""

GLOW_CODE = r"""
float f = saturate(abs(dot(normalize(N), normalize(V))));
float core = pow(f, Sharpness);
return Color * Intensity * core;
"""

def make_material(name, code, inputs, defaults):
    path = "/Game/GDD/FX/" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    mat = AT.create_asset(name, "/Game/GDD/FX", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    except Exception:
        pass
    custom = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", code)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    cins = []
    for nm, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        cins.append(ci)
    custom.set_editor_property("inputs", cins)
    y = -400
    for nm, kind in inputs:
        if kind == "uv":
            e = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, y)
        elif kind == "normal":
            e = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -700, y)
        elif kind == "camera":
            e = MEL.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -700, y)
        elif kind == "vector":
            e = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -700, y)
            e.set_editor_property("parameter_name", nm)
            c = defaults.get(nm, (1, 0.5, 0.1))
            e.set_editor_property("default_value", unreal.LinearColor(c[0], c[1], c[2], 1))
        else:
            e = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, y)
            e.set_editor_property("parameter_name", nm)
            e.set_editor_property("default_value", defaults.get(nm, 1.0))
        MEL.connect_material_expressions(e, "", custom, nm)
        y += 120
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)
    L("material %s ok" % path)

make_material("M_GDD_FXRing", RING_CODE,
              [("UV", "uv"), ("Color", "vector"), ("Intensity", "s"), ("Radius", "s"), ("Width", "s"), ("Fill", "s"), ("Arc", "s")],
              {"Intensity": 5.0, "Radius": 0.9, "Width": 0.08, "Fill": 0.0, "Arc": 6.3})
make_material("M_GDD_FXGlow", GLOW_CODE,
              [("N", "normal"), ("V", "camera"), ("Color", "vector"), ("Intensity", "s"), ("Sharpness", "s")],
              {"Intensity": 4.0, "Sharpness": 1.5})

# --- Sounds
wav_dir = unreal.Paths.project_dir() + "Tools/Audio/wav/"
files = sorted(f for f in os.listdir(wav_dir) if f.lower().endswith(".wav"))
tasks = []
for f in files:
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", wav_dir + f)
    t.set_editor_property("destination_path", "/Game/GDD/Audio")
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    tasks.append(t)
AT.import_asset_tasks(tasks)
for f in files:
    name = os.path.splitext(f)[0]
    sw = unreal.load_asset("/Game/GDD/Audio/" + name)
    if not sw:
        L("SOUND MISSING " + name)
        continue
    if name in ("SFX_PortalHum", "SFX_BossTheme"):
        sw.set_editor_property("looping", True)
        EAL.save_loaded_asset(sw, False)
    L("sound %s %.2fs" % (name, sw.get_editor_property("duration")))
L("DONE")
