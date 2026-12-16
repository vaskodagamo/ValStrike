"""One-off K01 animation-only import for the local playtest. Existing assets are read only."""
import json
import math
from pathlib import Path
import runpy
import traceback

import unreal

root = Path(__file__).resolve().parents[3]
pilot = runpy.run_path(str(root / 'Art/Integration/KnifePilot01/import_knife.py'))
require = pilot['require']
arms = pilot['ARMS']
exports = 'Art/Source/Characters/FPArms03/KnifeMotion/Exports'
expected = {
    "Equip": "27e24115587a145e61e13ff3649e9eb1fc641c6490b6e91fe566ea1dece3f15f",
    "Idle": "e7e150faab22caa6980ea69f30ba615ee2df950f5f31d42ed5e9f4fa4fac1480",
    "Inspect": "75fc0c3d4859f3a9aa1f8b13ac4765a854786046826804968e3ff4b202073837",
    "Locomotion": "6509da398b6ad59ffb9c423d86ac514a32973410bde9605261f9a699af78af40",
    "Slash": "a79da2fcccf1b2654949646883d1e78381ceeb34137fcebf51f0cced0657bca2",
    "Stab": "5641c30b2d282a3fb7ecdecaf5bc972a1a6c9fa419985aa13850bcd7e6e8e360"
}


def main():
    spec = json.loads((root / 'docs/assets/fparms03/knife-pilot/animation-contract.json').read_text())['clips']
    spec['Inspect'] = dict(action='A_FPArms03_KnifeInspect', duration=2.4, end=145)
    # Both the poseable firearm hands and the knife use this same surface.
    material = unreal.load_asset(arms + '/Materials/M_VS_FPArms03')
    require(isinstance(material, unreal.Material), 'FPArms03 material missing')
    if not material.get_editor_property('used_with_skeletal_mesh'):
        material.set_editor_property('used_with_skeletal_mesh', True)
        require(not unreal.MaterialEditingLibrary.recompile_material(material), 'FPArms03 shader compile failed')
    pilot['save'](material, 'FPArms03 skeletal usage')
    require(material.get_editor_property('used_with_skeletal_mesh'), 'Missing skeletal mesh usage')
    mesh = unreal.load_asset(arms + '/SK_FPArms03_KnifePilot')
    require(mesh.get_editor_property('materials')[0].get_editor_property('material_interface') == material,
            'Pilot mesh uses unexpected material')
    unreal.log('K01_HANDS_SKELETAL_OK')
    skeleton = mesh.get_editor_property('skeleton')
    library = unreal.AnimationLibrary
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    clips = {}
    for kind, details in spec.items():
        name = details['action']
        rel = f'{exports}/{name}.fbx'
        path = f'{arms}/KnifeMotion/{name}'
        require(pilot['digest'](root / rel) == expected[kind], f'Source mismatch {name}')
        impact = details.get('impact_seconds')
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            anim = unreal.load_asset(path)
        else:
            anim = pilot['import_clip'](rel, path, skeleton, impact)
        require(anim.get_editor_property('skeleton') == skeleton, f'Skeleton mismatch {name}')
        require(not anim.get_editor_property('enable_root_motion'), f'Root motion {name}')
        times = [round(m.get_editor_property('time'), 4) for m in library.get_animation_sync_markers(anim)]
        require(times == ([] if impact is None else [impact]), f'Impact {name} {times}')
        count = library.get_num_frames(anim)
        require(count == details['end'] - 1, f'Sampling {name} {count}')
        require(abs(anim.get_play_length() - details['duration']) < .002, f'Duration {name}')
        clips[kind] = anim
        unreal.log(f'K01_READY {path} frames={count+1} markers={times}')
    def local(kind, frame):
        t = library.get_bone_pose_for_frame(clips[kind], 'weapon_socket_r', frame, False)
        return pilot['xyz'](t.translation)
    reference = local('Idle', 0)
    for kind, anim in clips.items():
        require(math.dist(reference, local(kind, library.get_num_frames(anim))) < .01, f'Grip {kind}')
    require(math.dist(reference, local('Equip', 12)) > 5, 'Missing animated flip')
    unreal.log('K01_PLAYTEST_IMPORT_OK')


if __name__ == '__main__':
    try:
        main()
    except Exception:
        unreal.log_error('K01_PLAYTEST_IMPORT_FAILED ' + traceback.format_exc())
    finally:
        unreal.SystemLibrary.quit_editor()
