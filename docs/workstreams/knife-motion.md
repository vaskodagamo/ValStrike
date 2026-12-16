# KNIFE-01 first-person motion handoff

**2026-12-16 · Art source ready · Unreal verification pending**

[User assignment](../tasks/art/KNIFE-01-motion.md) on local `codex/knife-motion`, implementation `579b4fb5e1931b3fa6ffff97dfb77dbb3d7809a5` from ART-29 `153b37f`. No push, PR or merge.

- [Comparison, exports and reproduction](../assets/knife-motion/README.md). Revised wrist and off hand, equip flip, Mouse 1 swing, Mouse 2 stab, new inspect, matching idle and movement loops. Existing assets, game code, attack selection, damage and camera are untouched.
- Blender 5.2.2 LTS reopened the action library and reimported every FBX. Across 369 samples on 39 bones at 60 fps, maximum pose matrix element error was below 0.00003. Checked hierarchy, root, duration, markers, endpoints, 16:9 glove and prop bounds outside equip entry, rest and movement reticle clearance and 16:9 / 4:3 forearm ends. Inspected rendered reimports, decoded the GIF and exercised the standalone review controls. Staged diff passed whitespace checks.
- Integration owns animation-only import and in-engine review in a scheduled batch. Check compression of the turning socket, grip at the catch, marker alignment, movement transitions and framing. Gameplay and presentation owners need to bind and play the interruptible local inspect action. F is a preview choice. No native build, Unreal preview, network or package verification in this pass.
