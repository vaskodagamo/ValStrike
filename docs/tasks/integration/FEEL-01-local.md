# FEEL-01 · local first-person playtest
2026-12-16 Europe/Berlin. Direct user continuation of K01. Sole writer and local integration owner Codex 01a1a6b0-8aa8-7373-b8bb-bc5506f451d4 in codex/knife-motion at d1043d2, /Users/webproduktion3/.codex/worktrees/knife-motion/ValStrike. No publication or merge.

Preserve approved hold, flip, input bindings, timing, damage, movement limits, original assets and authority. Rework inspect and both attacks with articulated fingers, smoother arm arcs and transitions. Improve local fire response, accepted shot feedback, acceleration, braking and grounded gait. No map changes.

Exclusive local files are this brief, docs/workstreams/feel-01-local.md, docs/assets/knife-motion, Art/Source/Characters/FPArms03/KnifeMotion, Art/Integration/KnifeMotion, Content/Art/Characters/FPArms03/KnifeMotion/Articulated, Config/DefaultInput.ini, and the following under Source/ValStrike
- VSCharacter.cpp, VSCharacterMovementComponent.{h,cpp}, VSMovementRules.h
- Presentation/VSKnifePresentationComponent.{h,cpp}, VSWeaponPresentationComponent.{h,cpp}, VSRiflePresentationState.h, VSViewmodelMotion.h
- Combat/VSWeaponComponent.{h,cpp}, VSFireRequestRules.h, VSRecoilRules.h and Effects/VSShotEffectsSubsystem.{h,cpp}
- Corresponding focused existing rules tests under Tests/{Movement,Presentation,Weapons,Effects} in the project root.

Completion requires focused checks, baked curve and framing verification, native import, Mac Editor build and standalone graybox with a practice target. Use the single shared Unreal slot sequentially for each heavy job. Report verification limits and local evidence separately from multiplayer and packaged acceptance. No shared smoke, frozen pilot, or central status changes.
