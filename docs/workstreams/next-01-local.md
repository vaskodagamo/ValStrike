# NEXT-01 · local Site01 practice

2026-12-16 Europe/Berlin · [Assignment](../tasks/integration/NEXT-01-local.md) · `codex/knife-motion` · local implementation `4bcb3e7`, following Switchyard. No merge or publication.

Run in the existing pinned Mac Editor checkout when the Unreal slot is free. Quit the visible game to end this rehearsal. The session runner stops its server and hidden children when the player process exits.

```sh
python3 Scripts/with_ue_slot.py -- python3 Tests/Playtest/run_session.py --engine "$HOME/UE_5.8/UE_5.8" host --mode match --map site01 --two-vs-two --clients 4 --port 7861 --practice-bots
```

Seat 1 joins first and carries the device in the opening half. Echo is the teammate. Kestrel and Slate defend first. The server is loopback-only. Three unattended clients take movement and action requests from server-side practice actors and use the ordinary player gates. The visible client alone takes human input. The original Site01 route points come from Art/Source/Maps/Site01/design.py. No map changes, direct damage, role overrides or shortened clocks.

Session tests passed 14/14. Mac Development Editor 5.8.4 / Xcode 26.1.1 built after correcting the Unreal replication macro parameter, receipt `155cb985ae62f3d9d6412d177494578b7c0a4aa248aa9974f2111abd75d89f7d`. Appending `--headless-clients --duration-seconds 59` produced Saved/Playtest/20261216T215644Z_a49b579e. Native probe, four joins and travel passed. Server and client logs showed all bots moving, contacts and ammo changes, Echo spectating the idle player, a Team 2 elimination and fresh preparation. All five processes exited cleanly.

This checks a development practice match. The bots have simple route, perception and interaction behavior. Bot plant, retrieval and defuse, balance, a full match with bots and human feedback are still unverified. No packaged, LAN or team acceptance claims.

Interactive session Saved/Playtest/20261216T215826Z_119af784 launched at 1280 × 720 with TAA 2 and audio on the visible client. Confirmed Site01 loaded, all three bot clients reported ready and server state was in_match with four players. Left running for the user.
