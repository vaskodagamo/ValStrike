# K01 first-person motion

![Reimported equip flip, swing, stab and inspect](motion.gif)

![Previous and revised hold in the same camera](hold.png)

Studio review using the original ValStrike [FPArms03 KnifePilot](../../../Art/Source/Characters/FPArms03/KnifePilot/) rig, wrist weights, fitted fingers and [K01](../../../Art/Source/Weapons/Knife01/) prop. Two user screenshots and the [1:29](https://www.youtube.com/watch?v=iGmQOz3KBHo&t=89s) and [2:59](https://www.youtube.com/watch?v=iGmQOz3KBHo&t=179s) sections of the supplied video guided framing and rhythm. All poses and curves in this pass were authored on ValStrike assets. No external models, animation data or video frames were imported.

## Clips

All [six FBXs](../../../Art/Source/Characters/FPArms03/KnifeMotion/Exports/) are animation only. Four one-shots share their resting pose with two loops. Frames start at 1 and run at 60 fps. All root tracks stay fixed.

| Clip suffix | Frames | Duration | Use |
| --- | ---: | ---: | --- |
| Equip | 25 | 0.40 s | One flip and catch. The socket bone turns while the fingers release. |
| Slash | 34 | 0.55 s | Mouse 1 swing, Impact at frame 10 (0.15 s) |
| Stab | 55 | 0.90 s | Mouse 2 stab, Impact at frame 19 (0.30 s) |
| Inspect | 145 | 2.40 s | New cosmetic action with a close view of each side |
| Idle | 61 | 1.00 s | Lower hold with breathing |
| Locomotion | 49 | 0.80 s | Lower hold with step sway |

The animated review uses the reimported curves on the pilot mesh, original socket transform, studio lights and [framing D](../knife-rifle-acceptance/README.md) at 90° horizontal FOV. The GIF samples around 30 fps with short idle intervals between actions. The reticle and captions are review overlays. The damage labels reflect existing game constants.

## Reproduce

From the repository root with Git LFS hydrated and Blender 5.2.2 LTS, check the exported clips and render the PNG sequence with the following command. Omit `--preview /tmp/k01` for checks alone. Add `--bake` after the double dash only to regenerate the action library and FBXs from [author.py](../../../Art/Source/Characters/FPArms03/KnifeMotion/author.py).

```sh
blender --background --factory-startup --threads 2 --python-exit-code 1 --python Art/Source/Characters/FPArms03/KnifeMotion/author.py -- --preview /tmp/k01
```

[KnifeActions.blend](../../../Art/Source/Characters/FPArms03/KnifeMotion/KnifeActions.blend) is an action library. Append its actions to a copy of the pilot scene and assign them to `SKEL_FPArms03`. The library contains no meshes. Keep the existing prop, weights and camera.

## Native handoff

The integration owner should reimport the five matching `A_FPArms03_Knife*` tracks and add `A_FPArms03_KnifeInspect` alongside them in `/Game/Art/Characters/FPArms03/Animations` on the existing pilot skeleton. Retain the single Impact marker on each attack at the times above. Verify the animated `weapon_socket_r` bone survives compression and the prop keeps the same socket offset. The full pilot importer still targets the older source files.

Inspect needs an input and local one-shot playback. The standalone preview uses F. Let attacks and switching interrupt it, clear it on loss of first-person control or death and return to the correct movement loop. Keep it separate from gameplay attack requests. Native import, binding and runtime review remain pending.
