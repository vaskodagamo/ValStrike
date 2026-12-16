# Character motion review

These are Blender 5.2.2 LTS studio previews with the project's original models and materials. In-game lighting, clipping and animation timing still need Unreal review.

## Movement

![Previous fixed pistol pose, new pistol walk and rifle run in place](locomotion.gif)

The previous pistol pose stayed fixed during movement. The two moving panels use the UrbanEntry01 source rig and the existing R02 walk and run tracks. The source preview reconstructs the C++ leg blend, pelvis height, spine turn and lean in Blender. It samples 25 walk poses and 15 run poses for a 75-frame loop at approximately 24 fps. The run is shifted by a tenth of a cycle to align footfalls. The camera stays fixed so the gait is visible in place.

## First person

Each row shows the previous camera transform and the new pose read back from the generated table. Both use a 90° horizontal field of view, 16:9 framing and the same lighting.

| Previous | Updated |
| --- | --- |
| ![Rifle before](art29_rifle_bare.png) | ![Rifle with arms](art29_rifle_view.png) |
| ![Pistol before](art29_pistol_bare.png) | ![Pistol with arms](art29_pistol_view.png) |

| Source pose | Near side | Reverse side |
| --- | --- | --- |
| [Rifle](art29_rifle_source.png) | [Glove](art29_rifle_near.png) | [Reverse](art29_rifle_reverse.png) · [Other hand](art29_rifle_support.png) |
| [Pistol](art29_pistol_source.png) | [Glove](art29_pistol_near.png) | [Reverse](art29_pistol_reverse.png) |

To regenerate the first-person poses and stills from the hydrated source files, run the following command at the repository root. It rewrites `VSFirearmPoses.inl` and the PNGs.

```sh
blender --background --factory-startup --threads 2 --python-exit-code 1 --python Art/Source/Characters/FPArms03/FirearmPoses/prepare.py -- --compare --contacts
```

[FPArms03](../../../Art/Source/Characters/FPArms03/) provides the existing poses and the arms mesh used by the knife. The preview uses [R02](../../../Art/Source/Weapons/Rifle02/), [P02](../../../Art/Source/Weapons/Pistol02/) and [UrbanEntry01](../../../Art/Source/Characters/UrbanEntry01/) from the same revision. No mesh, texture, scale or native package edits were required.
