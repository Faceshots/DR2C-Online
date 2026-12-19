# DR2C Online

**[3.0.0-rc1](https://github.com/Faceshots/DR2C-Online/releases/tag/v3.0.0-rc1) / Protocol 98** | [Controls](docs/team-journal.md) | [Steam test checklist](docs/steam-test.md) | [Security reports](SECURITY.md)

For the release candidate, download **Online-Mod.zip** from the version link above. Close the game and run `./install.ps1 -Zip ./Online-Mod.zip` in PowerShell from the folder containing both release files. The automatic updater stays on stable releases.

Experimental four-player Steam co-op for **Death Road to Canada**, Windows UVULA build **26930053**. The host runs the simulation. Each player can explore a different room of the same mission.

## Team play and fair progression | Protocol 98

This build needs Protocol 98 on all computers. See [Team controls](docs/team-journal.md) for host review, drop-in, the journal, team calls and solo play.

The host chooses the world and the game mode. Guests can borrow the host's character options during the run. Guests never lend to each other. Borrowing leaves your Zombo Town purchases and statue progress alone. Check **Saved Survivors** for characters waiting on parts you can earn.

**Earn progress in friends' games** starts on. Open Multiplayer Settings to change it. The first time you use this version it preserves your old ReceiveRewards preference. Progress goes to the account that played. A smaller collection earns up to 25% extra ZP, limited by your own wallet. The host decides before the countdown whether to use outcome-changing cheats. A run with those cheats pays no progress.

## 3.0.0-rc1 · Protocol 98

Download [Online-Mod.zip](https://github.com/Faceshots/DR2C-Online/releases/download/v3.0.0-rc1/Online-Mod.zip) from the release. Close the game, extract the Online Mod folder next to prog.exe and run Setup Online.cmd inside it. Everyone in a session needs 3.0.0-rc1. Each player needs their own Steam copy of the game.

Use Steam Play as usual. To start from the Online Mod folder without a console flash, double-click the **Play Online Mod** or **Play Vanilla** shortcut created by setup. The older batch files still work for troubleshooting.

This release includes shared equipment and roster updates, trader and room lighting fixes, a reconnection countdown, safer code admission and optional Windows DEP. Only join hosts you trust. Codes expire after ten minutes. Severe jitter can still cause visible corrections.

The player ZIP is the same production build as [Death Road Together](https://github.com/SicksSens3/death-road-together/releases/tag/v3.0.0-rc1). Its in-game updater uses that shared release feed. For a source build run `python build.py --headers "C:\SDK\public\steam"` with Zig 0.14.1 on PATH to regenerate the overlay and manifest. The checked-in preview binaries and ZIPs below are historical.

See the [Death Road Together license](LICENSE-Death-Road-Together.md) for its code.
Its artwork, audio and other non-code material remain all rights reserved.
See the [project license](LICENSE) and [DR2C-Online attribution and terms](LICENSE-DR2C-Online.md).

The instructions below describe the historical Protocol 29 preview.

## 0.6.0-preview.1 Â· Protocol 29

This preview includes faster return trips through doors, improved guest terrain and lighting, and synchronized blood effects. Guest animation work and the full Protocol 29 test pass are still pending. The stable 0.5.0 build uses Protocol 28. All players in a session need the same version and installed content.

Download the [player ZIP](release/DR2C-Online-0.6.0-preview.1.zip), extract the `Online Mod` folder beside `prog.exe`, then run `Online Mod\Setup Online.cmd`. The package contains the prebuilt mod. Each player supplies their own copy of the game.

## Two-copy road bench

Download the [road bench ZIP](release/DR2C-Online-0.6.0-preview.1-road-bench.zip) into two disposable game copies with separate profiles. Use the bench package on both copies. In P1's launching PowerShell session, set `$env:DRTC_QA_ROAD_AUTOPICK = '1'`. Start the shared campaign normally. P1 resumes a native road pause, votes for the first choice and uses the pre-mission Equip screen's return arrow. P2 votes normally. The driver stops at mission entry. To disable it, remove the environment variable.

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

- Remaining guest field HUD details (Pause icon, field messages, revealed skills on the Status screen) and broader field visual/audio parity beyond instant attack feedback. Direct clicks on event choices can also miss.
- Longer campaigns and two-PC Steam verification of Protocol 29 door crossings, networking, reconnects, desync recovery, and repeated siege extractions.
- More live sessions with three or four players and verification of guest progression across game modes.

## Build

Use Windows, Python 3.10+, Zig 0.14.1, and the Steamworks SDK C++ headers. This version was built with the headers at revision `df2baabf574a738ef1ea90a7e89339107fc0a279` of [SteamworksSDK](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam).

```powershell
python build.py --headers "C:\SDK\public\steam"
```

Pass the SDK root, its `public` directory, or its `public/steam` directory to `--headers`. Use `--road-bench` to produce the separate bench package files under `build/road-bench/Online Mod`.

Use `--zig` to specify a Zig executable outside PATH. The build runs the protocol tests, compiles the online DLL, Steam entry point and cloud helper, and refreshes the installer hashes. Install the resulting `Online Mod` folder on every PC.

Native co-op code is in `src/online`. Game scripts and the edits applied to the installed game are in `Online Mod/overlay`.

## Testing rule

Land and test one feature at a time. Every wire change gets round-trip tests and a live L1 run.

L0 runs the build and QA guard. L1 adds unit tests, one relevant live suite and one capture. L2 adds mutation twins and two or three bench conditions. L3 is the full end-of-stage pass.

## License

Faceshots' original DR2C-Online code and scripts, including compiled builds, use the PolyForm Noncommercial License 1.0.0. If you distribute any covered part, including in a fork or another mod, pass this exact credit line to recipients along with the license text or its official URL.

Required Notice: DR2C-Online (Death Road to Canada Online Mod) by Faceshots. Copyright 2026 Faceshots. https://github.com/Faceshots/DR2C-Online

The project license also records the permission granted to SicksSens3/death-road-together and the separate terms for artwork, audio, documentation and third-party materials. [Read the full project license](LICENSE).
