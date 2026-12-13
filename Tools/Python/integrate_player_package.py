"""
Fits the Oyuncu_Paketi player (Nurettin/Sword/BP_Sword, BP_ThirdPersonCharacter) to this project (safe to re-run).

The package's BP_Sword paints the Q/E cooldown straight into its own HUD's material (HudRef -> MID_Q,
WBP_PlayerHUD.SetMID). This project's WBP_PlayerHUD is newer and its cooldowns are driven from C++
(UGDDPlayerHUDBridge -> QRemaining/ERemaining), so those nodes are bypassed: the exec flow is reconnected
around them and the now unused getters are removed. Everything else in BP_Sword is left as shipped.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal
from editor_toolset.toolsets.blueprint import BlueprintTools as BT

IN = unreal.EdGraphPinDirection.EGPD_INPUT
OUT = unreal.EdGraphPinDirection.EGPD_OUTPUT
HUD_GETTERS = ("|GetMID_Q", "|GetMID_E", "|GetHudRef")


def log(msg):
    unreal.log("GDDPKG " + str(msg))


def pins(node, direction):
    return [p for p in node.list_all_pins() if p.get_pin_direction() == direction]


def pin(node, name, direction):
    return next((p for p in pins(node, direction) if str(p.get_pin_name()) == name), None)


def type_id(node):
    return BT.get_node_infos([node])[0].type_id


def feeds_from(node, getter_types):
    """True if any data input of node comes from one of the given getter node types."""
    for p in pins(node, IN):
        for c in p.list_connected_pins():
            if type_id(c.get_owning_node()) in getter_types:
                return True
    return False


def upstream(node, acc):
    """Collects the pure (no exec) nodes feeding this node's data inputs."""
    for p in pins(node, IN):
        for c in p.list_connected_pins():
            n = c.get_owning_node()
            if n.get_name() not in acc and not (pin(n, "execute", IN) or pin(n, "then", OUT)):
                acc[n.get_name()] = n
                upstream(n, acc)
    return acc


def bypass(node, candidates):
    upstream(node, candidates)
    ex, then = pin(node, "execute", IN), pin(node, "then", OUT)
    sources = list(ex.list_connected_pins()) if ex else []
    targets = list(then.list_connected_pins()) if then else []
    name = node.get_name()
    BT.delete_node(node)
    for s in sources:
        for t in targets:
            assert s.try_create_connection(t), "reconnect failed"
    log("  bypassed %s (%d->%d)" % (name, len(sources), len(targets)))


def remove_orphans(candidates):
    """Deletes the collected feeder nodes once nothing uses their outputs any more."""
    changed = True
    while changed:
        changed = False
        for key, n in list(candidates.items()):
            if not any(p.list_connected_pins() for p in pins(n, OUT)):
                log("  removed unused %s [%s]" % (key, type_id(n)))
                del candidates[key]
                BT.delete_node(n)
                changed = True


sword = unreal.load_asset("/Game/Nurettin/Sword/BP_Sword")
for graph in BT.list_graphs(sword):
    candidates = {}
    for n in BT.find_nodes(graph):
        t = type_id(n)
        if t == "|SetMID" or (t.endswith("SetScalarParameterValue") and feeds_from(n, HUD_GETTERS)):
            bypass(n, candidates)
    remove_orphans(candidates)

char = unreal.load_asset("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter")
for bp in (char, sword):
    try:
        BT.compile_blueprint(bp, warnings_as_errors=False)
        log("compiled %s" % bp.get_name())
    except Exception as e:
        log("COMPILE ERROR %s: %s" % (bp.get_name(), e))
    log("saved %s = %s" % (bp.get_name(), unreal.EditorAssetLibrary.save_loaded_asset(bp, False)))

cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(sword))
for v in ("LightAttackDamage", "HeavyAttackDamage", "AreaAttackDamage", "AreaAttackRadius", "AreaAttackCooldown",
          "MagicAttackCooldown", "DarkEnchantmentDuration", "AreaAttackUnlocked", "MagicAttackUnlocked", "HandSocketName"):
    try:
        log("sword %s = %s" % (v, cdo.get_editor_property(v)))
    except Exception as e:
        log("sword %s ? %s" % (v, e))
