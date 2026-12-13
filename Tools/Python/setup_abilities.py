"""
Ability rules: stamina bar, unlock order, ultimate (safe to re-run).
 1. BP_Sword: removes the red debug sphere drawn by Q, and asks UGDDAbilityLibrary before Q / E / R run
    (TryUseQ / TryUseE / TryUseUltimate: unlock + stamina 30/50/80 + ultimate cooldown).
 2. M_HUD_Bars: the bar under the health bar is drawn yellow (it shows stamina now).
 3. Lvl_Quarry's Level Director unlocks R (Forest -> Q and RiverMill -> E are already set).
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal
from editor_toolset.toolsets.blueprint import BlueprintTools as BT

IN = unreal.EdGraphPinDirection.EGPD_INPUT
OUT = unreal.EdGraphPinDirection.EGPD_OUTPUT
EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("GDDABIL " + str(msg))


def pins(node, direction):
    return [p for p in node.list_all_pins() if p.get_pin_direction() == direction]


def pin(node, name, direction):
    return next((p for p in pins(node, direction) if str(p.get_pin_name()) == name), None)


def type_id(node):
    return BT.get_node_infos([node])[0].type_id


def find(graph, tid):
    return [n for n in BT.find_nodes(graph) if type_id(n) == tid]


def next_node(node, out_pin):
    p = pin(node, out_pin, OUT)
    links = list(p.list_connected_pins()) if p else []
    return links[0].get_owning_node() if links else None


def gate(graph, branch, func_type):
    """branch.then -> func -> Branch(func result) -> (what branch.then used to run)."""
    if find(graph, func_type):
        log("  %s already present" % func_type)
        return
    then = pin(branch, "then", OUT)
    targets = list(then.list_connected_pins())
    pos = branch.get_node_pos()
    call = BT.create_node(graph, func_type, unreal.IntPoint(pos.x + 60, pos.y + 260))
    check = BT.create_node(graph, "Utilities|FlowControl|Branch", unreal.IntPoint(pos.x + 380, pos.y + 260))
    for t in targets:
        then.break_single_pin_link(t)
    assert then.try_create_connection(pin(call, "execute", IN))
    assert pin(call, "then", OUT).try_create_connection(pin(check, "execute", IN))
    assert pin(call, "ReturnValue", OUT).try_create_connection(pin(check, "Condition", IN))
    for t in targets:
        assert pin(check, "then", OUT).try_create_connection(t)
    log("  gate %s after %s" % (func_type, branch.get_name()))


# ------------------------------------------------------------------ 1. BP_Sword
sword = unreal.load_asset("/Game/Nurettin/Sword/BP_Sword")
eg = BT.get_graph(sword, "EventGraph")

for dbg in find(eg, "Rendering|Debug|DrawDebugSphere"):
    sources = list(pin(dbg, "execute", IN).list_connected_pins())
    targets = list(pin(dbg, "then", OUT).list_connected_pins())
    BT.delete_node(dbg)
    for s in sources:
        for t in targets:
            assert s.try_create_connection(t)
    log("  removed DrawDebugSphere (Q red sphere)")

for key, func in (("Q", "GDD|Abilities|TryUseQ"), ("E", "GDD|Abilities|TryUseE")):
    key_node = find(eg, "Input|KeyboardEvents|" + key)[0]
    branch = next_node(key_node, "Pressed")
    assert branch and type_id(branch) == "Utilities|FlowControl|Branch", "unexpected %s chain" % key
    gate(eg, branch, func)

ult = BT.get_graph(sword, "StartUlt")
entry = find(ult, "|StartUlt")[0]
branch = next_node(entry, "then")
assert branch and type_id(branch) == "Utilities|FlowControl|Branch", "unexpected StartUlt chain"
gate(ult, branch, "GDD|Abilities|TryUseUltimate")

BT.compile_blueprint(sword)
log("BP_Sword saved=%s" % EAL.save_loaded_asset(sword, False))

# ------------------------------------------------------------------ 2. yellow stamina bar
OLD = "col += SoulFull * Mask.b"
NEW = ("float soFill = Mask.b * (1.0 - soDep);\n"
       "float lum = dot(b, float3(0.3, 0.59, 0.11));\n"
       "col = lerp(col, float3(1.0, 0.8, 0.15) * (0.45 + 1.1 * lum), soFill);\n"
       "col += SoulFull * Mask.b")
mat = unreal.load_asset("/Game/UI/HUD/M_HUD_Bars")
for e in unreal.MaterialEditingLibrary.get_material_expressions(mat):
    if e.get_class().get_name() == "MaterialExpressionCustom":
        code = e.get_editor_property("code")
        if "soFill" in code:
            log("  stamina color already applied")
        elif OLD in code:
            e.set_editor_property("code", code.replace(OLD, NEW, 1))
            unreal.MaterialEditingLibrary.recompile_material(mat)
            log("M_HUD_Bars yellow bar, saved=%s" % EAL.save_loaded_asset(mat, False))

# ------------------------------------------------------------------ 3. R unlock after the Quarry
world = unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/Quarry/Lvl_Quarry")
for d in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.GDDLevelDirector):
    d.set_editor_property("skill_to_unlock", unreal.GDDSkill.R_ULTIMATE)
    log("Quarry director unlocks %s" % d.get_editor_property("skill_to_unlock"))
log("Quarry saved=%s" % unreal.EditorLoadingAndSavingUtils.save_map(world, "/Game/Maps/Quarry/Lvl_Quarry"))
