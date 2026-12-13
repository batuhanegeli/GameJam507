"""
"Bakes" the run animation (from the player skeleton) directly into a new animation on the target skeleton.
Why: compatible-skeleton mapping applies bones RELATIVE to the mesh's own bind pose. Because the pelvis in
Abi's bind pose is rotated around its own axis, the torso turned 90 degrees sideways while running. A baked
animation carries ABSOLUTE bone rotations (like the idle/attack animations) -> the problem goes away.

Parameters are read from a json file: {"src": ..., "skel": ..., "dst_path": ..., "dst_name": ..., "bp": ...}
"""
import unreal, json, os

L = lambda s: unreal.log("BAKE " + str(s))
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
cfg = json.load(open(os.path.join(unreal.Paths.project_dir(), "bake_cfg.json")))

src = unreal.load_asset(cfg["src"])
skel = unreal.load_asset(cfg["skel"])
dst = cfg["dst_path"] + "/" + cfg["dst_name"]

ref = unreal.AnimPoseExtensions.get_reference_pose(skel)
bones = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(ref)]
length = src.get_play_length()
fps = 30
frames = max(2, int(round(length * fps)))
opts = unreal.AnimPoseEvaluationOptions()

# Sample
rot = {b: [] for b in bones}
pos = {b: [] for b in bones}
src_ref = unreal.AnimPoseExtensions.get_reference_pose(src.get_editor_property("skeleton"))
src_bones = set(str(n) for n in unreal.AnimPoseExtensions.get_bone_names(src_ref))
for f in range(frames + 1):
    t = min(length, f / fps)
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(src, t, opts)
    for b in bones:
        tgt = unreal.AnimPoseExtensions.get_bone_pose(ref, b, unreal.AnimPoseSpaces.LOCAL)
        if b in src_bones:
            sp = unreal.AnimPoseExtensions.get_bone_pose(pose, b, unreal.AnimPoseSpaces.LOCAL)
            rot[b].append(sp.rotation)
            # The root stays IN PLACE (the source run's root motion moved ~9.7 m forward per loop ->
            # the mesh drifted ahead of the character and snapped back at the start of each loop). The pelvis motion
            # relative to the root (step bob) comes from the source, other bone lengths from the target skeleton.
            if b == "root":
                pos[b].append(tgt.translation)
            elif b == "pelvis":
                pos[b].append(sp.translation)
            else:
                pos[b].append(tgt.translation)
        else:
            rot[b].append(tgt.rotation)
            pos[b].append(tgt.translation)

anim = unreal.load_asset(dst)
if anim is None:
    fac = unreal.AnimSequenceFactory()
    fac.set_editor_property("target_skeleton", skel)
    anim = AT.create_asset(cfg["dst_name"], cfg["dst_path"], unreal.AnimSequence, fac)
ctrl = anim.get_editor_property("controller")
ctrl.open_bracket(unreal.Text("GDD bake"), True)
try:
    ctrl.remove_all_bone_tracks(True)  # rewrite the existing animation in place (a BP may be using it)
except Exception as e:
    L("remove tracks: %s" % e)
try:
    ctrl.initialize_model()
except Exception:
    pass
ctrl.set_frame_rate(unreal.FrameRate(fps, 1), True)
ctrl.set_number_of_frames(unreal.FrameNumber(frames), True)
for b in bones:
    try:
        ctrl.add_bone_curve(b, True)
    except Exception:
        ctrl.add_bone_track(b, True)
    ctrl.set_bone_track_keys(b, pos[b], rot[b], [unreal.Vector(1, 1, 1)] * len(rot[b]), True)
ctrl.close_bracket(True)
anim.set_editor_property("enable_root_motion", False)
EAL.save_loaded_asset(anim, False)
L("baked %s frames=%d len=%.2f bones=%d" % (dst, frames, anim.get_play_length(), len(bones)))

# swap the BP's run animation
bp = unreal.load_asset(cfg["bp"])
cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
cdo.set_editor_property("move_anim", anim)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
EAL.save_loaded_asset(bp, False)
L("BP move_anim -> %s" % cdo.get_editor_property("move_anim").get_path_name())
