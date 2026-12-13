"""
M_HUD_SwordExp (trust bar) -> white fire fill effect.
The same parameter names are kept (Base, ExpPct, Flash, PulseTime, VTop, VTip) -> WBP_PlayerHUD works unchanged.
Original material is in git: git checkout d1a78de -- Content/UI/HUD/M_HUD_SwordExp.uasset
"""
import unreal
L = lambda s: unreal.log("SWFIRE " + str(s))
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary

PATH = "/Game/UI/HUD/M_HUD_SwordExp"

m = unreal.load_asset(PATH)
MEL.delete_all_material_expressions(m)
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

CODE = r"""
float2 uv = UV;
float4 b = BaseCol;
float m = saturate(Mask.Sample(MaskSampler, uv).g);
float o = 0.014;
float mm = (Mask.Sample(MaskSampler, uv + float2(o, 0)).g + Mask.Sample(MaskSampler, uv - float2(o, 0)).g
          + Mask.Sample(MaskSampler, uv + float2(0, o * 0.25)).g + Mask.Sample(MaskSampler, uv - float2(0, o * 0.25)).g) * 0.25;
float edge = saturate((m - mm) * 5.0);

float p = saturate(ExpPct);
float lineV = lerp(VTip, VTop, p);
float t = Time;

float n1 = sin(uv.x * 38.0 + t * 7.0) * 0.5 + 0.5;
float n2 = sin(uv.x * 71.0 - t * 11.0 + 1.7) * 0.5 + 0.5;
float2 cell = floor(float2(uv.x * 40.0, uv.y * 90.0 - t * 14.0));
float n3 = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);

float has = step(0.001, p);
float filled = step(lineV, uv.y) * step(uv.y, VTip + 0.02) * has;

float tongue = (0.012 + 0.03 * (n1 * 0.6 + n2 * 0.4) + 0.012 * n3);
float above = lineV - uv.y;
float fire = saturate(1.0 - above / tongue) * step(0.0, above) * has * step(p, 0.999);

float fillA = filled * m * (0.22 + 0.06 * sin(t * 3.0 + uv.y * 20.0));
float edgeGlow = filled * edge * (0.6 + 0.4 * n1);
float flames = fire * m * (0.55 + 0.45 * n2);

float full = step(0.999, p);
float rise = full * m * saturate(0.05 + 0.25 * sin(uv.y * 30.0 + t * 9.0 + uv.x * 12.0) + 0.15 * n3);
float fl = Flash * m * 0.8;

float w = saturate(fillA + edgeGlow * 1.1 + flames * 1.2 + rise + fl);
float3 white = float3(1.0, 0.98, 0.95);
float3 col = b.rgb + white * w * (0.9 + 0.9 * flames + 0.6 * edgeGlow + 0.5 * rise);
float a = saturate(max(b.a, w * 0.9));
return float4(col, a);
"""

def scalar(name, default, y):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -800, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", default)
    return e

custom = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property("code", CODE)
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
names = ["UV", "BaseCol", "Mask", "ExpPct", "VTop", "VTip", "Flash", "Time"]
ins = []
for n in names:
    ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); ins.append(ci)
custom.set_editor_property("inputs", ins)

uv = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -1100, -300)
base = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -800, -300)
base.set_editor_property("parameter_name", "Base")
base.set_editor_property("texture", unreal.load_asset("/Game/UI/HUD/T_HUD_SwordExp"))
base.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
MEL.connect_material_expressions(uv, "", base, "UVs")
mask = MEL.create_material_expression(m, unreal.MaterialExpressionTextureObject, -800, -100)
mask.set_editor_property("texture", unreal.load_asset("/Game/UI/HUD/T_HUD_SwordExp_Mask"))
mask.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
time = MEL.create_material_expression(m, unreal.MaterialExpressionTime, -800, 500)
pulse = scalar("PulseTime", 0.0, 650)  # for WBP compatibility (unused)

MEL.connect_material_expressions(uv, "", custom, "UV")
MEL.connect_material_expressions(base, "RGBA", custom, "BaseCol")
MEL.connect_material_expressions(mask, "", custom, "Mask")
MEL.connect_material_expressions(scalar("ExpPct", 0.0, 50), "", custom, "ExpPct")
MEL.connect_material_expressions(scalar("VTop", 0.28944867849349976, 150), "", custom, "VTop")
MEL.connect_material_expressions(scalar("VTip", 0.9201520681381226, 250), "", custom, "VTip")
MEL.connect_material_expressions(scalar("Flash", 0.0, 350), "", custom, "Flash")
MEL.connect_material_expressions(time, "", custom, "Time")

rgb = MEL.create_material_expression(m, unreal.MaterialExpressionComponentMask, -100, -50)
rgb.set_editor_property("r", True); rgb.set_editor_property("g", True); rgb.set_editor_property("b", True); rgb.set_editor_property("a", False)
alpha = MEL.create_material_expression(m, unreal.MaterialExpressionComponentMask, -100, 80)
alpha.set_editor_property("r", False); alpha.set_editor_property("g", False); alpha.set_editor_property("b", False); alpha.set_editor_property("a", True)
MEL.connect_material_expressions(custom, "", rgb, "")
MEL.connect_material_expressions(custom, "", alpha, "")
MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
MEL.recompile_material(m)
EAL.save_loaded_asset(m, False)
L("material rebuilt, expressions=%d" % MEL.get_num_material_expressions(m))
