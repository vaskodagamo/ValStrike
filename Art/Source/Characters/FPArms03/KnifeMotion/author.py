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


def move(side, hand_pose, axis, roll=None):
    """Preserve forearm length and carry wrist roll through the forearm."""
    name = 'forearm_' + side
    hn = 'hand_' + side
    hand_data = arm.data.bones[hn].matrix_local
    z = (hand_pose @ hand_data.inverted()).to_3x3() @ Vector((0, 0, 1))
    u = Vector(axis).normalized()
    if roll is not None and side == 'r':
        # Move the elbow with the arm when the hand would overextend.
        forward = (hand_pose @ hand_data.inverted()).to_3x3() @ Vector((1, 0, 0))
        bend = u.angle(forward)
        if bend > radians(27.5):
            u = u.slerp(forward.normalized(), 1 - radians(27.5) / bend)
    v = z.cross(u).normalized()
    span = (rest[name].translation - rest[hn].translation).length
    elbow = hand_pose.translation - span * u
    ref = arm.data.bones[name].matrix_local
    m = Matrix((u, v, u.cross(v))).transposed().to_4x4()
    bones[name].matrix = trans(elbow) @ m @ trans(-ref.translation) @ ref
    bpy.context.view_layer.update()
    if roll:
        # Keep the distal twist and wrist in place. The elbow follows part of the roll.
        distal = bones['forearm_twist_' + side]
        saved = distal.matrix.copy()
        delta = Matrix.Rotation(radians(-.45 * roll), 4, u)
        bones[name].matrix = trans(elbow) @ delta @ trans(-elbow) @ bones[name].matrix
        bpy.context.view_layer.update()
        distal.matrix = saved
        bpy.context.view_layer.update()
    bones[hn].matrix = hand_pose
    bpy.context.view_layer.update()


def setpose(r, l, curl=0, articulate=False):
    reset()
    center = Vector(r[:3]) - origin
    frame = trans(center) @ orient(*r[3:6])
    hp = frame @ model.inverted() @ rest['hand_r']
    move('r', hp, r[6:], r[5] - R0[5] if articulate else None)
    hl = trans(Vector(l[:3]) - origin) @ orient(*l[3:6]) @ arm.data.bones['hand_l'].matrix_local.to_quaternion().to_matrix().to_4x4()
    move('l', hl, l[6:], l[5] - L0[5] if articulate else None)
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
    (3, (33.5, -17.5, -7, 77, 16, 177, 17, 3, 14)),
    (5, (33.8, -18.1, -5.3, 76, 11, 171, 17, 3, 14)),
    (9, (37, -13.6, -2.35, 91, -3, 165, 17, 7, 13)),
    (13, (38, -5.4, -2.6, 105, -6, 165, 16, 11, 13)),
    (16, (36.5, -3.4, -3.35, 110, -4, 170, 15, 12, 12)),
    (21, (33.5, -7.3, -5, 102, 6, 179, 16, 10, 12)),
    (29, (34.7, -14.4, -8.35, 85, 15, 183, 17, 6, 14)),
    (33, R0)
]
stab = [
    (0, R0),
    (5, (33.5, -16.3, -7.6, 81, 16, 180, 17, 4, 14)),
    (9, (31.7, -17.8, -6.8, 70, 18, 176, 17, 2, 15)),
    (12, (33.3, -16.6, -5.8, 58, 16, 174, 16, 1, 17)),
    (15, (39.5, -13.1, -4.1, 49, 12, 169, 15, 6, 19)),
    (18, (46, -10.6, -3.35, 42, 9, 164, 13, 10, 21)),
    (20, (47, -10, -3.55, 40, 8, 162, 13, 10, 21)),
    (24, (44.8, -10.4, -4.75, 41, 8, 163, 13, 9, 21)),
    (31, (38.3, -12.2, -6.4, 52, 10, 170, 15, 5, 19)),
    (41, (33.7, -14.9, -7.4, 74, 16, 179, 16, 4, 15)),
    (49, (34.8, -14.2, -8.25, 87, 15, 183, 17, 6, 14)),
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
    (25, (33, 19.8, -13.55, -22, 4, 43, 17, -9, 11, .48)),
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
    (8, (34, -14.7, -8.5, 84, 13, 181, 17, 5, 14)),
    (23, (31.5, -10.5, -4.55, 90, 20, 177, 17, 5, 15)),
    (36, (29.6, -8, -2.8, 95, 25, 181, 16, 6, 16)),
    (55, (29.3, -7.4, -2.9, 97, 23, 188, 16, 7, 16)),
    (70, (30, -8.2, -3.2, 95, 22, 189, 16, 6, 16)),
    (88, (32.4, -11.5, -4.3, 85, 26, 179, 16, 3, 17)),
    (103, (33, -12.3, -4, 81, 27, 173, 16, 2, 17)),
    (114, (33, -12.4, -4.25, 82, 26, 173, 16, 2, 17)),
    (132, (34.7, -14.1, -8.35, 87, 14, 181, 17, 6, 14)),
    (144, R0)
]
linspect = [
    (0, L0),
    (21, (34, 14, -15.8, -23, 10, 26, 18, -8, 8, -.25)),
    (57, (35, 13, -14.6, -25, 10, 23, 17, -8, 9, -.6)),
    (85, (34, 15, -15.7, -24, 9, 30, 17, -8, 9, -.08)),
    (112, (34, 14, -15.8, -24, 10, 28, 17, -8, 8, -.19)),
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


# Positive values relax the fitted grasp. Each digit takes up tension in turn.
pressure = {
    'Slash': [(0, (0,)), (3, (1.5,)), (8, (-2,)), (13, (-1.6,)), (22, (4,)), (30, (0,))],
    'Stab': [(0, (0,)), (6, (3,)), (14, (-1.8,)), (22, (-2,)), (34, (4.5,)), (50, (0,))],
    'Inspect': [(0, (0,)), (10, (-1,)), (34, (7,)), (51, (4,)), (71, (1,)),
                (96, (6,)), (110, (3,)), (126, (-1,)), (140, (0,))]
}


def articulate_hands(kind, t, curl):
    # Offset from the fitted basis, never release the attachment or cross the thumb.
    for digit, delay, weight in [('index', 0, .8), ('middle', .65, .26),
                                 ('ring', 1.2, .5), ('pinky', 2, 1.25), ('thumb', .8, .14)]:
        slack = ease(pressure[kind], t - delay)[0] * weight
        if kind == 'Inspect' and digit == 'index':
            slack += ease([(0, (0,)), (27, (5,)), (49, (0,)), (144, (0,))], t)[0]
        # Lead with the little finger on the free hand. Fade the delay at the loop seam.
        lag = ease(paths[kind][1], t - (2 - delay) * 1.35)[9] - curl
        lag *= min(1, (paths[kind][1][-1][0] - t) / 4)
        for i, share in enumerate((.42, 1, .58), 1):
            right = bones[f'{digit}_{i:02d}_r']
            right.matrix_basis = right.matrix_basis @ rotate('X', slack * share)
            left = bones[f'{digit}_{i:02d}_l']
            flex = (curl - L0[9]) * 5 if digit == 'thumb' else lag * 17
            left.matrix_basis = left.matrix_basis @ rotate('X', -flex * share)
    refresh()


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
    setpose(r, l[:9], l[9], kind in pressure)
    if kind in pressure:
        articulate_hands(kind, t, l[9])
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
        if kind in pressure:
            forward = (bones['hand_r'].matrix @ arm.data.bones['hand_r'].matrix_local.inverted()).to_3x3() @ Vector((1, 0, 0))
            axis = bones['hand_r'].head - bones['forearm_r'].head
            assert forward.angle(axis) <= radians(27.51), (kind, t, 'wrist')
        samples.append({b.name: b.matrix_basis.copy() for b in bones})
        targets[kind].append(poses(arm))
    if args.bake:
        actions[kind] = make_action(clip, samples)
        path = exports / (clip['action'] + '.fbx')
        if kind in pressure or not path.exists():
            export(actions[kind], path, clip['end'])
if args.bake:
    # Component-space checkpoints catch stale native clips even when their lengths match.
    checks = {}
    for kind, tick in [('Inspect', 34), ('Inspect', 103), ('Slash', 9), ('Stab', 18)]:
        row = checks.setdefault(kind, {})
        row[tick] = {}
        for bone in ('hand_r', 'index_03_r', 'pinky_03_r', 'thumb_03_r', 'hand_l'):
            x, y, z = targets[kind][tick][bone].translation
            row[tick][bone] = [round(v, 4) for v in (x, -y, z)]
    (root / 'checkpoints.json').write_text(json.dumps(checks, indent=2) + '\n')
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
