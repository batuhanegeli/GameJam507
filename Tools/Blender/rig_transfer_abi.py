# Moves the Abi mesh onto the enemy skeleton (SKEL_Enemy). Bone names are identical, so vertex groups match directly.
# Usage: blender -b -P rig_transfer_abi.py -- <enemy.fbx> <abi.fbx> <output.fbx>
import bpy, sys, mathutils
enemy_fbx, abi_fbx, out_fbx = sys.argv[sys.argv.index("--") + 1:][:3]
bpy.ops.wm.read_factory_settings(use_empty=True)

def import_fbx(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=False)
    new = [o for o in bpy.data.objects if o not in before]
    bpy.ops.object.select_all(action='DESELECT')
    for o in new: o.select_set(True)
    bpy.context.view_layer.objects.active = new[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    # detach meshes from the armature (otherwise scale is applied twice); the armature modifier stays
    meshes = [o for o in new if o.type == 'MESH']
    bpy.ops.object.select_all(action='DESELECT')
    for o in meshes: o.select_set(True)
    if meshes:
        bpy.context.view_layer.objects.active = meshes[0]
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    arm = [o for o in new if o.type == 'ARMATURE'][0]
    if arm.parent:
        bpy.ops.object.select_all(action='DESELECT'); arm.select_set(True)
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    meshes_out = [o for o in new if o.type == 'MESH']
    for o in [o for o in new if o.type == 'EMPTY']:
        bpy.data.objects.remove(o, do_unlink=True)
    return arm, meshes_out

E, e_meshes = import_fbx(enemy_fbx)
A, a_meshes = import_fbx(abi_fbx)
def bone_head(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local
he = max(m.dimensions.z for m in e_meshes); ha = max(m.dimensions.z for m in a_meshes)
print("RIGT heights enemy=%.3f abi=%.3f" % (he, ha))
s = he / ha
# scale (around the origin) and check orientation
for m in a_meshes + [A]:
    m.scale = (s, s, s)
bpy.ops.object.select_all(action='DESELECT')
for m in a_meshes + [A]: m.select_set(True)
bpy.context.view_layer.objects.active = A
bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
eh, ah = bone_head(E, "hand_r"), bone_head(A, "hand_r")
print("RIGT hand_r enemy=%s abi=%s" % (tuple(round(v,3) for v in eh), tuple(round(v,3) for v in ah)))
if eh.x * ah.x < 0 or eh.y * ah.y < -0.0001 and abs(eh.y) > 0.05:
    print("RIGT rotating abi 180")
    for m in a_meshes:
        m.rotation_euler = (0, 0, 3.14159265)
    bpy.ops.object.select_all(action='DESELECT')
    for m in a_meshes: m.select_set(True)
    bpy.context.view_layer.objects.active = a_meshes[0]
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
# align pelvis XY
dp = bone_head(E, "pelvis") - bone_head(A, "pelvis"); dp.z = 0
for m in a_meshes + [A]:
    m.location += dp
bpy.context.view_layer.update()
def bone_head(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local
for b in ["pelvis", "head", "hand_r", "hand_l", "foot_l"]:
    print("RIGT %s delta=%.3f" % (b, (bone_head(E, b) - (bone_head(A, b) + dp)).length))
bpy.ops.object.select_all(action='DESELECT')
for m in a_meshes + [A]: m.select_set(True)
bpy.context.view_layer.objects.active = a_meshes[0]
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
# Rotate the enemy bones to Abi's bone directions (axis conventions unchanged), make this pose the rest pose
bpy.ops.object.select_all(action='DESELECT')
E.select_set(True); bpy.context.view_layer.objects.active = E
bpy.ops.object.mode_set(mode='POSE')
for pb in E.pose.bones:
    if pb.name in A.data.bones and pb.name not in ("root",):
        c = pb.constraints.new('DAMPED_TRACK'); c.target = A; c.subtarget = pb.name; c.head_tail = 1.0
bpy.ops.pose.select_all(action='SELECT')
bpy.ops.pose.visual_transform_apply()
for pb in E.pose.bones:
    for c in list(pb.constraints): pb.constraints.remove(c)
bpy.ops.pose.armature_apply(selected=False)
bpy.ops.object.mode_set(mode='OBJECT')
bpy.context.view_layer.update()
for b in ["pelvis", "head", "hand_r", "hand_l", "foot_l"]:
    print("RIGT after-align %s delta=%.3f" % (b, (bone_head(E, b) - bone_head(A, b)).length))
# For Unreal: scene unit cm, data x100 (no scale/rotation left on the root bone)
bpy.context.scene.unit_settings.system = 'METRIC'
bpy.context.scene.unit_settings.scale_length = 0.01
for o in [E] + a_meshes:
    o.scale = (100.0, 100.0, 100.0)
bpy.ops.object.select_all(action='DESELECT')
for o in [E] + a_meshes: o.select_set(True)
bpy.context.view_layer.objects.active = E
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
# Bind the Abi mesh to the enemy armature
for m in a_meshes:
    for mod in m.modifiers:
        if mod.type == 'ARMATURE':
            mod.object = E
    m.parent = E
    m.matrix_parent_inverse = E.matrix_world.inverted()
missing = set(vg.name for m in a_meshes for vg in m.vertex_groups) - set(b.name for b in E.data.bones)
print("RIGT missing groups", missing)
# delete the enemy mesh and Abi's old armature
for o in e_meshes + [A]:
    bpy.data.objects.remove(o, do_unlink=True)
# UE: the armature node becomes the "root" bone; remove the separate root bone (pelvis becomes a direct child of root)
bpy.ops.object.select_all(action='DESELECT')
E.select_set(True); bpy.context.view_layer.objects.active = E
bpy.ops.object.mode_set(mode='EDIT')
eb = E.data.edit_bones
if "root" in eb:
    for child in list(eb["root"].children):
        child.parent = None
    eb.remove(eb["root"])
bpy.ops.object.mode_set(mode='OBJECT')
for m in a_meshes:
    vg = m.vertex_groups.get("root")
    if vg: m.vertex_groups.remove(vg)
E.name = "root"
E.data.name = "root"
bpy.ops.export_scene.fbx(filepath=out_fbx, use_selection=False, object_types={'ARMATURE', 'MESH'},
    add_leaf_bones=False, bake_anim=False, global_scale=1.0, apply_unit_scale=True, apply_scale_options='FBX_SCALE_NONE', bake_space_transform=True, mesh_smooth_type='FACE',
    primary_bone_axis='Y', secondary_bone_axis='X', armature_nodetype='NULL')
print("RIGT final heights", [(o.name, round(o.dimensions.z, 3)) for o in bpy.data.objects])
print("RIGT exported", out_fbx)
