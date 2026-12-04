# DR2C Online

Experimental four-player Steam co-op for **Death Road to Canada**, Windows UVULA build **26930053**. The host runs the simulation. Each player can explore a different room of the same mission.

## Two-copy road bench

This branch contains a prebuilt bench DLL for Protocol 28, based on 0.5.0 at commit b0ab8ae. Use the same branch on both disposable game copies. Each copy needs its own disposable profile. Keep your existing Steam setup, shim, and lobby authentication.

1. Close both games. Install the branch's complete `Online Mod` folder in each disposable copy and run its usual setup. The DLL and overlay manifest must match on both sides.
2. Start P2 with your normal guest command. In the PowerShell window for P1, set the switch before running your usual host command, in the same shell.

   ```powershell
   $env:DRTC_QA_ROAD_AUTOPICK = '1'
   ```

3. Join P2, then start a new shared campaign through the normal host menu. An existing harness that starts the campaign by script must still run its normal shared-run preparation (party action 14). From HIT THE ROAD onward, P1 casts its own vote for the first choice, waits for ordinary vote resolution, then activates the pre-mission Equip screen's return arrow. In timed voting, P2 can vote normally or let the timer expire.
4. Once P2 receives its first location scene, start your movement, melee and latency measurements. The driver stops at the first location. For a baseline run, clear the variable and restart P1.

   ```powershell
   Remove-Item Env:DRTC_QA_ROAD_AUTOPICK -ErrorAction SilentlyContinue
   ```

Only the exact value `1` enables the host switch. The stock 0.5.0 DLL ignores it. To rebuild this branch's prebuilt variant, add `--road-bench` to the build command below. A plain build compiles out the driver. The test uses the existing transport and Protocol 28 messages.

## What changed in 0.5.0 (Protocol 28)

Guests can now cross an open, mapped door on the same frame they reach it. The destination terrain appears from the local cache. Survivors and zombies appear as their updates arrive. The host confirms the crossing and can return a guest to the source room if the door closes. Guests wait for the host at unopened doors, unexplored links, and when carrying an object.

Everyone in the lobby needs this update and matching installed content. Two-PC internet testing of this patch is still pending.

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
- Guests predict their own movement and receive host motion updates at up to 60 Hz. Nearby actor updates, room terrain preloading, and cached door crossings reduce visible waits. F9 opens the numeric network overlay.
- In Multiplayer Settings, Ping Indicator defaults to on. Guests see their ping to the host. Hosts see a reading for each connected seat. Console defaults to off. Enable it on your own PC and press the backtick key to open it.
- To use the Cheats menu for this session, enable the console and type `cheats enabled`. Type `cheats disabled` to lock it again. The host controls team cheats.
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
- Longer campaigns and two-PC Steam verification of Protocol 28 door crossings, networking, reconnects, desync recovery, and repeated siege extractions.
- More live sessions with three or four players and verification of guest progression across game modes.

## Build

Use Windows, Python 3.10+, Zig 0.14.1, and the Steamworks SDK C++ headers. This version was built with the headers at revision `df2baabf574a738ef1ea90a7e89339107fc0a279` of [SteamworksSDK](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam).

```powershell
python build.py --headers "C:\SDK\public\steam"
```

Use `--zig` to specify a Zig executable outside PATH. The build runs the protocol tests, compiles the online DLL, Steam entry point and cloud helper, and refreshes the installer hashes. Install the resulting `Online Mod` folder on every PC.

Native co-op code is in `src/online`. Game scripts and the edits applied to the installed game are in `Online Mod/overlay`.

## License

All rights reserved in Faceshots' original mod code, scripts, and materials. You may install, play, and test this version for personal use. The seeded dripping vote artwork and animated d20 are credited to Death Road Together. Earlier versions and third-party contributions retain their applicable terms. [Read the license](LICENSE).
