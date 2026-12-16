# Switchyard · local 2v2 playtest

Direct user goal following FEEL-01 on 2026-12-16 Europe/Berlin. Codex local integration session 01a1a6b0-8aa8-7373-b8bb-bc5506f451d4 is sole writer in `/Users/webproduktion3/.codex/worktrees/knife-motion/ValStrike` on `codex/knife-motion`, base `0ac29c9`. One local candidate only. No central board edits, other checkouts, paid jobs, publication, merges, device changes or ownership transfer. KNIFE-01-C2 and INT-ART-05-C1 remain reserved to their named owners. The practice process stays open for the player. Heavy integration runs sequentially through Scripts/with_ue_slot.py after release, with no retry on exit 75.

## First round trace and priorities

1. **Explain the live round.** Escape opens the private address and optional key form. Team assignment and possession follow join. The player waiting for the fourth client has no roster requirement on screen. The default 30 s preparation does not move the pawn. Only the preview fixtures explain why. Active play supplies four private E/G prompts, but the role, objective and result are disconnected. The rules have four decisive reasons, of which zero reach the live result via the status line. The three-second result clock is likewise missing. Give all four players the correct next step without leaking eligibility, including halftime, death, late join and a rematch.
2. **Make Site A identifiable on every approach.** [Existing observations](../../reviews/site01/REVIEW.md) identify a blind Service turn and an obscured A from Transformer. Preserve collision and the existing amber pad. Compare both views and moving silhouettes in the same scene, with HUD and ordinary FOV.
3. **Prove play under a full roster.** The current test_match.py uses two persistent clients and a temporary connection. Verify two actual clients per team, both objective results, elimination, clean resets, swap, disconnect recovery and rematch. Carry the prior feel improvements into match play, address airborne crouch drift and verify remote animation, feedback and frame pacing. This trace is a source review, not human acceptance.

## PLAY-03 · live round feedback

Own this brief, docs/workstreams/switchyard-local.md and these local paths under Source/ValStrike
- Match/VSMatchGameMode.cpp and Match/VSMatchGameState.h for presentation-only state publication and the round deadline
- Match/VSMatchPlayerController.cpp and VSMatchHUDData.h for the read-only adapter
- UI/Round/VSRoundHUDPresentation.{cpp,h}, UI/Round/VSRoundHUDPresentationTests.cpp, UI/Round/VSRoundHUDPreview.cpp and VSHUD.cpp for role, status, result, input hints and layout

Rules, server decisions, eligibility, team allocation, menus, bindings, content and unrelated smokes are read-only. Complete when real server data explains the roster, role, objective, result and next step, with correct privacy and phase resets. V2 integration uses the existing ValStrike.UI.RoundPresentation test and Tests/UI/Round/preview_round_hud.py on Site01 at both sizes, then checks live clients. New cases cover the missing roster, reason and halftime transitions in the existing test. Record evidence and risks in one local handoff. Subsequent packages require scoped paths before implementation.

## SITE-02 · Switchyard landmarks and baseline

The player requested switching now, then reopening practice after testing. Own only Presentation/VSSite01PresentationSubsystem.{h,cpp} under Source/ValStrike, local Saved/Tests/Switchyard evidence, and docs/assets/switchyard-local for selected captures. The first timing pass records the last FEEL-01 binary before the combined build. V2 check compares the same raw Mac game launch, 1280 × 720, TAA, three fixed starting views plus movement and equipment input, excluding setup and screenshots. Keep in-game lighting unless the matched frames identify a specific problem.

Use Site01 game-only, nonblocking visuals, no tick, navigation, shadow, level writes or new dependencies. Adapt the project's own ART-06 placements and palette (3bf57e8, Art/Source/Environment/Signage01) with original geometric markings, existing engine primitives and project materials. Preserve the authored pad, collision, role starts, all native content and all other maps. Complete when both approaches point to A, the transformer and split are recognizable as distinct landmarks, and the matched views and cost are reviewed.

## NET-2V2 · complete the private loop

Own Scripts/test_match.py, Tests/Match/test_match_runner.py and Match/Tests/VSMatchSmoke.cpp under Source/ValStrike for an opt-in --two-vs-two scenario within the existing runner. Existing default two-client scenario, owned C2/INT-ART-05 checks, gameplay rules, timing presets and login limits remain untouched. Reuse the runner contract tests with focused cases for the new five-report requirement, role identities and cross-client round evidence. V3 local integration uses one server plus four real clients. All must see six distinct rounds and agree on the results and role swap. Exercise both objective outcomes through client input, elimination, death, fresh pawns, real client rematch and a carrier disconnect/rejoin. Observe action feedback during active play without changing gameplay to satisfy the fixture. Document accelerated development timings, scripted placements and any injected damage, remaining team, packaged and second-machine gates.

## FEEL-02 · reversible airborne tuck

Own VSCharacterMovementComponent.{h,cpp}, Presentation/VSViewmodelMotion.h, Presentation/VSWeaponPresentationComponent.cpp, Presentation/VSKnifePresentationComponent.cpp and Tests/VSMovementSmoke.cpp under Source/ValStrike, plus Scripts/test_movement.py and Tests/{Presentation/rifle_presentation_state_test.cpp,Movement/test_movement_runner.py}. Existing crouch shortens the capsule by 32 cm and sweeps down up to 10 cm during free fall. An aerial release expands at the lower center, compounding the offset with each tap. Undo only the swept portion when a standing capsule fits. Preserve immediate input, floor and eye rules, 22 cm gain, no velocity boost and simulated-proxy behavior. The packed correction carries server stance and its measured offset only on a correction, so client replay starts from the corrected geometry. Both sides need the same build. No new RPC or player-supplied offset. Add a bounded first-person hand response with no aim shift.

V3 reuses movement, combat and full roster checks. Extend the movement smoke with a second midair tuck and release where a single tap previously went unobserved, compare the released capsule against the ballistic arc on server and owner, and cover the representation in existing runner tests. Record any simulated network limitations separately.

## AUDIO-02 · audible objective transitions

Own Source/ValStrike/Audio/VSGameplayAudioState.h, VSGameplayAudioSubsystem.{h,cpp} there and Tests/Audio/gameplay_audio_state_test.cpp. Reuse the spatial objective voice and existing placeholder generator with original short motifs for floor drop, retrieval and detonation. The existing accelerating cue must stop on round end even if elimination leaves the device in the planted state. Initial replication, resets and duplicate snapshots stay silent. V1 deterministic observation and waveform checks plus combined compilation. No device change, speaker acceptance or new recorded assets.

## NET-2V2 / SITE-02 · first runtime corrections

56a2d94, Saved/Tests/Match/20261216T205815Z_2ddc07. The server dropped to 13.4–16.4 Hz with 1–2 ms busy time and cancelled holds when the interval between audits exceeded 100 ms. A process sample observed most main-thread time in the engine's frame limiter sleep. Own Source/ValStrike/Server/VSServerSubsystem.{h,cpp} to request precise macOS timers only during occupied dedicated sessions. Release on empty and shutdown. Retain the tick cap and existing continuity, scoring and request validation. In the NET-2V2 fixture name the roles explicitly for camera staging. Fix the two unflagged instanced materials in the SITE-02 code with the already working engine enamel, preserving original kit colours and native assets. V3 repeat the affected 2v2 pass and inspect matched frames and timing. No settings changes outside these processes.

## NET-2V2 / PLAY-03 · rematch evidence and D01

39c6390, Saved/Tests/Match/20261216T210153Z_a1b8a1. Full match results agreed and server records a reconnect. The reconnect proof lacks three cancelled histories. Headless clients can skip a narrow simulated press between ticks. Make each test action edge persist until delivered, require all four cancellation histories before disconnect and all three on return. Dead pawns also sent repeated expired moves (110 with timestamps matching the two first eliminations). Stop submitting movement only from a locally dead pawn in VSCharacterMovementComponent.{h,cpp}. Retain server gates and reset behavior. Update the NET-2V2 fixture and V3 evidence accordingly.

The moving view shows a grey cube trailing the carrier with mirrored text. Own Source/ValStrike/Match/VSMatchObjective.{h,cpp} for local rendering of the existing original D01 at native scale with state materials and a readable floor label. Follow the visible carrier locally without changing replicated root, server position, interaction ranges or collision. Preserve supplied mesh overrides. Source and palette provenance in docs/assets/device01/MANIFEST.md. Recheck 2v2, rematch motion, death and objective state, with no content edits.

## FEEL-02 · macOS movement evidence

The 5e2197c movement run with typical emulation missed the 80 ms jump window entirely. The driver went straight from t=42.198 to 42.313 and was running at roughly 10 Hz despite a 60 Hz cap. In the existing VSMovementSmoke.cpp only, request precise timers for the lifetime of the two Mac headless test clients and release on shutdown. No live client or server change. Retain all movement inputs, tolerances and packet settings. Rebuild and repeat the failed movement check. Other combined evidence remains on 5e2197c.

## SET-05 · ordinary private session

The existing Tests/Playtest/run_session.py host launches at most two local clients and its default match starts after two arrivals. Own this file and Tests/Playtest/test_session.py locally. Add opt-in --two-vs-two for Site01 match hosts to wait for both full teams with normal timings. Permit four local clients only with this option and bind that case to loopback. Keep the existing one/two-client defaults, native preflight, map restrictions, log checks and cleanup. No rules or native changes. Reuse session tests for flag confinement and the existing V3 launcher for four headless local joins. Record proof separately from the six-round scripted test.
