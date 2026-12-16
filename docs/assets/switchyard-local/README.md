# ValStrike · Switchyard

**Site01 · private 2v2 · Mac Development Editor · 16 December 2026**

![The driver moves through A during the rematch. The device is visible on the carrier's back.](driver_motion.png)

Find the amber pad under the **A**. Attackers bring the device there, defenders keep it clear. Teams trade roles after round three. Six rounds decide the match. A tie is possible. Press **Enter** at the result to request a rematch.

## Controls

| In play | Action |
| --- | --- |
| Mouse · W A S D | Look and move |
| Left Shift · Left Ctrl · Space | Hold to walk, hold to crouch, jump |
| 1 · 2 · 3 · Q | Rifle, pistol, knife with equip flip, previous slot |
| Knife equipped | F inspects, left click swings, right click makes the slower, stronger attack. Attacking interrupts inspect. |
| Firearm equipped | Left click fires, R reloads |
| B during preparation | Toggle buy menu. Inside the menu, 1 buys a pistol and 2 buys a rifle. |
| G · E | Drop the device, tap E to retrieve it, hold E at the prompt to plant or defuse. Release to cancel. |
| Tab · Esc | Hold for scoreboard, open the session menu for private join, resume, disconnect or quit |
| Left click while spectating · Enter at match end | Cycle eligible teammates, request rematch |

[Knife clips and the fitted hand pose](../knife-motion/README.md) · [First-round trace and ranked issues](../../tasks/integration/SWITCHYARD-local.md) · [Verification handoff](../../workstreams/switchyard-local.md)

## Play locally

Use this checkout with its LFS assets and the same build on all peers. The client prediction correction now carries stance information. Use one command at a time from the project root after closing any existing practice window. If the slot is busy, leave it with its current owner. See [setup](../../SETUP.md) for toolchain details.

```sh
export UE_ROOT="$HOME/UE_5.8/UE_5.8"
EDITOR_BIN="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
```

The local candidate is built. For a fresh checkout with Xcode 26.1.1 and UE 5.8.4, build once.

```sh
python3 Scripts/with_ue_slot.py -- python3 Scripts/ue.py --engine "$UE_ROOT" build --target Editor --platform Mac
```

**Single-player practice** opens the graybox at 1280 × 720 with a stationary target that returns after two seconds. This is the interactive session restored for the player.

```sh
python3 Scripts/with_ue_slot.py -- "$EDITOR_BIN" "$PWD/ValStrike.uproject" \
  '/Game/Maps/VS_Graybox?game=/Script/ValStrike.VSGameMode' -game -VSPracticeTarget \
  -windowed -ResX=1280 -ResY=720 -NoSplash -NoP4 -ExecCmds="r.AntiAliasingMethod 2"
```

**Private rehearsal on one Mac** launches a loopback-only server with four local clients. Each window is a separate player, with one receiving keyboard focus at a time. This mode supplies no bots. Ctrl-C in the launching terminal stops this session. The verified startup check added `--headless-clients --duration-seconds 35`. Rendering four windows together has no performance result here.

```sh
python3 Scripts/with_ue_slot.py -- python3 Tests/Playtest/run_session.py --engine "$UE_ROOT" \
  host --mode match --map site01 --two-vs-two --clients 4 --port 7861
```

For four people on a **trusted private LAN**, use the same host command with `--clients 1`. On each other Mac use the [join procedure](../../playtest/MAC_LAN.md) with the host's LAN address and port 7861. This host configuration listens on the network and uses open admission. Multi-Mac play remains unverified. The first four players are assigned in turn. Preparation starts on the fourth join and lasts 30 seconds. Live rounds last up to 90 seconds, with a 3-second plant, 30-second countdown and 5-second defuse.

**Automated six-round replay** launches the local scripted scenario with a visible driver, three headless peers, a dedicated Editor server and automatic cleanup. This uses accelerated development timers.

```sh
python3 Scripts/with_ue_slot.py -- python3 Scripts/test_match.py --engine "$UE_ROOT" \
  --two-vs-two --render-driver --timeout 165
```

## Site01 route changes

Native game screenshots at the same three camera starts. Service now signals the blind turn. A stands above the approach to the amber pad. Transformer 02 uses a dark cap, louvres and a high-contrast numeral. The existing sunlight, shadow exposure, map, collision and sight lines are unchanged. The markings use original geometric shapes with the project’s ART-06 placements and palette from `3bf57e8`, Unreal basic shapes, text and material. The carried object uses the original [D01](../device01/MANIFEST.md).

| Approach | FEEL-01 | Switchyard |
| --- | --- | --- |
| Service 03 | ![Unmarked Service](service-Before.png) | ![Service direction sign](service-After.png) |
| Exit to A | ![Approach without the site identifier](exit-Before.png) | ![A above the pad](exit-After.png) |
| Transformer 02 | ![Plain teal block](transformer-Before.png) | ![Numbered transformer](transformer-After.png) |

## What the clients saw

These are unedited frames from the scripted 4–2 match and its rematch. The first preparation image caught temporary Editor shader text and grey materials. The live view above shows the gloves and skin once shaders finished. The armed frame demonstrates the countdown. The device itself is below that camera.

| Preparation | Armed during rematch | Match result |
| --- | --- | --- |
| ![Team 2 preparing to defend](driver_prep.png) | ![Planted device countdown](driver_armed.png) | ![4–2 final, elimination and rematch prompt](driver_final.png) |

Team 1 attacked first. In each half the three outcomes were defuse, detonation and elimination. All four clients saw the score advance through **0–1, 1–1, 2–1, 3–1, 3–2, 4–2**. The server recorded 24 fresh round pawns. A player saw a confirmed hit and a completed reload. A dead player spectated a living teammate. All four clients observed a moving remote swing. The server recorded the subsequent action cancelled on all four pawns in each of three stages.

A client requested a rematch. Its first round exercised a carrier disconnect, dropped device, retrieval and return under a fresh connection ID. The returning client spectated, adopted three prior action histories without replaying them, then rejoined play in the next preparation at 1–0. [All 55 checks and native hashes](match.json) are retained here.

The automated fixture staged positions, used actual client input and server decisions, and supplied no direct damage. Its timers were 3 seconds of preparation, 20 seconds of live time, 0.6/0.7 seconds for plant/defuse, 2.5 seconds to detonation and 0.7 seconds for results. The separate ordinary session reached live play exactly 30 seconds after the fourth join. No human match was recorded.

## Frame pacing

Apple M4, 24 GB, UE 5.8.4 Development Editor in game mode. 1280 × 720 window, 100% render scale, TAA method 2, uncapped, VSync and dynamic resolution off, no sound. TAA can look softer than TSR. This is a launch setting. Project graphics defaults are unchanged.

| Run | Frames | Median ms | p95 ms | p99 ms | Worst ms | >16.7 ms | >33.3 ms | >50 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| FEEL-01, standalone | 1,740 | 8.55 | 9.02 | 9.16 | 19.07 | 1 | 0 | 0 |
| Switchyard, standalone | 1,740 | 8.42 | 8.83 | 9.45 | 19.73 | 1 | 0 | 0 |
| Switchyard, 2v2 live and planted | 2,923 | 9.11 | 11.82 | 14.30 | 75.40 | 2 | 2 | 2 |

The 16.7 ms p95 target held in these measurements. The paired standalone difference is small, with a slightly worse p99 and GPU median increasing from 7.67 to 7.92 ms. One run per build cannot establish a lasting speedup. In the network run, frame 85 of round one took 75.40 ms and frame 3 of round two took 52.69 ms. Their causes remain unconfirmed. The full-roster server averaged 0.90 ms of busy time over 2,224 frames in four continuous 10-second windows, peaking at 11.24 ms. It ran at 54.8–57.2 Hz against a 60 Hz cap.

**Repeat the comparison.** [Timing data](timing.json) includes the common game arguments, excluding the log filename. Pass them after the project argument to the same wrapped Editor command. The first run used the installed FEEL-01 module before rebuilding. The second used `5e2197c`. Both runs requested 2,550 frames. The profiler output has 2,552 rows. At frame 240, 1,000 and 1,760 the scripted route sets a fixed view, returns to walking and takes a screenshot 60 frames later. The same key events select the knife, inspect, attack, strafe, jump, crouch twice, switch, fire and reload. Frame scheduling makes input durations in seconds vary slightly with frame rate.

For each start t, take zero-based CSV FrameTime rows from t + 155 through t + 734 inclusive. This excludes startup, repositioning and screenshot work. The separate 2v2 series uses the rendered client's wall-clock intervals within each live or planted round of the first match. Captures used preparation, the final result and the rematch. There is no paired 2v2 baseline. [All measured frames](frames.csv) include the source row index and time in milliseconds. Use nearest-rank percentiles and strict greater-than thresholds.

## Human playtest still needed

Try interrupting inspect while strafing, crouching twice in the air, then switching and reloading. Watch the right wrist and thumb through the transitions. During a private match, check whether you can find A from Service, tell who has the device and understand a loss without a teammate explaining it. The automation measured state and timing. It cannot judge comfort, spatial audio by ear or whether people want a rematch.
