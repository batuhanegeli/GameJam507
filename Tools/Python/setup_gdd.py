"""
GDD setup script (safe to re-run).
- Reparents enemy BPs to AGDDEnemyCharacter, assigns mesh/weapons/animations/stats.
- Imports the Abi (boss) FBX, creates BP_Abi.
- Places enemies and the Level Director in the Forest / RiverMill / Quarry / Castle maps.
Run: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import unreal, math

LOG = []
def log(msg):
    LOG.append(str(msg))
    unreal.log("GDDSETUP " + str(msg))

EAL = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary
V = unreal.Vector

ANIM = "/Game/Enemies/Animations/"
def anim(name):
    a = unreal.load_asset(ANIM + name)
    if not a:
        log("ANIM MISSING " + name)
    return a

SKEL_ENEMY = unreal.load_asset("/Game/Enemies/Characters/SKEL_Enemy")
SKEL_PLAYER = unreal.load_asset("/Game/Nurettin/PlayerCharacter/SK_Player_Skeleton")
JOG = unreal.load_asset("/Game/Nurettin/PlayerCharacter/Animations/MF_Unarmed_Jog_Fwd")

# ------------------------------------------------------------------ 1) Compatible skeletons (for the run animation)
def add_compat(skel, other):
    try:
        lst = list(skel.get_editor_property("compatible_skeletons"))
        paths = [str(s) for s in lst]
        if other.get_path_name() not in " ".join(paths):
            lst.append(other)
            skel.set_editor_property("compatible_skeletons", lst)
            EAL.save_loaded_asset(skel, False)
        log("compat ok %s <- %s" % (skel.get_name(), other.get_name()))
        return True
    except Exception as e:
        log("compat FAIL %s %s" % (skel.get_name(), e))
        return False

MOVE_ANIM = JOG if (SKEL_ENEMY and SKEL_PLAYER and JOG and add_compat(SKEL_ENEMY, SKEL_PLAYER)) else None

# ------------------------------------------------------------------ 2) Weapon offsets (relative to the hand bone)
def norm(v):
    l = math.sqrt(v.x*v.x + v.y*v.y + v.z*v.z) or 1.0
    return V(v.x/l, v.y/l, v.z/l)
def sub(a, b): return V(a.x-b.x, a.y-b.y, a.z-b.z)
def add(a, b): return V(a.x+b.x, a.y+b.y, a.z+b.z)
def mul(a, s): return V(a.x*s, a.y*s, a.z*s)
def dot(a, b): return a.x*b.x + a.y*b.y + a.z*b.z
def cross(a, b): return V(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x)

def bone_cs(pose, name):
    return unreal.AnimPoseExtensions.get_bone_pose(pose, name, unreal.AnimPoseSpaces.WORLD)

def hand_frame(skeleton, side):
    """Hand bone transform + finger direction F + fist axis D (pinky->index) + back of hand N."""
    pose = unreal.AnimPoseExtensions.get_reference_pose(skeleton)
    H = bone_cs(pose, "hand_" + side)
    mid = bone_cs(pose, "middle_01_" + side).translation
    idx = bone_cs(pose, "index_01_" + side).translation
    pky = bone_cs(pose, "pinky_01_" + side).translation
    F = norm(sub(mid, H.translation))
    D = sub(idx, pky)
    D = norm(sub(D, mul(F, dot(D, F))))
    N = norm(cross(F, D))
    if N.z < 0:  # in T-pose the back of the hand faces up
        N = mul(N, -1.0)
    grip = add(H.translation, mul(sub(mid, H.translation), 0.55))
    return H, F, D, N, grip

def relative_to_hand(H, world_rot, world_loc, scale=1.0):
    W = unreal.Transform(world_loc, world_rot, V(scale, scale, scale))
    return unreal.MathLibrary.make_relative_transform(W, H)

def blade_offset(skeleton, side, grip_z, tip_down=True, scale=1.0):
    H, F, D, N, grip = hand_frame(skeleton, side)
    # mesh Z axis: on the sword the tip is at z=0 (down) -> mesh +Z = -D ; on the spear the tip points up -> mesh +Z = D
    z_axis = mul(D, -1.0) if tip_down else D
    rot = unreal.MathLibrary.make_rot_from_zx(z_axis, F)
    loc = sub(grip, rot.quaternion().rotate_vector(V(0, 0, grip_z * scale)))
    return relative_to_hand(H, rot, loc, scale)

def shield_front_sign(mesh):
    try:
        verts = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, 0)[0]
        ys = [v.y for v in verts if abs(v.x) < 6 and 25 < v.z < 55]
        m = sum(ys) / max(len(ys), 1)
        return 1.0 if m >= 0 else -1.0
    except Exception as e:
        log("shield sign err %s" % e)
        return 1.0

def shield_offset(skeleton, mesh, scale=1.0):
    H, F, D, N, grip = hand_frame(skeleton, "l")
    s = shield_front_sign(mesh)
    rot = unreal.MathLibrary.make_rot_from_yz(mul(N, s), D)
    center = add(H.translation, mul(N, 6.0))
    loc = sub(center, rot.quaternion().rotate_vector(V(0, 0, 40.0 * scale)))
    return relative_to_hand(H, rot, loc, scale)

SM_SWORD_L2 = unreal.load_asset("/Game/Enemies/Weapons/Sword_L2/SM_Sword_L2")
SM_SWORD_L3 = unreal.load_asset("/Game/Enemies/Weapons/Sword_L3/SM_Sword_L3")
SM_SPEAR = unreal.load_asset("/Game/Enemies/Weapons/Spear/SM_Spear")
SM_SHIELD_L3 = unreal.load_asset("/Game/Enemies/Weapons/Shield_L3/SM_Shield_L3")

# The desired weapon pose is defined in the character's IDLE pose (mesh space: +Y forward, +Z up, +X side),
# then converted to a transform relative to the hand bone. So it looks right in idle and moves with the hand when attacking.
FWD = V(0, 1, 0); UP = V(0, 0, 1); SIDE = V(1, 0, 0)

def idle_hand(idle_anim, side):
    opts = unreal.AnimPoseEvaluationOptions()
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(idle_anim, 0.0, opts)
    H = bone_cs(pose, "hand_" + side)
    mid = bone_cs(pose, "middle_01_" + side).translation
    grip = add(H.translation, mul(sub(mid, H.translation), 0.55))
    return H, grip

def weapon_offset(idle_anim, side, blade_dir, tip_down, grip_z):
    H, grip = idle_hand(idle_anim, side)
    B = norm(blade_dir)
    z_axis = mul(B, -1.0) if tip_down else B
    width = norm(cross(B, SIDE))
    rot = unreal.MathLibrary.make_rot_from_zx(z_axis, width)
    loc = sub(grip, rot.quaternion().rotate_vector(V(0, 0, grip_z)))
    return relative_to_hand(H, rot, loc)

def shield_offset_idle(idle_anim, mesh):
    H, grip = idle_hand(idle_anim, "l")
    sgn = -shield_front_sign(mesh)  # screenshot check: the outer (decorated) face should face forward
    rot = unreal.MathLibrary.make_rot_from_yz(mul(FWD, sgn), UP)
    center = add(grip, mul(FWD, 10.0))
    loc = sub(center, rot.quaternion().rotate_vector(V(0, 0, 40.0)))
    return relative_to_hand(H, rot, loc)

SWORD_DIR = add(mul(FWD, 0.75), mul(UP, -0.66))   # forward-down (relaxed combat stance)
SPEAR_DIR = add(mul(FWD, 0.25), mul(UP, 0.97))    # almost vertical, tip up
_idle1 = unreal.load_asset(ANIM + "A_Enemy_L1_Sword_Idle_v2")
_idle2 = unreal.load_asset(ANIM + "A_Enemy_L2_SwordShield_Idle_v2")
_idleS = unreal.load_asset(ANIM + "A_Enemy_L1_Spear_Idle_v2")
_idle3 = unreal.load_asset(ANIM + "A_Enemy_L3_SwordShield_Idle_v2")
OFF_SWORD_L2 = weapon_offset(_idle1, "r", SWORD_DIR, True, 78.0)
OFF_SWORD_L2_V2 = weapon_offset(_idle2, "r", SWORD_DIR, True, 78.0)
OFF_SPEAR = weapon_offset(_idleS, "r", SPEAR_DIR, False, 75.0)
OFF_SWORD_L3 = weapon_offset(_idle3, "r", SWORD_DIR, True, 83.0)
OFF_SHIELD = shield_offset_idle(_idle3, SM_SHIELD_L3)
log("offsets sword=%s spear=%s shield=%s" % (OFF_SWORD_L2, OFF_SPEAR, OFF_SHIELD))

# ------------------------------------------------------------------ 3) Attack segments (from the 3-hit combo animation)
# Hit moments based on hand-speed analysis: ~0.96s, ~1.96s, ~2.97s (total 4.53s)
def seg(a, start, end, hits, rate=1.0, dmg=1.0, rng=1.0):
    s = unreal.GDDAttackSegment()
    s.set_editor_property("anim", a)
    s.set_editor_property("start_time", start)
    s.set_editor_property("end_time", end)
    s.set_editor_property("hit_times", hits)
    s.set_editor_property("play_rate", rate)
    s.set_editor_property("damage_multiplier", dmg)
    s.set_editor_property("range_multiplier", rng)
    return s

def swings(a, rate):
    return {
        "s1": seg(a, 0.50, 1.40, [0.96], rate),
        "s2": seg(a, 1.45, 2.40, [1.96], rate),
        "s3": seg(a, 2.45, 3.45, [2.97], rate, 1.2),
        "combo": seg(a, 0.50, 3.50, [0.96, 1.96, 2.97], rate, 0.8),
    }

# ------------------------------------------------------------------ 4) BP configuration
def set_mesh_component(cdo, skmesh, idle, scale=1.0):
    mc = cdo.get_editor_property("mesh")
    ok = False
    for fn in ("set_skeletal_mesh_asset", "set_skinned_asset_and_update", "set_skeletal_mesh"):
        if hasattr(mc, fn):
            try:
                getattr(mc, fn)(skmesh); ok = True; break
            except Exception as e:
                log("  %s err %s" % (fn, e))
    if not ok:
        mc.set_editor_property("skeletal_mesh_asset", skmesh)
    mc.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    mc.set_editor_property("anim_class", None)
    ad = mc.get_editor_property("animation_data")
    ad.set_editor_property("anim_to_play", idle)
    ad.set_editor_property("saved_looping", True)
    ad.set_editor_property("saved_playing", True)
    mc.set_editor_property("animation_data", ad)
    mc.set_editor_property("relative_location", V(0, 0, -90.0 * scale))
    r = unreal.Rotator()
    r.yaw = -90.0
    mc.set_editor_property("relative_rotation", r)
    mc.set_editor_property("relative_scale3d", V(scale, scale, scale))
    mc.set_editor_property("visibility_based_anim_tick_option", unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)

def hide_extra_components(bp, names):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        nm = str(unreal.SubobjectDataBlueprintFunctionLibrary.get_variable_name(d))
        if nm in names:
            o = unreal.SubobjectDataBlueprintFunctionLibrary.get_associated_object(d)
            if o:
                o.set_editor_property("visible", False)
                o.set_editor_property("hidden_in_game", True)
                try:
                    o.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass
                log("  hid component %s" % nm)

def configure_enemy(path, parent_cls, skmesh_path, idle, hits, deaths, moves, stats, right=None, right_off=None, left=None, left_off=None, mesh_scale=1.0, hide=()):
    bp = unreal.load_asset(path)
    if not bp:
        log("BP MISSING " + path); return None
    cur_parent = BEL.get_blueprint_parent_class(bp)
    if cur_parent != parent_cls:
        BEL.reparent_blueprint(bp, parent_cls)
        log("reparented %s -> %s" % (path, parent_cls.get_name()))
    BEL.compile_blueprint(bp)
    hide_extra_components(bp, hide)
    cdo = unreal.get_default_object(BEL.generated_class(bp))
    skmesh = unreal.load_asset(skmesh_path) if isinstance(skmesh_path, str) else skmesh_path
    set_mesh_component(cdo, skmesh, idle, mesh_scale)
    cdo.set_editor_property("ai_controller_class", unreal.GDDEnemyAIController.static_class())
    cdo.set_editor_property("auto_possess_ai", unreal.AutoPossessAI.PLACED_IN_WORLD_OR_SPAWNED)
    cdo.set_editor_property("idle_anim", idle)
    cdo.set_editor_property("move_anim", MOVE_ANIM)
    cdo.set_editor_property("hit_anims", [a for a in hits if a])
    cdo.set_editor_property("death_anims", [a for a in deaths if a])
    cdo.set_editor_property("attack_anims", [moves[0].get_editor_property("anim")])
    cdo.set_editor_property("attack_moves", moves)
    cdo.set_editor_property("right_hand_weapon_mesh", right)
    cdo.set_editor_property("left_hand_weapon_mesh", left)
    if right_off: cdo.set_editor_property("right_weapon_offset", right_off)
    if left_off: cdo.set_editor_property("left_weapon_offset", left_off)
    for k, v in stats.items():
        cdo.set_editor_property(k, v)
    cm = cdo.get_editor_property("character_movement")
    cm.set_editor_property("max_walk_speed", stats.get("chase_speed", 380.0))
    cm.set_editor_property("orient_rotation_to_movement", True)
    cdo.set_editor_property("use_controller_rotation_yaw", False)
    # Also assign the mesh to the sword/spear components (for the editor preview)
    for comp_name, m, off, sock in (("weapon_right", right, right_off, "hand_r"), ("weapon_left", left, left_off, "hand_l")):
        try:
            c = cdo.get_editor_property(comp_name)
            c.set_editor_property("static_mesh", m)
            if off:
                c.set_editor_property("relative_location", off.translation)
                c.set_editor_property("relative_rotation", off.rotation.rotator())
                c.set_editor_property("relative_scale3d", off.scale3d)
        except Exception as e:
            log("  weapon comp %s err %s" % (comp_name, e))
    BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    log("configured %s hp=%s" % (path, cdo.get_editor_property("enemy_max_health")))
    return bp

ENEMY_CLS = unreal.GDDEnemyCharacter.static_class()
BOSS_CLS = unreal.GDDBossCharacter.static_class()

# --- Enemy 1: Forest (5x) -- SM_Sword_L2, L1 sword animations
a1 = anim("A_Enemy_L1_Sword_Attack"); sw1 = swings(a1, 1.1)
configure_enemy("/Game/Enemy/BP_Enemy_1lvl_Sword", ENEMY_CLS, "/Game/Enemies/Characters/Level1_Sword/SK_Enemy_L1_Sword",
    anim("A_Enemy_L1_Sword_Idle_v2"), [anim("A_Enemy_L1_Sword_Hit"), anim("A_Enemy_L1_Sword_Hit_v2")],
    [anim("A_Enemy_L1_Sword_Death"), anim("A_Enemy_L1_Sword_Death_v2")],
    [sw1["s1"], sw1["s2"], sw1["s3"]],
    {"enemy_max_health": 60.0, "attack_damage": 8.0, "attack_range": 170.0, "attack_cooldown": 1.8, "chase_speed": 330.0, "sight_range": 2500.0},
    right=SM_SWORD_L2, right_off=OFF_SWORD_L2)

# --- Enemy 2: RiverMill (5x) -- SK_Enemy_L1_Sword + SM_Sword_L2, L2 animations (including combo)
a2 = anim("A_Enemy_L2_SwordShield_Attack"); sw2 = swings(a2, 1.15)
configure_enemy("/Game/Enemy/BP_Enemy_12v", ENEMY_CLS, "/Game/Enemies/Characters/Level1_Sword/SK_Enemy_L1_Sword",
    anim("A_Enemy_L2_SwordShield_Idle_v2"), [anim("A_Enemy_L2_SwordShield_Hit"), anim("A_Enemy_L2_SwordShield_Hit_v2")],
    [anim("A_Enemy_L2_SwordShield_Death"), anim("A_Enemy_L2_SwordShield_Death_v2")],
    [sw2["s1"], sw2["s2"], sw2["s3"], sw2["combo"]],
    {"enemy_max_health": 90.0, "attack_damage": 10.0, "attack_range": 175.0, "attack_cooldown": 1.6, "chase_speed": 360.0, "sight_range": 2800.0},
    right=SM_SWORD_L2, right_off=OFF_SWORD_L2_V2, hide=("TextRender",))

# --- Spearman: RiverMill (2x) -- SK_Enemy_L1_Spear + SM_Spear, spear animations, long range
a3 = anim("A_Enemy_L1_Spear_Attack")
spear_moves = [seg(a3, 1.45, 2.40, [1.96], 1.0, 1.0, 1.0),   # forward thrust
               seg(a3, 2.45, 3.45, [2.97], 0.95, 1.3, 1.0)]  # heavy swing
configure_enemy("/Game/Enemy/BP_Enemy_1lvl_Spear", ENEMY_CLS, "/Game/Enemies/Characters/Level1_Spear/SK_Enemy_L1_Spear",
    anim("A_Enemy_L1_Spear_Idle_v2"), [anim("A_Enemy_L1_Spear_Hit"), anim("A_Enemy_L1_Spear_Hit_v2")],
    [anim("A_Enemy_L1_Spear_Death"), anim("A_Enemy_L1_Spear_Death_v2")],
    spear_moves,
    {"enemy_max_health": 70.0, "attack_damage": 12.0, "attack_range": 240.0, "attack_cooldown": 2.2, "chase_speed": 320.0, "sight_range": 2800.0},
    right=SM_SPEAR, right_off=OFF_SPEAR)

# --- Enemy 3: Quarry (8x) -- SK_Enemy_L3_SwordShield + SM_Sword_L3 + SM_Shield_L3
a4 = anim("A_Enemy_L3_SwordShield_Attack"); sw4 = swings(a4, 1.2)
configure_enemy("/Game/Enemy/BP_Enemy_3LVL", ENEMY_CLS, "/Game/Enemies/Characters/Level3_SwordShield/SK_Enemy_L3_SwordShield",
    anim("A_Enemy_L3_SwordShield_Idle_v2"), [anim("A_Enemy_L3_SwordShield_Hit"), anim("A_Enemy_L3_SwordShield_Hit_v2")],
    [anim("A_Enemy_L3_SwordShield_Death"), anim("A_Enemy_L3_SwordShield_Death_v2")],
    [sw4["s1"], sw4["s2"], sw4["s3"], sw4["combo"], sw4["combo"]],
    {"enemy_max_health": 160.0, "attack_damage": 14.0, "attack_range": 180.0, "attack_cooldown": 1.4, "chase_speed": 370.0,
     "sight_range": 3000.0, "frontal_block_fraction": 0.5, "interrupted_by_hits": False},
    right=SM_SWORD_L3, right_off=OFF_SWORD_L3, left=SM_SHIELD_L3, left_off=OFF_SHIELD, hide=("TextRender", "Shield_Temp"))

# ------------------------------------------------------------------ 5) Abi (boss) import + BP
def mesh_height(m):
    b = m.get_bounds()
    return b.box_extent.z * 2.0

def import_abi(scale, skeleton, name):
    try:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX false")
    except Exception:
        pass
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", unreal.Paths.project_content_dir() + "Abi UE5/tripo_convert_80da8655-721a-4956-8514-2abe3aeb4a72.fbx")
    t.set_editor_property("destination_path", "/Game/Abi")
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("import_materials", True)
    ui.set_editor_property("import_textures", True)
    ui.set_editor_property("create_physics_asset", True)
    if skeleton:
        ui.set_editor_property("skeleton", skeleton)
    sk = ui.get_editor_property("skeletal_mesh_import_data")
    sk.set_editor_property("import_uniform_scale", scale)
    sk.set_editor_property("import_morph_targets", False)
    t.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    objs = [unreal.load_asset(p) for p in t.get_editor_property("imported_object_paths")]
    meshes = [o for o in objs if isinstance(o, unreal.SkeletalMesh)]
    log("abi import name=%s scale=%s skel=%s -> %s" % (name, scale, skeleton.get_name() if skeleton else None, [o.get_path_name() for o in objs if o]))
    return meshes[0] if meshes else None

abi_mesh = unreal.load_asset("/Game/Abi/SK_AbiEnemyRig5")
if not abi_mesh:
    # Interchange + scene scale + SKEL_Enemy skeleton. See Tools/Python/abi_import4.py
    import runpy
    runpy.run_path(unreal.Paths.project_dir() + "Tools/Python/abi_import_legacy.py")
    abi_mesh = unreal.load_asset("/Game/Abi/SK_AbiEnemyRig5")
if abi_mesh:
    log("abi height %.2f" % mesh_height(abi_mesh))
if abi_mesh:
    abi_skel = abi_mesh.get_editor_property("skeleton")
    pose_names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(unreal.AnimPoseExtensions.get_reference_pose(abi_skel))]
    log("abi skeleton %s bones=%d hand_r=%s" % (abi_skel.get_path_name(), len(pose_names), "hand_r" in pose_names))
    if abi_skel != SKEL_ENEMY:
        add_compat(abi_skel, SKEL_ENEMY)
        if SKEL_PLAYER: add_compat(abi_skel, SKEL_PLAYER)
        add_compat(SKEL_ENEMY, abi_skel)

    # Abi = a COPY of the Lvl3 enemy (BP_Enemy_3LVL) + Abi model + boss mechanics
    BOSS_PATH = "/Game/Abi/BP_Abi_Boss"
    if not EAL.does_asset_exist(BOSS_PATH):
        EAL.duplicate_asset("/Game/Enemy/BP_Enemy_3LVL", BOSS_PATH)
        log("duplicated BP_Enemy_3LVL -> %s" % BOSS_PATH)
    boss_bp = unreal.load_asset(BOSS_PATH)
    a5 = anim("A_Enemy_L3_SwordShield_Attack"); sw5 = swings(a5, 1.0)
    configure_enemy(BOSS_PATH, BOSS_CLS, abi_mesh,
        anim("A_Enemy_L3_SwordShield_Idle_v2"), [anim("A_Enemy_L3_SwordShield_Hit_v2")],
        [anim("A_Enemy_L3_SwordShield_Death")],
        [sw5["s1"], sw5["s2"], sw5["s3"]],
        {"enemy_max_health": 1100.0, "attack_damage": 20.0, "attack_range": 260.0, "chase_speed": 330.0, "sight_range": 2600.0,
         "intro_range": 2600.0, "interrupted_by_hits": False, "corpse_life_span": 0.0, "frontal_block_fraction": 0.25,
         "move_anim_reference_speed": 380.0},
        right=SM_SWORD_L3, right_off=OFF_SWORD_L3, left=SM_SHIELD_L3, left_off=OFF_SHIELD, mesh_scale=1.25,
        hide=("TextRender", "Shield_Temp"))
    cdo = unreal.get_default_object(BEL.generated_class(boss_bp))
    cdo.set_editor_property("seg_swing1", sw5["s1"])
    cdo.set_editor_property("seg_swing2", sw5["s2"])
    cdo.set_editor_property("seg_swing3", sw5["s3"])
    cdo.set_editor_property("seg_combo", sw5["combo"])
    # Run: when the player skeleton's run was mapped onto Abi the torso rotated 90 degrees; use a "baked" run for Abi
    # (generated by Tools/Python/bake_abi_run.py)
    if unreal.load_asset("/Game/Abi/A_Abi_Run"):
        cdo.set_editor_property("move_anim", unreal.load_asset("/Game/Abi/A_Abi_Run"))
    cap = cdo.get_editor_property("capsule_component")
    cap.set_editor_property("capsule_half_height", 112.0)
    cap.set_editor_property("capsule_radius", 42.0)
    mc = cdo.get_editor_property("mesh")
    mc.set_editor_property("relative_location", V(0, 0, -112.0))
    BEL.compile_blueprint(boss_bp)
    EAL.save_loaded_asset(boss_bp, False)
else:
    log("ABI IMPORT FAILED")

# ------------------------------------------------------------------ 6) Maps
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

def ground(world, x, y, ref_z, up=1500.0, down=3000.0):
    start = V(x, y, ref_z + up); end = V(x, y, ref_z - down)
    try:
        hit = unreal.SystemLibrary.line_trace_single(world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        hr = hit[1] if isinstance(hit, tuple) else hit
        t = hr.to_tuple()
        blocking = t[0]
        if blocking:
            imp = t[5] if isinstance(t[5], unreal.Vector) else t[4]
            nrm = t[7] if isinstance(t[7], unreal.Vector) else None
            return imp, nrm
    except Exception as e:
        log("trace err %s" % e)
    return None, None

def find_ground(world, x, y, ref_z):
    """Find flat ground (not a treetop/roof). Falls back to ref_z if none is found."""
    for r in (0, 150, 300, 450):
        for k in range(1 if r == 0 else 8):
            a = k * math.pi / 4
            px, py = x + r * math.cos(a), y + r * math.sin(a)
            p, n = ground(world, px, py, ref_z)
            if p and abs(p.z - ref_z) < 400 and (n is None or n.z > 0.75):
                return V(px, py, p.z)
    return V(x, y, ref_z)

def delete_existing(world, cls_names):
    n = 0
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() in cls_names or (a.get_actor_label() or "").startswith("GDD_"):
            EAS.destroy_actor(a); n += 1
    return n

def spawn_bp(bp_path, loc, yaw, label):
    cls = BEL.generated_class(unreal.load_asset(bp_path))
    r = unreal.Rotator(); r.yaw = yaw
    a = EAS.spawn_actor_from_class(cls, V(loc.x, loc.y, loc.z + 110.0), r)
    if a:
        a.set_actor_label(label)
        a.set_folder_path("GDD_Enemies")
    return a

def spawn_director(loc, skill, next_level, exit_loc, texts, lock_triggers=True):
    """texts: (title, subtitle, objective, cleared title, cleared subtitle) -- text shown at the top of the screen"""
    d = EAS.spawn_actor_from_class(unreal.GDDLevelDirector.static_class(), loc, unreal.Rotator())
    d.set_actor_label("GDD_LevelDirector")
    d.set_editor_property("skill_to_unlock", skill)
    d.set_editor_property("next_level_name", next_level or "None")
    d.set_editor_property("exit_location", exit_loc or V(0, 0, 0))
    d.set_editor_property("lock_legacy_level_triggers", lock_triggers)
    st, ss, ob, ct, cs = texts
    d.set_editor_property("start_title", st)
    d.set_editor_property("start_subtitle", ss)
    d.set_editor_property("objective_text", ob)
    d.set_editor_property("clear_title", ct)
    d.set_editor_property("clear_subtitle", cs)
    return d

def add_nav(world, center, extent):
    try:
        has = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.NavMeshBoundsVolume)]
        for a in has:
            o, e = a.get_actor_bounds(False)
            if abs(o.x - center.x) < e.x and abs(o.y - center.y) < e.y:
                log("  nav volume already covers")
                return
        v = EAS.spawn_actor_from_class(unreal.NavMeshBoundsVolume.static_class(), center, unreal.Rotator())
        v.set_actor_label("GDD_NavBounds")
        o, e = v.get_actor_bounds(False)
        if e.x > 1:
            v.set_actor_scale3d(V(extent.x / e.x, extent.y / e.y, extent.z / e.z))
        o, e = v.get_actor_bounds(False)
        log("  nav volume %s %s" % (o, e))
    except Exception as ex:
        log("  nav err %s" % ex)

def player_start(world):
    ps = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart)
    return ps[0].get_actor_location() if ps else V(0, 0, 0)

def yaw_to(a, b):
    return math.degrees(math.atan2(b.y - a.y, b.x - a.x))

def waystones(world, start):
    ws = [a.get_actor_location() for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_class().get_name() == "BP_PathWaystone_C"]
    ws.sort(key=lambda p: (p.x - start.x) ** 2 + (p.y - start.y) ** 2)
    return ws

def ring(center, count, radius, phase=0.0):
    return [V(center.x + radius * math.cos(phase + 2 * math.pi * i / count), center.y + radius * math.sin(phase + 2 * math.pi * i / count), center.z) for i in range(count)]

def bbox(points, margin):
    xs = [p.x for p in points]; ys = [p.y for p in points]; zs = [p.z for p in points]
    c = V((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2)
    e = V((max(xs) - min(xs)) / 2 + margin, (max(ys) - min(ys)) / 2 + margin, (max(zs) - min(zs)) / 2 + 1500)
    return c, e

SKILL = unreal.GDDSkill
CLEANUP = ["GDDLevelDirector", "BP_Enemy_1lvl_Sword_C", "BP_Enemy_12v_C", "BP_Enemy_1lvl_Spear_C", "BP_Enemy_3LVL_C", "BP_Abi_C", "BP_Abi_Boss_C"]

def process_map(path, fn):
    world = unreal.EditorLoadingAndSavingUtils.load_map(path)
    removed = delete_existing(world, CLEANUP)
    log("MAP %s (cleaned %d)" % (path, removed))
    fn(world)
    ok = unreal.EditorLoadingAndSavingUtils.save_map(world, path)
    log("  saved=%s" % ok)

# --- FOREST: 5x Enemy1 (at the prepared TargetPoints), WaveManager removed, Q unlocked -> RiverMill
def forest(world):
    start = player_start(world)
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() == "BP_WaveManager_C":
            EAS.destroy_actor(a); log("  removed BP_WaveManager (it was spawning BP_Enemy_12v)")
    tps = [a.get_actor_location() for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TargetPoint)]
    if len(tps) < 5:
        tps = ring(V(5800, 4700, 111), 5, 500)
    exit_loc = None
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() == "BP_ForestAreaAttackTrigger_C":
            exit_loc = a.get_actor_location()
    for i, p in enumerate(tps[:5]):
        g = find_ground(world, p.x, p.y, p.z)
        spawn_bp("/Game/Enemy/BP_Enemy_1lvl_Sword", g, yaw_to(g, start), "GDD_Enemy1_%d" % (i + 1))
        log("  enemy1 at %s" % g)
    exit_loc = exit_loc or V(6347, 5885, 157)
    # Keep the light pillar out of the house doorway: pull it 4 m into the open (toward the enemies)
    c = V(sum(p.x for p in tps[:5]) / 5, sum(p.y for p in tps[:5]) / 5, 0)
    d = V(c.x - exit_loc.x, c.y - exit_loc.y, 0); ln = math.hypot(d.x, d.y) or 1
    exit_loc = V(exit_loc.x + d.x / ln * 400, exit_loc.y + d.y / ln * 400, exit_loc.z)
    spawn_director(start + V(0, 0, 200), SKILL.Q_AREA_ATTACK, "/Game/Maps/River/Lvl_RiverMill", exit_loc,
                   ("DARK FOREST", "Wipe out the bandits in the forest", "Defeat the bandits", "FOREST CLEARED", "Go to the light!"))

# --- RIVERMILL: 5x Enemy2 (sword) + 2x Spearman, E unlocked -> Quarry
def river(world):
    start = player_start(world)
    ws = waystones(world, start)
    log("  waystones %s" % [(round(p.x), round(p.y), round(p.z)) for p in ws])
    exit_loc = None
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() == "BP_RiverMagicTrigger_C":
            exit_loc = a.get_actor_location()
    exit_loc = exit_loc or (ws[-1] if ws else start + V(3000, 0, 0))
    if ws:
        # In front of the mill door (4 m toward the road)
        prv = ws[-2] if len(ws) >= 2 else start
        d = V(prv.x - exit_loc.x, prv.y - exit_loc.y, 0); ln = math.hypot(d.x, d.y) or 1
        exit_loc = V(exit_loc.x + d.x / ln * 400, exit_loc.y + d.y / ln * 400, exit_loc.z)
    # Two groups: in the middle of the road and in front of the mill
    mid = ws[len(ws) // 2] if ws else start + V(2000, 0, 0)
    late = ws[-2] if len(ws) >= 2 else exit_loc
    pts = []
    pts += [(p, "/Game/Enemy/BP_Enemy_12v", "GDD_Enemy2_%d") for p in ring(mid, 3, 450, 0.3)]
    pts += [(p, "/Game/Enemy/BP_Enemy_12v", "GDD_Enemy2_%d") for p in ring(late, 2, 450, 1.0)]
    pts += [(p, "/Game/Enemy/BP_Enemy_1lvl_Spear", "GDD_Spear_%d") for p in ring(late, 2, 300, 2.6)]
    n = {"GDD_Enemy2_%d": 0, "GDD_Spear_%d": 0}
    placed = []
    for p, bp, lab in pts:
        g = find_ground(world, p.x, p.y, p.z)
        n[lab] += 1
        spawn_bp(bp, g, yaw_to(g, start), lab % n[lab]); placed.append(g)
        log("  %s at %s" % (lab % n[lab], g))
    c, e = bbox(placed + [exit_loc], 2500)
    add_nav(world, c, e)
    spawn_director(start + V(0, 0, 200), SKILL.E_MAGIC_ATTACK, "/Game/Maps/Quarry/Lvl_Quarry", exit_loc,
                   ("MILL ROAD", "Soldiers are waiting along the river", "Clear the mill road", "ROAD CLEARED", "Go to the light! It awaits you in front of the mill"))

# --- QUARRY: 8x Enemy3 -> Castle
def quarry(world):
    start = player_start(world)
    ws = waystones(world, start)
    log("  waystones %s" % [(round(p.x), round(p.y), round(p.z)) for p in ws])
    if len(ws) < 3:
        ws = [start + V(1500 * i, 0, 0) for i in range(1, 5)]
    # Exit: between the last two road stones (not on top of a stone), an empty spot resting on the ground
    prev = ws[-2]
    mid = V(prev.x + (ws[-1].x - prev.x) * 0.7, prev.y + (ws[-1].y - prev.y) * 0.7, ws[-1].z)
    exit_loc = find_ground(world, mid.x, mid.y, mid.z)
    exit_loc = V(exit_loc.x, exit_loc.y, exit_loc.z + 120.0)
    log("  quarry exit %s" % exit_loc)
    groups = ws[1:-1] if len(ws) > 3 else ws
    placed = []
    for i in range(8):
        anchor = groups[(i * len(groups)) // 8]
        k = i % 2
        p = ring(anchor, 2, 350, 0.5 + i)[k]
        g = find_ground(world, p.x, p.y, anchor.z)
        spawn_bp("/Game/Enemy/BP_Enemy_3LVL", g, yaw_to(g, start), "GDD_Enemy3_%d" % (i + 1)); placed.append(g)
        log("  enemy3 at %s" % g)
    c, e = bbox(placed + [exit_loc], 2500)
    add_nav(world, c, e)
    spawn_director(start + V(0, 0, 200), SKILL.NONE, "/Game/Maps/Castle/Lvl_Castle", exit_loc,
                   ("QUARRY", "Armored knights block your path", "Defeat the knights", "QUARRY CLEARED", "Go to the light... Abi is waiting for you"))

# --- CASTLE: Abi (boss)
def castle(world):
    start = player_start(world)
    hall = V(0, 18000, 2000)
    p, n = ground(world, hall.x, hall.y, 2000, up=600, down=2500)
    if p:
        hall = p
    log("  boss floor %s" % hall)
    if unreal.load_asset("/Game/Abi/BP_Abi_Boss"):
        spawn_bp("/Game/Abi/BP_Abi_Boss", hall, -90.0, "GDD_Boss_Abi")
    add_nav(world, V(0, 17000, hall.z), V(4500, 6000, 1500))
    spawn_director(start + V(0, 0, 200), SKILL.NONE, "", None,
                   ("CASTLE", "Abi is waiting for you...", "Enter the hall and face Abi", "ABI DEFEATED", "Congratulations, you beat the game!"))

# --- VILLAGE: intro text only (the sword pickup logic lives in your BP, triggers are left untouched)
def village(world):
    start = player_start(world)
    spawn_director(start + V(0, 0, 200), SKILL.NONE, "", None,
                   ("VILLAGE", "Find your sword", "Find the sword under the red light and pick it up with [F]", "", ""), lock_triggers=False)

for mp, fn in (("/Game/Maps/Village/Lvl_StylizedVillage", village), ("/Game/Maps/Forest/Lvl_ForestPath", forest), ("/Game/Maps/River/Lvl_RiverMill", river),
               ("/Game/Maps/Quarry/Lvl_Quarry", quarry), ("/Game/Maps/Castle/Lvl_Castle", castle)):
    try:
        process_map(mp, fn)
    except Exception as e:
        import traceback
        log("MAP FAIL %s %s %s" % (mp, e, traceback.format_exc()))

# The old, separately created boss BP is no longer used (delete after the maps are updated)
if EAL.does_asset_exist("/Game/Abi/BP_Abi"):
    log("old BP_Abi deleted=%s" % EAL.delete_asset("/Game/Abi/BP_Abi"))

# Report current values for balancing
try:
    sw = unreal.get_default_object(BEL.generated_class(unreal.load_asset("/Game/Nurettin/Sword/BP_Sword")))
    for p in ("LightAttackDamage", "HeavyAttackDamage", "AreaAttackDamage", "SlashDamage"):
        try: log("sword %s=%s" % (p, sw.get_editor_property(p)))
        except Exception as e: log("sword %s ? %s" % (p, e))
    pl = unreal.get_default_object(BEL.generated_class(unreal.load_asset("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter")))
    for p in ("MaxHealth", "Health"):
        try: log("player %s=%s" % (p, pl.get_editor_property(p)))
        except Exception as e: log("player %s ? %s" % (p, e))
except Exception as e:
    log("balance read err %s" % e)

log("DONE")
