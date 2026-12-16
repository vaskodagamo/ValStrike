"""Bake original FPArms03 actions and check the exported animation tracks in Blender 5.2.

    blender -b --factory-startup --python-exit-code 1 --python author.py -- --bake
    blender -b --factory-startup --python-exit-code 1 --python author.py -- --preview /tmp/k01

Without --bake this only checks existing exports. --preview draws the reimports.
"""
import argparse
import hashlib
import json
import sys
from math import pi, radians, sin
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

parser = argparse.ArgumentParser()
parser.add_argument('--bake', action='store_true')
parser.add_argument('--preview', type=Path)
args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
out = args.preview
root = Path(__file__).resolve().parent
repo = root.parents[4]
pilot = root.parent / 'KnifePilot/KnifePilot.blend'
k01 = repo / 'Art/Source/Weapons/Knife01/Knife01.blend'
cl = json.loads((repo / 'docs/assets/fparms03/knife-pilot/animation-contract.json').read_text())
assert hashlib.sha256(pilot.read_bytes()).hexdigest() == '518b0fd6c504db54a03e33c63e044840348d609d3b8dddd73e217eb5f173bfc8'
assert hashlib.sha256(k01.read_bytes()).hexdigest() == '87f851319fb0223ac7b938b15b7c88ca4da436d2bcade263bef97366d20e0be6'
bpy.ops.wm.open_mainfile(filepath=str(pilot))
sc = bpy.context.scene
arm = bpy.data.objects['SKEL_FPArms03']
bones = arm.pose.bones
with bpy.data.libraries.load(str(k01), link=False) as (src, dst):
    dst.objects = ['SM_VS_Knife01']
prop = dst.objects[0]
sc.collection.objects.link(prop)
prop.hide_viewport = False
prop.hide_render = False
prop.hide_set(False)
socket = Matrix(cl['attachment']['weapon_local_from_socket'])


def refresh():
    bpy.context.view_layer.update()
    prop.matrix_world = arm.matrix_world @ bones['weapon_socket_r'].matrix @ socket
    bpy.context.view_layer.update()


def play(clip, frame):
    a = bpy.data.actions[cl['clips'][clip]['action']]
    arm.animation_data_create()
    arm.animation_data.action = a
    arm.animation_data.action_slot = a.slots[0]
    sc.frame_set(int(frame), subframe=frame % 1)
    refresh()

play('Idle', 1)
sc.render.fps = 60
sc.render.fps_base = 1
rest = {b.name: b.matrix.copy() for b in bones}
trans = Matrix.Translation

# Current runtime framing D, expressed in the source space (+Y left).
origin = Vector((28, -3, -10))
camera = trans(-origin) @ Vector((1, 0, 0)).to_track_quat('-Z', 'Y').to_matrix().to_4x4()


def rotate(axis, degrees):
    return Matrix.Rotation(radians(degrees), 4, axis)


def aim(o, target):
    o.rotation_euler = (Vector(target) - o.location).to_track_quat('-Z', 'Y').to_euler()

sc.render.engine = 'CYCLES'
sc.cycles.samples = 5
sc.cycles.use_denoising = True
sc.render.use_persistent_data = True
sc.render.resolution_percentage = 100
sc.render.resolution_x = 640
sc.render.resolution_y = 360
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGB'
sc.view_settings.view_transform = 'AgX'
sc.world = bpy.data.worlds.new('Studio')
sc.world.node_tree.nodes['Background'].inputs[0].default_value = (0.105, 0.145, 0.2, 1)
for loc, power, size, col in [((-8, 22, 40), 51000, 40, (0.82, 0.91, 1)), ((35, -38, 15), 26500, 36, (1, 0.84, 0.68)), ((56, 9, 23), 46000, 22, (0.73, 0.91, 1))]:
    bpy.ops.object.light_add(type='AREA', location=loc)
    ob = bpy.context.object
    ob.data.energy = power
    ob.data.size = size
    ob.data.color = col
    aim(ob, (12, -4, -1))
bpy.ops.object.camera_add()
cam = bpy.context.object
sc.camera = cam
cam.matrix_world = camera
cam.data.sensor_fit = 'HORIZONTAL'
cam.data.angle = radians(90)
cam.data.clip_start = 10
cam.data.clip_end = 2000


def render(name):
    sc.render.filepath = str(out / (name + '.png'))
    bpy.ops.render.render(write_still=True)

if out:
    out.mkdir(parents=True, exist_ok=True)
    render('Original')


def orient(yaw, pitch, roll):
    return rotate('Z', yaw) @ rotate('Y', -pitch) @ rotate('X', roll)


def reset():
    arm.animation_data_clear()
    for b in bones:
        b.matrix_basis = basis[b.name]
    bpy.context.view_layer.update()


def move(side, hand_pose, axis):
    """Preserve forearm length and carry wrist roll through the forearm."""
    name = 'forearm_' + side
    hn = 'hand_' + side
    hand_data = arm.data.bones[hn].matrix_local
    z = (hand_pose @ hand_data.inverted()).to_3x3() @ Vector((0, 0, 1))
    u = Vector(axis).normalized()
    v = z.cross(u).normalized()
    span = (rest[name].translation - rest[hn].translation).length
    elbow = hand_pose.translation - span * u
    ref = arm.data.bones[name].matrix_local
    m = Matrix((u, v, u.cross(v))).transposed().to_4x4()
    bones[name].matrix = trans(elbow) @ m @ trans(-ref.translation) @ ref
    bpy.context.view_layer.update()
    bones[hn].matrix = hand_pose
    bpy.context.view_layer.update()


def setpose(r, l, curl=0):
    reset()
    center = Vector(r[:3]) - origin
    frame = trans(center) @ orient(*r[3:6])
    hp = frame @ model.inverted() @ rest['hand_r']
    move('r', hp, r[6:])
    hl = trans(Vector(l[:3]) - origin) @ orient(*l[3:6]) @ arm.data.bones['hand_l'].matrix_local.to_quaternion().to_matrix().to_4x4()
    move('l', hl, l[6:])
    for d, angles, spread in [('thumb', (0, 8, 7), -5), ('index', (8, 18, 14), -4), ('middle', (13, 23, 14), 0), ('ring', (16, 27, 19), 3), ('pinky', (21, 33, 23), 6)]:
        for i, angle in enumerate(angles, 1):
            b = bones[f'{d}_{i:02d}_l']
            b.matrix_basis = rotate('Z', spread if i == 1 else 0) @ rotate('X', -angle - (curl * (10 if i == 1 else 17) if d != 'thumb' else 0))
    refresh()
    assert (prop.matrix_world.translation - frame.translation).length < 0.0005
    assert abs(prop.matrix_world.to_quaternion().dot(frame.to_quaternion())) > 0.99999


# Keys use zero-based ticks at 60 fps. Each side gives camera-space xyz (cm),
# yaw/pitch/roll (degrees) and a forearm direction. The left has extra finger curl.
R0 = (35, -14, -8.1, 86, 14, 182, 17, 6, 14)
L0 = (34, 15, -15.4, -22, 10, 26, 17, -8, 8, -.76)
slash = [
    (0, R0),
    (3, (33, -18, -7, 77, 19, 173, 16, 2, 14)),
    (5, (33, -19, -5.1, 67, 16, 166, 17, 1, 14)),
    (9, (37, -14, -1.8, 94, -5, 166, 17, 7, 13)),
    (12, (38, -6, -1.7, 108, -5, 169, 16, 11, 13)),
    (15, (36, -3, -1.7, 112, -3, 173, 15, 12, 12)),
    (20, (33, -7, -4.2, 100, 8, 181, 16, 10, 11)),
    (28, (35, -14.6, -8.2, 86, 16, 183, 17, 6, 14)),
    (33, R0)
]
stab = [
    (0, R0),
    (5, (34, -17.2, -7.3, 81, 16, 174, 17, 3, 14)),
    (10, (32, -17, -6, 70, 18, 171, 17, 2, 14)),
    (13, (32, -18, -5, 61, 15, 168, 16, 1, 16)),
    (18, (46, -8.5, -3.2, 28, 9, 161, 13, 3, 20)),
    (19, (47, -8, -3.3, 27, 8, 160, 13, 3, 20)),
    (22, (45, -8.3, -4, 29, 8, 160, 13, 3, 20)),
    (29, (40, -10, -5.7, 41, 10, 165, 14, 4, 18)),
    (39, (34, -14.5, -6.8, 68, 16, 172, 16, 3, 15)),
    (48, (35, -14.4, -8.2, 88, 16, 182, 17, 6, 14)),
    (54, R0)
]
lslash = [
    (0, L0),
    (5, (34, 15, -14, -25, 7, 34, 16, -10, 10, -.1)),
    (9, (32, 18, -13.7, -26, 4, 43, 17, -11, 11, .17)),
    (15, (32, 20, -13.5, -23, 4, 44, 17, -11, 11, .3)),
    (22, (32, 17, -14, -25, 5, 39, 17, -10, 11, .12)),
    (29, (34, 13, -15.3, -26, 10, 26, 17, -8, 8, -.5)),
    (33, L0)
]
lstab = [
    (0, L0),
    (10, (36, 13, -13, -25, 7, 26, 17, -10, 11, -.24)),
    (19, (32, 20, -13, -22, 4, 36, 17, -10, 11, .38)),
    (25, (32, 20, -14, -22, 4, 43, 17, -9, 11, .48)),
    (39, (34, 15, -14, -27, 6, 37, 16, -10, 10, -.07)),
    (54, L0)
]
equip = [
    (0, (27, -16, -28, 77, 5, 167, 18, 3, 13)),
    (5, (32, -14, -8, 75, 15, 169, 18, 3, 13)),
    (7, (33, -13, -4.8, 73, 24, 176, 17, 3, 14)),
    (12, (31, -14, -6, 74, 16, 180, 18, 4, 13)),
    (17, (32, -15, -5, 80, 22, 177, 17, 4, 14)),
    (20, (35, -14.8, -8.4, 85, 15, 179, 17, 5, 14)),
    (24, R0)
]
lequip = [
    (0, (26, 12, -27, -29, 13, 16, 17, -8, 8, -.3)),
    (9, (35, 14, -14.8, -26, 8, 27, 17, -8, 8, -.46)),
    (16, (34, 13, -15.9, -26, 9, 25, 17, -8, 8, -.5)),
    (24, L0)
]
inspect = [
    (0, R0),
    (7, (35, -14.7, -8.1, 84, 14, 180, 17, 5, 14)),
    (22, (31, -10.7, -3.2, 92, 23, 180, 16, 5, 16)),
    (35, (29, -8.8, -2.35, 97, 25, 187, 16, 6, 16)),
    (52, (28.5, -8.1, -2.5, 99, 22, 195, 17, 7, 15)),
    (68, (29.5, -8.5, -2.25, 96, 25, 192, 17, 7, 15)),
    (88, (31, -10, -3.2, 88, 34, 169, 16, 3, 17)),
    (102, (32, -11.2, -3.55, 86, 36, 166, 15, 2, 18)),
    (115, (32, -11.8, -3.65, 87, 34, 170, 15, 3, 18)),
    (135, (35, -14.3, -8.2, 87, 16, 182, 17, 6, 14)),
    (144, R0)
]
linspect = [
    (0, L0),
    (21, (34, 14, -16.6, -23, 10, 26, 18, -8, 8, -.25)),
    (57, (35, 14, -16, -24, 8, 28, 17, -8, 9, -.35)),
    (85, (33, 15, -16, -24, 9, 30, 17, -8, 9, -.08)),
    (112, (34, 14, -16.3, -24, 10, 28, 17, -8, 8, -.19)),
    (144, L0)
]
cl['clips']['Inspect'] = dict(start=1, end=145, duration=2.4, action='A_FPArms03_KnifeInspect', fps=60, root_motion=False)


def ease(keys, t):
    """Shape-preserving Hermite avoids stops between keys on a continuous path."""
    if t <= 0:
        return keys[0][1]
    if t >= keys[-1][0]:
        return keys[-1][1]
    i = next((i for i in range(len(keys) - 1) if keys[i + 1][0] >= t))
    a, x = keys[i]
    b, y = keys[i + 1]
    dt = b - a
    u = (t - a) / dt

    def slope(k, j):
        if k == 0 or k == len(keys) - 1:
            return 0
        c, z = keys[k - 1]
        d, w = keys[k]
        e, v = keys[k + 1]
        l = (w[j] - z[j]) / (d - c)
        r = (v[j] - w[j]) / (e - d)
        return 2 * l * r / (l + r) if l * r > 0 else 0
    return tuple(((1 - u) ** 2 * ((1 + 2 * u) * p + dt * u * slope(i, j)) + u * u * ((3 - 2 * u) * q + dt * (u - 1) * slope(i + 1, j)) for j, (p, q) in enumerate(zip(x, y))))

paths = {'Inspect': (inspect, linspect), 'Slash': (slash, lslash), 'Stab': (stab, lstab), 'Equip': (equip, lequip)}


def fit_glove():
    """Solve the closed grip once in model space so the hand and handle stay together."""
    current = prop.matrix_world.copy()
    bones['weapon_socket_r'].matrix = current @ trans(Vector((-2.75, 0, -.08))) @ socket.inverted()
    refresh()
    # Carry the thumb around the far side. Each joint keeps its original length.
    targets = [(4, -3.3, 3.22), (4.05, -.4, 3.32), (3.36, 2.3, 2.48)]
    for i, point in enumerate(targets, 1):
        bone = bones[f'thumb_{i:02d}_r']
        delta = (bone.tail - bone.head).rotation_difference(prop.matrix_world @ Vector(point) - bone.head)
        pos = bone.head.copy()
        bone.matrix = trans(pos) @ delta.to_matrix().to_4x4() @ trans(-pos) @ bone.matrix
        bpy.context.view_layer.update()
    adjustments = {'index': (1, 2, -1), 'middle': (0, 2.3, -2),
                   'ring': (-1.6, 1.7, 0), 'pinky': (-5.6, -.28, -2)}
    for digit, values in adjustments.items():
        for i, degrees in enumerate(values, 1):
            b = bones[f'{digit}_{i:02d}_r']
            b.matrix_basis = b.matrix_basis @ rotate('X', -degrees)
    refresh()


# Cache the new grip in the rest action's local transforms before moving either arm.
fit_glove()
basis = {b.name: b.matrix_basis.copy() for b in bones}
model = prop.matrix_world.copy()


def candidate(kind, t):
    if kind in paths:
        r, l = (ease(keys, t) for keys in paths[kind])
    else:
        assert kind in ('Idle', 'Locomotion')
        r = list(R0)
        l = list(L0)
        if kind == 'Idle':
            wave = sin(t / 60 * 2 * pi)
            r[2] += 0.17 * wave
            r[3] += 0.4 * wave
            r[4] += 0.38 * wave
            l[2] += 0.14 * wave
            l[1] += 0.14 * wave
            l[4] += 0.4 * wave
        else:
            cycle = t / 48 * 2 * pi
            r[1] += 0.68 * sin(cycle)
            r[2] += 0.48 * sin(2 * cycle)
            r[3] += 1.7 * sin(cycle)
            r[4] += 0.9 * sin(2 * cycle)
            l[1] += 0.54 * sin(cycle)
            l[2] -= 0.55 * sin(2 * cycle)
            l[4] += 1.8 * sin(cycle)
    setpose(r, l[:9], l[9])
    if kind == 'Equip' and 6 < t < 18:
        # One turn on the attachment bone, keeping the static mesh attached.
        u = (t - 6) / 12
        rise = 4 * u * (1 - u)
        open_hand = sin(pi * u) ** 0.7
        pivot = Vector((6, 0, 0))
        start = prop.matrix_world.copy()
        q = trans(start @ pivot + Vector((11, 0, 10)) * rise) @ rotate('X', u * 360) @ start.to_quaternion().to_matrix().to_4x4() @ trans(-pivot)
        bones['weapon_socket_r'].matrix = q @ socket.inverted()
        for b in bones:
            if b.name.endswith('_r') and b.name.startswith(('thumb', 'index', 'middle', 'ring', 'pinky')):
                b.rotation_quaternion = b.rotation_quaternion.slerp(Quaternion(), open_hand * 0.72)
        refresh()


def poses(rig):
    return {b.name: rig.matrix_world @ b.matrix for b in rig.pose.bones}


def difference(a, b):
    return max(abs(a[key][i][j] - b[key][i][j]) for key in a for i in range(4) for j in range(4))


def make_action(clip, samples):
    a = bpy.data.actions.new(clip['action'])
    a.use_fake_user = True
    arm.animation_data_create().action = a
    previous = {}
    for frame, sample in enumerate(samples, 1):
        for b in bones:
            b.rotation_mode = 'QUATERNION'
            b.matrix_basis = sample[b.name]
            q = b.rotation_quaternion.copy()
            # Preserve the continuous turn across 180 degrees in the flip.
            if b.name in previous and previous[b.name].dot(q) < 0:
                q.negate()
                b.rotation_quaternion = q
            previous[b.name] = q
            for prop_name in ('location', 'rotation_quaternion', 'scale'):
                b.keyframe_insert(data_path=prop_name, frame=frame, group=b.name)
    if 'impact_frame' in clip:
        a.pose_markers.new('Impact').frame = clip['impact_frame']
    arm.animation_data_clear()
    return a


def export(a, path, end):
    # Match the pilot exporter. Frame 0 is the bind pose, outside the take.
    temp = a.copy()
    for layer in temp.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    unit = curve.data_path.endswith('.scale') or (
                        curve.data_path.endswith('.rotation_quaternion') and curve.array_index == 0)
                    curve.keyframe_points.insert(0, float(unit), options={'FAST'})
                    curve.update()
    sc.frame_start = 1
    sc.frame_end = end
    arm.animation_data_create().action = temp
    arm.animation_data.action_slot = temp.slots[0]
    sc.frame_set(0)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.export_scene.fbx(
        filepath=str(path), use_selection=True, object_types={'ARMATURE'},
        add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False,
        bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0,
        axis_forward='-Y', axis_up='Z', apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS')
    arm.animation_data_clear()
    bpy.data.actions.remove(temp)


def reimport(path):
    before = set(sc.objects)
    bpy.ops.import_scene.fbx(filepath=str(path), anim_offset=0)
    rig, = set(sc.objects) - before
    assert rig.type == 'ARMATURE' and sc.render.fps == 60
    assert set(rig.data.bones.keys()) == set(arm.data.bones.keys())
    for b in rig.data.bones:
        ref = arm.data.bones[b.name]
        assert (b.parent.name if b.parent else '') == (ref.parent.name if ref.parent else '')
        assert (rig.matrix_world @ b.head_local - arm.matrix_world @ ref.head_local).length < .01
    return rig


def points(obj):
    mesh = obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
    data = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get('co', data)
    mat = np.array(obj.matrix_world)
    return data.reshape(-1, 3) @ mat[:3, :3].T + mat[:3, 3] + np.array(origin)


def check_view(kind, tick):
    # Test the open ends of the forearms at 16:9 and 4:3 and the full prop at 16:9.
    for obj, indices, glove in rims:
        cloud = points(obj)
        if kind != 'Equip':
            p = cloud[glove]
            assert np.all((p[:, 0] > cam.data.clip_start) & (np.abs(p[:, 1]) < p[:, 0]) &
                          (np.abs(p[:, 2]) < (9 / 16) * p[:, 0])), (kind, tick, obj.name, 'glove')
        p = cloud[indices]
        assert np.all((p[:, 0] < cam.data.clip_start) | (np.abs(p[:, 1]) > p[:, 0]) |
                      (np.abs(p[:, 2]) > .75 * p[:, 0])), (kind, tick, obj.name)
    p = points(prop)
    if kind != 'Equip' or tick >= 4:
        assert np.all((p[:, 0] > cam.data.clip_start) & (np.abs(p[:, 1]) < p[:, 0]) &
                      (np.abs(p[:, 2]) < (9 / 16) * p[:, 0])), (kind, tick, 'prop')
    if kind in ('Idle', 'Locomotion'):
        assert np.all(p[:, 2] < -.04 * p[:, 0]), (kind, tick, 'reticle')


rims = []
for side in ('R', 'L'):
    obj = bpy.data.objects['SK_FPArms03_' + side]
    x = np.array([v.co.x for v in obj.data.vertices])
    glove = [v.index for v in obj.data.vertices
             if 'forearm' not in obj.vertex_groups[max(v.groups, key=lambda g: g.weight).group].name]
    rims.append((obj, np.flatnonzero(x < np.min(x) + .25), glove))

clips = cl['clips']
exports = root / 'Exports'
library = root / 'KnifeActions.blend'
actions = {}
targets = {}
arm.animation_data_clear()
for a in list(bpy.data.actions):
    bpy.data.actions.remove(a)
if args.bake:
    exports.mkdir(exist_ok=True)
for kind, clip in clips.items():
    samples = []
    targets[kind] = []
    for t in range(clip['end']):
        candidate(kind, t)
        samples.append({b.name: b.matrix_basis.copy() for b in bones})
        targets[kind].append(poses(arm))
    if args.bake:
        actions[kind] = make_action(clip, samples)
        export(actions[kind], exports / (clip['action'] + '.fbx'), clip['end'])
if args.bake:
    bpy.data.libraries.write(str(library), set(actions.values()), fake_user=True, compress=True)
    for a in actions.values():
        bpy.data.actions.remove(a)

with bpy.data.libraries.load(str(library), link=False) as (src, dst):
    dst.actions = [clip['action'] for clip in clips.values()]

for kind, clip in clips.items():
    source = bpy.data.actions[clip['action']]
    rig = reimport(exports / (clip['action'] + '.fbx'))
    take = rig.animation_data.action
    assert tuple(source.frame_range) == tuple(take.frame_range) == (1, clip['end']), (kind, tuple(take.frame_range))
    assert abs((clip['end'] - 1) / 60 - clip['duration']) < 1e-6
    if 'impact_frame' in clip:
        assert source.pose_markers['Impact'].frame == clip['impact_frame']
        assert abs((clip['impact_frame'] - 1) / 60 - clip['impact_seconds']) < 1e-6
    ref = targets['Idle'][0]
    assert difference(ref, targets[kind][-1]) < .001
    if kind != 'Equip':
        assert difference(ref, targets[kind][0]) < .001
    max_error = 0
    for t, target in enumerate(targets[kind]):
        play(kind, t + 1)
        assert difference(target, poses(arm)) < .001
        assert difference({'root': bones['root'].matrix_basis}, {'root': Matrix.Identity(4)}) < .00001
        max_error = max(max_error, difference(target, poses(rig)))
    assert max_error < .03, (kind, max_error)
    print(f'{kind}  {len(targets[kind])} frames  max matrix error {max_error:.7f}', flush=True)

    # Play the imported curves on the untouched mesh, with the original socket offset.
    arm.animation_data.action = take
    arm.animation_data.action_slot = take.slots[0]
    for t, target in enumerate(targets[kind]):
        sc.frame_set(t + 1)
        refresh()
        assert difference(target, poses(arm)) < .03, (kind, t, difference(target, poses(arm)))
        check_view(kind, t)
        stride = 1 if kind in ('Equip', 'Slash') else 2
        if out and (t % stride == 0 or t == clip['end'] - 1 or t + 1 == clip.get('impact_frame')):
            render(f'{kind}{t:03d}')
    arm.animation_data_clear()
    bpy.data.objects.remove(rig, do_unlink=True)
print('Verified', len(clips), 'clips on', len(bones), 'bones at 60 fps', flush=True)
