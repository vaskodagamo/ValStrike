# ART-29 character motion handoff

**2026-12-16 · Implementation ready · Unreal verification pending**

Local [user-requested pass](../tasks/art/ART-29-character-motion.md) on `codex/art29-character-motion`, implementation `3babdf3101179a9d78f2753e06eae0c4da856939` from `d3eca87`. No PR or merge.

- [First-person comparison and motion loop](../assets/character-motion/README.md). Fitted the existing gloves to both views. Added breathing, step sway and eased transitions. The pistol now uses moving legs. Both holds share speed-blended strides, torso turns and paired shoulder motion. Fitted world props stay attached. No edits to native packages, gameplay, network state, camera or knife clips.
- Blender 5.2.2 LTS read back both 36-bone tables with maximum joint error below 0.00001 cm. Inspected both sides, the first-person view and lowered framing. Reconstructed the gait from source poses and checked hand spacing. Over 25 walk samples the lowest point of the skin was −0.23 to +0.82 cm relative to the rig floor. These are studio measurements.
- Passed both focused C++17 checks in `Tests/Presentation` (47 state and 18 flash assertions), 12 Python presentation-runner tests, `git diff --check` and `Scripts.check_playtest.validate_assets` for both maps (139 native files). These checks do not compile the Unreal components.
- Art lead to review, then integration to build the combined candidate with the reserved engine slot. Check owner and observer framing, glove clipping and visibility on switches, reload, death and respawn, plus diagonal and backward foot slide. Hands keep their grip through reload. Dedicated crouch, jump and per-finger reload animation remain open. No editor, multiplayer, packaged or performance acceptance in this pass.
