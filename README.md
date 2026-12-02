# DR2C Online

Experimental four-player Steam co-op for **Death Road to Canada**, Windows UVULA build **26930053**. The host runs the simulation. Each player can explore a different room of the same mission.

## Install

1. Close the game. Install any optional feature mods first, using the same selections on each PC.
2. Copy the `Online Mod` folder beside the game's `prog.exe`. Run `Online Mod\Setup Online.cmd`.
3. Press **Play** in Steam and invite a friend from the title screen. Both players need the same build and mod content.

To update an existing installation, close the game, copy the updated files into your existing `Online Mod` folder, and rerun `Setup Online.cmd` to install the new Steam launcher. The launcher checks all six startup scripts before starting PowerShell. If a script is missing or has changed, restore it from the same download and rerun setup.

Run `Online Mod\Remove Online.cmd` to remove co-op. Online saves live in `Online Mod\Profile`.

## Implemented

- Steam invites, private lobbies, strict Steam Datagram Relay routing (`ICE_Enable = 0`, no direct IP), host kick, matching-content checks, and fixed gameplay messages. Joining a lobby never downloads files.
- Independent cameras and movement, host-simulated zombies, shared pickups, nearby inventory swaps, per-NPC follow assignments, mission clock, and NPC appearance guards.
- Event voting with seeded dripping paint tags, animated tied-leader d20 rolls, pause rules, character switching, spectating, and shared run rewards.
- Low-latency mission networking (Protocol 23): 60 Hz unreliable `PlayerMotion` on a dedicated high-priority lane with 4 Hz idle heartbeat, 20 Hz actor-delta scenes (`MissionActorRemovals` + upserts), shifted `TileCol`/`TileRow` outdoor scrolling, wall-aware guest walk prediction, 3-pose adaptive remote-actor interpolation, instant cosmetic guest attack swing/shot feedback + procedural SFX, a fixed 16-slot human character render cache, host+guest button edge latching with soft-drop preservation, and an off-by-default **F9** numeric-only network debug overlay.
- Local controls and display preferences, host-controlled gameplay settings, and optional Steam Cloud backup for the online profile.
- A new host can start a multiplayer campaign before completing the solo tutorial. Returning hosts can use **Continue Game** to restore the party and its seat assignments.
- Consecutive siege extractions now show the mission summary and return the party to the road with its gear and supplies.

## Reconnecting during a run

A returning guest can reclaim their seat on the road, during an event vote, or in a mission. They receive the host's current state, including their room or spectator view. A kicked player cannot reclaim a seat.

The host can set the reconnect wait in multiplayer lobby options. It defaults to 120 seconds and can be increased to 300 seconds in 30-second steps, or set to indefinite. Severe desync pauses play while the guest catches up. Press **Escape** to skip the wait.

If the original host reconnects during the wait, play resumes. If the host's game closes, the original host can start a new lobby and use **Continue Game** from the last checkpoint.

## Compatibility with other mods

This repository is for Online co-op. The other mod projects will stay private. The installer includes shared runtime code and compatibility scripts for features such as Vehicle Seats and Rare Recruitment. Those bundled files are visible to anyone who downloads Online.

## Needs work

- Remaining guest field HUD details (Pause icon, EXIT, field messages, revealed skills on the Status screen) and broader field visual/audio parity beyond instant attack feedback. Direct clicks on event choices can also miss.
- Longer campaigns and two-PC Steam verification of Protocol 23 networking, reconnects, desync recovery, and repeated siege extractions.
- More live sessions with three or four players and verification of guest progression across game modes.

## Build

Use Windows, Python 3.10+, Zig 0.14.1, and the Steamworks SDK C++ headers. This version was built with the headers at revision `df2baabf574a738ef1ea90a7e89339107fc0a279` of [SteamworksSDK](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam).

```powershell
python build.py --headers "C:\SDK\public\steam"
```

Use `--zig` to specify a Zig executable outside PATH. The build runs the protocol tests, compiles the online DLL, Steam entry point and cloud helper, and refreshes the installer hashes. Install the resulting `Online Mod` folder on every PC.

Native co-op code is in `src/online`. Game scripts and the edits applied to the installed game are in `Online Mod/overlay`.

## License

Original mod code and scripts are licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). All rights reserved in original artwork (including embedded sprite data), audio, documentation, and other non-code material. You may use these materials as part of installing, playing, and testing this mod. Separate reuse or redistribution requires permission. The game and third-party materials remain subject to their respective owners' terms.
