# K01 first-person motion

![Reimported equip flip, swing, stab and inspect](motion.gif)

![Previous and revised hold in the same camera](hold.png)

Studio review using the original ValStrike [FPArms03 KnifePilot](../../../Art/Source/Characters/FPArms03/KnifePilot/) rig, wrist weights, reposed fingers and [K01](../../../Art/Source/Weapons/Knife01/) prop. Two user screenshots and the [1:29](https://www.youtube.com/watch?v=iGmQOz3KBHo&t=89s) and [2:59](https://www.youtube.com/watch?v=iGmQOz3KBHo&t=179s) sections of the supplied video guided framing and rhythm. All poses and curves in this pass were authored on ValStrike assets. No external models, animation data or video frames were imported.

## Clips

All [six FBXs](../../../Art/Source/Characters/FPArms03/KnifeMotion/Exports/) are animation only. Four one-shots share their resting pose with two loops. Frames start at 1 and run at 60 fps. All root tracks stay fixed.

| Clip suffix | Frames | Duration | Use |
| --- | ---: | ---: | --- |
| Equip | 25 | 0.40 s | One flip and catch. The socket bone turns while the fingers release. |
| Slash | 34 | 0.55 s | Mouse 1 swing, Impact at frame 10 (0.15 s) |
| Stab | 55 | 0.90 s | Mouse 2 stab, Impact at frame 19 (0.30 s) |
| Inspect | 145 | 2.40 s | Close-up with a small forearm tilt and return |
| Idle | 61 | 1.00 s | Lower hold with breathing |
| Locomotion | 49 | 0.80 s | Lower hold with step sway |

The animated review uses the reimported curves on the pilot mesh, original socket transform, studio lights and [framing D](../knife-rifle-acceptance/README.md) at 90° horizontal FOV. The GIF samples around 30 fps with short idle intervals between actions. The reticle and captions are review overlays. The damage labels reflect existing game constants.

## Reproduce

From the repository root with Git LFS hydrated and Blender 5.2.2 LTS, check the exported clips and render the PNG sequence with the following command. Omit `--preview /tmp/k01` for checks alone. Add `--bake` after the double dash only to regenerate the action library and FBXs from [author.py](../../../Art/Source/Characters/FPArms03/KnifeMotion/author.py).

```sh
blender --background --factory-startup --threads 2 --python-exit-code 1 --python Art/Source/Characters/FPArms03/KnifeMotion/author.py -- --preview /tmp/k01
```

[KnifeActions.blend](../../../Art/Source/Characters/FPArms03/KnifeMotion/KnifeActions.blend) is an action library. Append its actions to a copy of the pilot scene and assign them to `SKEL_FPArms03`. The library contains no meshes. Keep the existing prop, weights and camera.

## Local practice build

The playtest imports this set under `/Game/Art/Characters/FPArms03/KnifeMotion` with the [local importer](../../../Art/Integration/KnifeMotion/import_motion.py). No original packages are replaced. The pilot importer still targets the older source files. The new hold curls the thumb around the far side of the handle and positions each of the four other fingers separately. The FEEL-01 revision uses the Articulated subfolder for Inspect, Slash and Stab. Each digit now has its own timing. The forearm carries the turn while the thumb stays behind the handle. The three baked actions limit the hand-forward to forearm angle to 27.5° measured on the rig. The game blends out of inspect over the first 72 ms of an attack.

The importer checks [five bone positions](../../../Art/Source/Characters/FPArms03/KnifeMotion/checkpoints.json) at each attack marker and at two points during inspect. The frame numbers in this file start at zero. Regenerating the three FBXs also requires updating the expected source hashes. Existing Unreal assets must be explicitly reimported or versioned if the poses change.

### Standalone graybox captures

[Flip](flip.png) · [Inspect](inspect.png) · [Swing](swing.png) · [Stab](stab.png) · [Pistol feedback](pistol.png) · [First shot after reload](reload-return.png)

The [FEEL-01 handoff](../../workstreams/feel-01-local.md) records the current playtest, profiling and limits.

See the [local launch handoff](../../workstreams/k01-local-playtest.md) for the controls, practice target and test scope.
