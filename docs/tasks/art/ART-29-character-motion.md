# ART-29 — Character and viewmodel polish

The user directly requested improvements to assets and animations on 2026-12-16. This local pass covers PLAY-02 and ART-05. The Codex character artist in chat `01a1a6b0-8aa8-7373-b8bb-bc5506f451d4` prepared it on `codex/art29-character-motion` at `/Users/webproduktion3/.codex/worktrees/art29-character-motion/ValStrike`, from `d3eca87d35f69aea0c7687349492a67791586158`.

The stopping point is a reviewable local presentation change. Show the existing FPArms03 hands with both firearm models, add restrained motion to the first-person assembly, keep remote models attached through transitions, and restore moving legs under the pistol pose with smoother firearm locomotion. Preserve original models, skinning, shading and scale. The existing camera, gameplay, network state, knife work and all native binaries are read-only.

Exclusive edits are this brief, `Source/ValStrike/Presentation/VSCharacterPresentationComponent.*`, `VSWeaponPresentationComponent.*`, new `VSFirearm*` presentation files in that directory, `Art/Source/Characters/FPArms03/FirearmPoses/`, `docs/assets/character-motion/` and `docs/workstreams/art29-character-motion.md`. Reference the merged ART-24/26 hands and ART-23/28 character clips. No Meshy jobs or credits.

V1 source review uses Blender previews, pose readback, the existing focused presentation checks and diff inspection. Record the result in [the art handoff](../../workstreams/art29-character-motion.md). Integration owns the Unreal build and rendered client/observer verification. The user controls publication and merge.
