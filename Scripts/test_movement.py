#!/usr/bin/env python3
"""Run three real editor processes and check authoritative/replicated movement.

This is an opt-in Development smoke test, not packaged or visual acceptance.
"""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import signal
import socket
import statistics
import subprocess
import sys
import time
import uuid

import ue

ROLES = ("server", "driver", "observer")
PACKET_SETTINGS = ("PktLag", "PktLagVariance", "PktLoss")
# Engine NetEmulationHelper.cpp logs "LogNet: PktLag set to %d" (etc.) per net driver that parses the switch.
# The trailing " set to" keeps PktLag from matching PktLagVariance/PktLagMin.
PACKET_LOG = re.compile(r"LogNet: (PktLag|PktLagVariance|PktLoss) set to (-?[0-9]+)\b")
# p.NetShowCorrections (Development-only engine cvar) logs one warning per correction:
# CharacterMovementComponent.cpp "*** Server: Error for %ls at Time=%.3f is %3.3f ..." (server decided to correct)
# and "*** Client: Error for ..." (client applied a correction). Setting the cvar echoes `p.NetShowCorrections = "1"`.
CORRECTION_LOG = re.compile(r"\*\*\* (Server|Client): Error for (\S+) at Time=\S+ is ([0-9.]+)")
CORRECTIONS_ENABLED = 'p.NetShowCorrections = "1"'
RTT_UNAVAILABLE = "unavailable: the movement smoke records no ping; use stat net per docs/playtest/net-emulation.md"


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", help="Unreal root; defaults to UE_ROOT")
    parser.add_argument("--port", type=ue.port, default=7789)
    parser.add_argument("--timeout", type=float, default=120)
    ue.add_net_emulation(parser)  # Same flags, bounds and composition as ue.py server/client.
    return parser


def net_emulation(args):
    """Return (switches, requested values or None); switches come from ue.py so composition is not duplicated."""
    switches = ue.net_emulation_switches(args)
    if not switches:
        return [], None
    requested = {}
    for switch in switches:
        name, value = switch[1:].split("=", 1)
        requested[name] = int(value)
    if tuple(requested) != PACKET_SETTINGS:
        raise ue.SetupError(f"Unexpected network emulation switches from ue.py: {switches}")
    return switches, requested


def launch_command(role, executable, project, port, log_path, net_switches):
    destination = ue.MAP if role == "server" else f"127.0.0.1:{port}?Name=VS{role.title()}"
    exec_cmds = "t.MaxFPS 60" + (",p.NetShowCorrections 1" if net_switches else "")
    command = [str(executable), str(project), destination,
               "-server" if role == "server" else "-game", "-nullrhi", "-nosound", "-unattended",
               f"-VSMovementSmoke={role}", "-VSMovementSmokeStart=30", f"-abslog={log_path}",
               f"-ExecCmds={exec_cmds}"]
    if role == "server":
        command += [f"-port={port}", "-multihome=127.0.0.1"]
    return command + list(net_switches)


def packet_log_values(text):
    values = {name: [] for name in PACKET_SETTINGS}
    for name, value in PACKET_LOG.findall(text):
        values[name].append(int(value))
    return values


def emulation_problem(logs, requested):
    """Return why the run is invalid, or None when every process log shows exactly the requested values."""
    if requested is None:
        return None
    problems = []
    for role in ROLES:
        observed = packet_log_values(logs.get(role) or "")
        for name in PACKET_SETTINGS:
            seen = observed[name]
            if not seen:
                problems.append(f"{role}: no 'LogNet: {name} set to' line")
            elif any(value != requested[name] for value in seen):
                problems.append(f"{role}: {name} set to {sorted(set(seen))}, requested {requested[name]}")
    if problems:
        return "Invalid network emulation run (requested " + json.dumps(requested) + "): " + "; ".join(problems)
    return None


def corrections(text):
    """Count p.NetShowCorrections lines in one process log, or 'unavailable' if the cvar was not confirmed on."""
    if CORRECTIONS_ENABLED not in text:
        return "unavailable"
    found = CORRECTION_LOG.findall(text)
    by_character = {}
    for _side, character, _error in found:
        by_character[character] = by_character.get(character, 0) + 1
    return {"count": len(found), "max_error_cm": max((float(error) for *_rest, error in found), default=0.0),
            "by_character": by_character}


def net_summary(args, requested, logs):
    if requested is None:
        return {"profile": None, "emulation": "off", "requested": None, "rtt_ms": "unavailable",
                "corrections": "unavailable",
                "note": "no --net-profile/--pkt-* given; correction logging (p.NetShowCorrections) not enabled"}
    overrides = {name: value for name, value in (("pkt_lag", args.pkt_lag), ("pkt_lag_variance", args.pkt_lag_variance),
                                                 ("pkt_loss", args.pkt_loss)) if value is not None}
    return {"profile": args.net_profile or "custom", "base_profile": args.net_profile or "lan",
            "emulation": "on", "overrides": overrides, "requested": requested,
            "observed": {role: packet_log_values(logs.get(role) or "") for role in ROLES},
            "rtt_ms": {role: RTT_UNAVAILABLE for role in ("driver", "observer")},
            # Server lines are the server's correction decisions; driver lines are corrections the client applied.
            "corrections": {role: corrections(logs.get(role) or "") for role in ROLES}}


def conditions(requested):
    base = "Three local editor processes, null RHI, loopback, "
    if requested is None:
        return base + "no artificial latency/loss"
    return base + ("outgoing packet emulation on every process: lag {PktLag} ms +/- {PktLagVariance} ms, "
                   "loss {PktLoss}%").format(**requested)


def read_log(path):
    return path.read_text(errors="replace") if path.exists() else ""


def records(path, complete_only=True):
    result = []
    if path.exists():
        for line in path.read_text(errors="replace").splitlines(keepends=True):
            if complete_only and not line.endswith("\n"):
                continue  # The running engine may still be writing this record.
            if "VSMOVE_JSON " in line:
                try:
                    result.append(json.loads(line.split("VSMOVE_JSON ", 1)[1]))
                except json.JSONDecodeError:
                    raise RuntimeError(f"Malformed movement evidence in {path.name}")
    return result


# Movement feel stages (GPT-15, docs/workstreams/movement-feel.md). The pistol is
# 432 cm/s; a crouch-jump clears 161.3 cm, 22 cm above the 139.3 cm jump.
PISTOL_SPEED = (410, 450)
AIR_SPEED_MAX = 445  # Pistol max plus 3 %: neither air nor landing may gain speed.
CROUCH_JUMP_FEET = (145, 170)
CROUCH_JUMP_GAIN = (15, 30)
RUNNING_JUMP_HEIGHT_TOLERANCE = 8
FEEL_DONE_AFTER = 43.2


def feel_checks(data, samples, floor, height):
    """Checks for the stages after 32 s: weapon weight and each jump variant."""
    def window(start, end):
        return [i for i in samples if start <= i["t"] <= end]

    def feet(item):
        return item["z"] - item["half_height"]

    def feet_apex(start, end):
        group = window(start, end)
        return max(map(feet, group)) - floor_feet if group and floor is not None else None

    def within(value, bounds):
        return value is not None and bounds[0] < value < bounds[1]

    def gain(value):
        return None if value is None or stand is None else value - stand

    floor_feet = floor - 88 if floor is not None else None
    stand = feet_apex(8.0, 9.5)
    result = []
    rifle = window(1.6, 2.4)
    result.append(("rifle before switch", len(rifle) >= 4 and all(i.get("weapon") == "rifle" for i in rifle),
                   {"weapons": sorted({str(i.get("weapon")) for i in rifle})}))
    pistol = window(33.6, 34.4)
    pistol_speed = statistics.median(i["speed"] for i in pistol) if pistol else None
    result.append(("pistol weight", len(pistol) >= 4 and all(i.get("weapon") == "pistol" for i in pistol) and
                   PISTOL_SPEED[0] <= (pistol_speed or 0) <= PISTOL_SPEED[1],
                   {"samples": len(pistol), "median_cm_s": pistol_speed,
                    "weapons": sorted({str(i.get("weapon")) for i in pistol})}))
    standing_cj = feet_apex(35.0, 36.0)
    result.append(("Ctrl+Space crouch-jump",
                   any(i["crouched"] and not i["grounded"] for i in window(35.0, 36.0)) and
                   within(standing_cj, CROUCH_JUMP_FEET) and within(gain(standing_cj), CROUCH_JUMP_GAIN),
                   {"feet_apex_cm": standing_cj, "gain_cm": gain(standing_cj)}))
    run_jump = window(37.2, 38.1)
    run_height = max(i["z"] for i in run_jump) - floor if run_jump and floor is not None else None
    run_air = [i["speed"] for i in window(37.3, 37.9) if not i["grounded"]]
    result.append(("running jump",
                   run_height is not None and abs(run_height - height) < RUNNING_JUMP_HEIGHT_TOLERANCE and
                   len(run_air) >= 3 and statistics.median(run_air) >= PISTOL_SPEED[0] and max(run_air) <= AIR_SPEED_MAX,
                   {"jump_height_cm": run_height, "standing_jump_cm": height, "air_samples": len(run_air),
                    "max_air_cm_s": max(run_air, default=None)}))
    running_cj = feet_apex(38.6, 39.5)
    crouch_air = [i["speed"] for i in window(38.7, 39.3) if not i["grounded"]]
    result.append(("running crouch-jump",
                   within(gain(running_cj), CROUCH_JUMP_GAIN) and len(crouch_air) >= 3 and
                   max(crouch_air) <= AIR_SPEED_MAX,
                   {"feet_apex_cm": running_cj, "gain_cm": gain(running_cj), "air_samples": len(crouch_air),
                    "max_air_cm_s": max(crouch_air, default=None)}))
    landed = [i["speed"] for i in window(38.0, 38.5) if i["grounded"]]
    result.append(("no landing gain", len(landed) >= 2 and max(landed) <= AIR_SPEED_MAX,
                   {"samples": len(landed), "max_cm_s": max(landed, default=None)}))
    held = window(40.45, 40.65)
    held_cj = feet_apex(40.7, 41.6)
    result.append(("held-crouch jump", len(held) >= 1 and all(i["crouched"] and i["grounded"] for i in held) and
                   within(held_cj, CROUCH_JUMP_FEET),
                   {"crouched_samples": len(held), "feet_apex_cm": held_cj}))
    # For owner and authority, z + v²/2g recovers the unmodified jump apex
    # at any instant despite a shift in the input timeline. Proxy interpolation
    # deliberately decouples displayed position from replicated velocity.
    flight = [i for i in window(42.2, 43.15) if not i["grounded"]]
    if not samples or samples[0].get("net_role") != 1:
        low, releases, errors = False, 0, []
        for item in flight:
            if low and not item["crouched"]:
                releases += 1
            low = item["crouched"]
            if releases and not low and floor is not None:
                errors.append(abs(item["z"] - floor + item["vz"]**2 / (2 * 1955.56) - 139.33))
        result.append(("airborne crouch releases", releases == 2 and len(errors) >= 2 and max(errors) < 5,
                       {"releases": releases, "apex_error_cm": max(errors, default=None)}))
    done = [i["t"] for i in data if i.get("event") == "done"]
    result.append(("feel stages completed", any(t >= FEEL_DONE_AFTER for t in done), {"done_t": done}))
    return result


def evaluate(evidence):
    checks = []

    def check(name, passed, detail):
        checks.append({"check": name, "passed": bool(passed), "detail": detail})

    for role in ("server", "driver", "observer"):
        data = evidence[role]
        check(f"{role}: evidence identity", bool(data) and all(i.get("role") == role for i in data),
              {"roles": sorted({str(i.get("role")) for i in data})})
        errors = [item for item in data if item.get("event") == "error"]
        check(f"{role}: completed", any(i.get("event") == "done" for i in data) and not errors,
              {"errors": errors, "records": len(data)})
        samples = [i for i in data if i.get("event") == "sample" and i.get("player") == "VSDriver"]
        expected_role = {"server": 3, "driver": 2, "observer": 1}[role]
        check(f"{role}: network role", bool(samples) and all(
            i["net_role"] == expected_role and i["authority"] == (role == "server") for i in samples),
            {"expected_role": expected_role, "observed": sorted({i["net_role"] for i in samples})})

        def window(start, end):
            return [i for i in samples if start <= i["t"] <= end]

        def median(items, field):
            return statistics.median(i[field] for i in items) if items else None

        for label, start, end, low, high in (
            # Rifle weapon weight (VSMovementRules): 387 run, 174 slow-walk, 155 crouch.
            ("run", 1.6, 2.4, 360, 410),
            ("walk", 3.6, 4.8, 155, 195),
            ("crouch move", 6.0, 6.8, 135, 175),
        ):
            group = window(start, end)
            speed = median(group, "speed")
            check(f"{role}: {label} speed", len(group) >= 4 and low <= (speed or 0) <= high,
                  {"samples": len(group), "median_cm_s": speed})

        crouched = window(6.0, 6.8)
        standing = window(7.5, 7.9)
        check(f"{role}: crouch state and capsule", len(crouched) >= 4 and
              all(i["crouched"] and abs(i["half_height"] - 56) < 1 for i in crouched),
              {"samples": len(crouched), "half_height": median(crouched, "half_height")})
        check(f"{role}: return to standing", len(standing) >= 3 and
              all(not i["crouched"] and abs(i["half_height"] - 88) < 1 for i in standing),
              {"samples": len(standing), "half_height": median(standing, "half_height")})
        pose = crouched + standing
        foot_error = max((abs(i["body_min_z"] - (i["z"] - i["half_height"])) for i in pose), default=999)
        check(f"{role}: body feet stay aligned", len(crouched) >= 4 and len(standing) >= 3 and foot_error < 8,
              {"max_foot_error_cm": foot_error})
        span_error = max((abs(i["body_max_z"] - i["body_min_z"] - (112 if i["crouched"] else 176)) for i in pose), default=999)
        check(f"{role}: body resizes with crouch", len(pose) >= 7 and span_error < 2,
              {"max_height_error_cm": span_error})
        if role == "driver":
            eye_error = max((abs(i["eye_z"] - i["z"] - (32 if i["crouched"] else 64)) for i in pose), default=999)
            check("driver: camera follows crouch", len(pose) >= 7 and eye_error < 1,
                  {"max_eye_height_error_cm": eye_error})
        floor = median(standing, "z")
        jump = window(8.0, 9.5)
        height = max((i["z"] for i in jump), default=0) - (floor or 0)
        landed = window(10.0, 10.8)
        # CS2 arc scaled to 176 cm: 139.3 cm apex; 0.1 s sampling reads up to 2.4 cm low.
        check(f"{role}: jump and land", floor is not None and 125 < height < 150 and
              any(not i["grounded"] and i["vz"] > 50 for i in jump) and
              len(landed) >= 4 and all(i["grounded"] and abs(i["z"] - floor) < 5 for i in landed),
              {"jump_height_cm": height, "landing_samples": len(landed)})
        wall = window(17.0, 18.0)
        wall_x = median(wall, "x")
        check(f"{role}: boundary blocks movement", len(wall) >= 5 and
              wall_x is not None and 1905 <= wall_x <= 1920 and
              all(i["x"] <= 1920 for i in window(11.8, 18.0)) and
              (median(wall, "speed") or 0) < 5,
              {"x": wall_x, "speed": median(wall, "speed")})
        stairs = window(21.0, 24.0)
        plateau = [i for i in stairs if i["grounded"] and 162 <= i["z"] <= 175]
        check(f"{role}: stairs reach platform", len(plateau) >= 2,
              {"grounded_platform_samples": len(plateau), "max_z": max((i["z"] for i in stairs), default=None)})
        cover = window(30.0, 31.0)
        cover_x = median(cover, "x")
        check(f"{role}: cover blocks movement", len(cover) >= 5 and
              cover_x is not None and -640 <= cover_x <= -630 and
              (median(cover, "speed") or 0) < 5,
              {"x": cover_x, "speed": median(cover, "speed")})
        for name, passed, detail in feel_checks(data, samples, floor, height):
            check(f"{role}: {name}", passed, detail)

    # The server must see both players before test-only positioning begins.
    ready = [r for r in evidence["server"] if r.get("event") == "ready"]
    check("distinct initial spawns", any(r.get("initial_spawn_distance", 0) > 100 for r in ready), ready)
    player_ids = {role: sorted({r["player_id"] for r in data if r.get("event") == "sample"})
                  for role, data in evidence.items()}
    check("same driver observed in all processes", len(player_ids["server"]) == 1 and
          player_ids["server"] == player_ids["driver"] == player_ids["observer"], player_ids)
    return checks


def stop(processes):
    for process in processes:
        if process.poll() is None:
            try:
                if os.name == "posix":
                    os.killpg(process.pid, signal.SIGTERM)
                else:
                    process.terminate()
            except ProcessLookupError:
                pass
    for process in processes:
        try:
            process.wait(timeout=8)
        except subprocess.TimeoutExpired:
            try:
                if os.name == "posix":
                    os.killpg(process.pid, signal.SIGKILL)
                else:
                    process.kill()
            except ProcessLookupError:
                pass
            process.wait(timeout=5)


def main(argv=None):
    args = build_parser().parse_args(argv)
    net_switches, requested = net_emulation(args)
    root = ue.ROOT
    engine = ue.engine_path(args.engine)
    executable = ue.editor_binary(engine, ue.host_platform())
    project = ue.project_file(root)
    ue.map_file(root)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", args.port))
    run_id = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ") + "_" + uuid.uuid4().hex[:6]
    output = root / "Saved/Tests/Movement" / run_id
    output.mkdir(parents=True)
    processes, streams, commands = [], [], {}
    paths = {role: output / f"{role}.log" for role in ROLES}

    def launch(role):
        command = launch_command(role, executable, project, args.port, paths[role], net_switches)
        commands[role] = command
        stream = (output / f"{role}.stdout.log").open("w")
        streams.append(stream)
        processes.append(subprocess.Popen(command, cwd=root, stdout=stream, stderr=subprocess.STDOUT,
                                          start_new_session=os.name == "posix"))

    problem = None
    try:
        launch("server")
        began = time.monotonic()
        while True:
            log = paths["server"].read_text(errors="replace") if paths["server"].exists() else ""
            if f"listening on port {args.port}" in log:
                break
            if processes[0].poll() is not None or time.monotonic() - began > 40:
                raise RuntimeError("Server did not reach listening state; inspect server.log")
            time.sleep(0.2)
        launch("observer")
        launch("driver")
        print(f"Movement smoke running; evidence: {output}", flush=True)
        while time.monotonic() - began < args.timeout:
            evidence = {role: records(path) for role, path in paths.items()}
            if any(item.get("event") == "error" for data in evidence.values() for item in data):
                raise RuntimeError("Runtime harness reported an error; inspect result.json and role logs")
            if all(any(i.get("event") == "done" for i in data) for data in evidence.values()):
                break
            if any(p.poll() is not None for p in processes):
                raise RuntimeError("A test process exited before all roles completed")
            time.sleep(0.5)
        else:
            raise RuntimeError("Timed out before all three roles completed")
    except (RuntimeError, OSError) as error:
        problem = str(error)
    finally:
        stop(processes)
        for stream in streams:
            stream.close()

    try:
        evidence = {role: records(path, complete_only=False) for role, path in paths.items()}
        checks = evaluate(evidence)
    except (RuntimeError, KeyError, TypeError, ValueError) as error:
        problem = f"Invalid runtime evidence: {error}"
        checks = []
    logs = {role: read_log(path) for role, path in paths.items()}
    invalid = emulation_problem(logs, requested)
    if invalid:
        problem = invalid + (f"; also: {problem}" if problem else "")
    passed = not problem and all(check["passed"] for check in checks)
    revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=root, capture_output=True, text=True).stdout.strip()
    dirty = bool(subprocess.run(["git", "status", "--porcelain"], cwd=root,
                                capture_output=True, text=True).stdout.strip())
    hashes = {str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
              for path in sorted((root / "Source/ValStrike").rglob("*")) if path.is_file()}
    result = {"passed": passed, "error": problem, "revision": revision, "engine": str(engine),
              "dirty_checkout": dirty, "source_sha256": hashes,
              "engine_build": json.loads((engine / "Build/Build.version").read_text()),
              "conditions": conditions(requested), "net": net_summary(args, requested, logs),
              "commands": commands, "checks": checks}
    (output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    for check in checks:
        print(("PASS " if check["passed"] else "FAIL ") + check["check"] + ": " + json.dumps(check["detail"]))
    if problem:
        print(problem, file=sys.stderr)
    print(f"Result: {'PASS' if passed else 'FAIL'}; {output / 'result.json'}")
    return 0 if passed else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ue.SetupError, OSError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        sys.exit(1)
