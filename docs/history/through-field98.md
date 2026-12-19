> Archived notes. The original field simulator did not implement the requested network delays. See NEXT.md for current testing.

# Development notes

## Field and run reports | Protocol 98

The host resolves a middle click against visible loose pickups in the sender's room, then real exit edges. Keep closed container contents private. AmmoPin and FoodPin are display-only values in the existing atlas. Reject those values in guest requests. Only the new field build requires Protocol 98. The notebook and dashboard also work separately on Protocol 97.

Keep the raw allocation counter for kill credit. Generations zero and one are distinct. Score the outgoing life before binding replacements and refresh the final roster before sending awards. A remaining stack or charge prevents a premature searched check. Keep indirect damage without ownership evidence unattributed. Spectator easing lasts 190 ms within a room. Clear it for arrivals, repairs, long jumps, scene changes and player control. A missing target must never display as player five.

Recheck the native finale, simultaneous losses and replacements on two PCs. Local tests jump to the ending sequences on temporary saves. For offline checks use DRTC_TEST_CONTEXT_PING with loose pickups, DRTC_TEST_TEAM_WATCH with at least two remaining targets, DRTC_TEST_FINDS for search observations and DRTC_TEST_FAIR_COMBAT with the host damage log. Ordinary travel and end credits share the same screens. Theme four belongs to the credits.

The first lookup in an incident takes priority over downstream errors. The launcher recognizes lt and .overlap_id@ and records hashes for the two additional weapon scripts. Keep the helper pin and launcher synchronized. A spontaneous startup failure with evidence collected before the compiler resets remains outstanding. The synthetic cases only verify the recorder.

Local test results on Protocol 98

- Four game processes in the original local test agreed on 26 directly observed kills. The host recorded zero and guests recorded 22, one and three. In a separate four-seat test all copies received ammo, food and weapon icons. Both spectators cycled forward and back.
- In the original local run a restarted guest reclaimed the original seat, pickup total, two notebook entries and search mark on a fridge without the usual openable flag. The adjacent untouched fridge remained clear.
- A fresh host continued a Protocol 97 save. In staged end sequences, both seats took replacements and finished with two deaths each and no revivals. Both clients showed Road Awards for victory and defeat. Keep separate-PC and full campaign testing open.

## Road dashboard | Protocol 97

Centre the fuel and speed dials around the original fuel position. The book and its click target take the original speed position. At 1024 by 576 the original dial centres are 99 and 925 at y 512. The two native captions are separate controls at y 544. Move the dials and captions together for the local road draw, then restore the layout. For guests, use drroad::Dashboard to place the replicated gauges. No change to vehicle data, save format or network packets.

## Road-only notebook | Protocol 97

The red book now occupies the original speedometer slot. Use the icon or J while driving. Both go through journal::on_road. Hosts and solo games use the native travel screens. Guests use the title renderer, so require the live road state and exclude any replicated mission. Leaving the road dismisses the book. Entries still record while it is closed. Keep field input, waiting banners, awards and the separate final report independent.

The opening and sheet turns use a local clock. The paper fold clips the outgoing sheet only and restores the previous scissor state. Keep the click target aligned with the art using drnotebook::Button. No wire or save format change. For disposable simulated Steam tests, DRTC_TEST_ROAD_BOOK exercises the icon, keyboard, tab turns, vote and field gates.

## Notebook catalog | Protocol 97

The host now chooses from all 48 batches. The 757 IDs include 192 stops, 92 areas and 473 events. There are 37,620 stories. Keep the 89 existing forecast sets and the 1,260 outcome entries, including Arq's entries. Use a shared P97 build for online play. The packed vote note now carries a 16-bit ID. A saved journal still holds rendered text.

To refresh the tables run `python tools/import_notebook.py <writing-folder> <Story-catalog.csv> <deathforth-directory>` before building. The importer checks batch order and resolves 760 definitions, including three with two source files. Keep the generated script recipe and both headers together. Sync tags named definitions only in the generated copy. A named map can wrap the generic city panel. Preserve the map ID and the panel forecast. Confirmed NPC conversations and direct camp visits use the single-page history channel.

Local checks cover every story, rejected ID and condition combinations, the high-ID vote round trip and two simulated Steam seats. The horse encounter and gas station siege exercised real script paths. A live two-PC session and individual playthroughs of every encounter remain unverified.

## Integrated team build | Protocol 96

The journal and progression branches now include the P87 and P88 follower, lighting, admission, team tools, menu, input and match-copy work through 2d38df2. Keep the three groups of controls separate. Menu operations 151 and 153 through 157 cover team tools and host review. Label 20 is for host details. Retain the progression commands and world preview, including the reservation checks for a reconnect. Location pings use the journal timer and a single colored marker. Keep the Q wheel and the right-stick gesture.

Keep the shortcut named Play Online Mod. Target the package's verified overlay/steam-entry.exe with --online. No separate per-version wrapper. Use a fresh build before committing the production overlay and build again to check reproducibility. Tests use disposable copies and simulated Steam. Never commit a profile or a ZIP.

Startup diagnostics include the isolated lookup controls from 7dd2053. The error callback runs after compile state resets, so use the evidence recorded before lookup. The intermittent startup issue still needs a spontaneous example.

## P95 ping display

Here, Weapon, Exit and Danger show just the player-colored icon on the ground and local map. Keep their names on the wheel. Only spoken calls show text in the field and call list. Successful handoffs keep the green text and its shadow without a backing panel. The transfer prompt and errors retain their panels. Timing and packets are unchanged.

## Solo play in the online build | Protocol 95

Start, Continue and Unlock now collect journal data without a lobby. The native player controls the P1 report. AI companions appear on the map and can receive handoffs. Keep them out of the Steam roster, player totals and votes. The local team reads the game's current character, active bodies and riding crew. Observe native dialogue choices without taking over the event. A host alone can also record choices without opening a vote.

Solo saves carry the optional journal reference only. A missing companion file leaves normal Continue available. Keep the game-save and game-load recipe changes together. Everyone testing together needs the same refreshed scripts. No wire changes.

Fake Steam tests covered native solo startup with a buddy, road choices, the map, floor pings, a searched fridge, a counted pickup, food and weapon transfers, a three-round handoff from nine, switching characters twice and a staged victory. A fresh process restored three pages and the previous road distance and displayed a staged defeat. Recheck full campaigns, real Steam, rare companions and unusual scripted inventory changes. See [controls](docs/team-journal.md).

## P95 controls and Unlock

Q opens and closes the team wheel. When spectating, left-click follows the next living survivor and right-click follows the previous one. Brackets still work. Keep notebook and wheel clicks ahead of spectator input. Release events still reach the mouse handler to clear held buttons.

Unlock from the online title can run before a lobby exists. In that case use the local player and camera for calls and middle-click floor pings. Keep signals local and clear them on leaving town. Shared sessions continue to use the host's mission and room checks. No packet changes.

For a fake Steam bench set DRTC_TEST_TEAM_TOWN on both copies and DRTC_TEST_HOST_TOWN=2500 on the host after admission. For solo use DRTC_TEST_TEAM_TOWN and DRTC_TEST_SOLO_TOWN without a host. The checks queue SDL events for Q and middle-click, compare floor positions and check expiry. DRTC_TEST_TEAM_WATCH queues left and right clicks after a death. Three-seat checks saw P2 to P3 to P2 for the host and P1 to P3 to P1 for a guest. Physical mouse input on separate PCs remains to test.

## Team playtest | Protocol 95 draft

Everyone in the run needs P95. See [team controls](docs/team-journal.md). Location pins last 10 seconds with a smooth fade over the last two. This is a playtest estimate. Speech still lasts five seconds. Relative time travels only with a changed journal snapshot. The host validates all G transfers and camera requests against the sending seat, mission and live actors. Keep weapon transfers on the native slot callback with both reservations checked. Lobby cards show the picked perk and trait on hover.

The second notebook batch adds 160 original scenes at 16 more stops with the host's forecast. Greetings and Taunt have 14 lines each, pending the author's own list. Search checks now account for partial stacks, refills and exhausted scripted prompts. Count dialogue loot only with evidence of a gain and a completed search. Keep unobserved environmental kills and silent results unattributed.

Tested with simulated Steam. A guest relaunched into a held seat with the original two finds. Fresh host processes loaded Continue with the checkpoint and replayed the completed entry. In separate three-seat tests the host watched P2, P3, P2 and a fallen guest watched P1, P3, P1. Still check Steam with separate PCs, a full run to Canada and a full loss with replacements. No release yet.

## Later features requested by Moki

- Multiplayer achievements come after the current gameplay and reliability work.
- Add Outfit and Character Creator under Extra.
- Add a Saloon building in the Unlock area.
- Explore an Unlock-area multiplayer hub for up to 30 people. Keep regular runs at four players. Assess a separate host, including Oracle Cloud Always Free if available and suitable. No hosting decision or provisioning yet.

## Console-free Play shortcuts | Protocol 94 draft

Setup creates Play Online and Play Vanilla links targeting the GUI launcher inside overlay. Both modes check the same six helper hashes and keep the launcher alive through profile sync. Steam still starts prog.exe with installed mode and lobby invites. Keep the two batch files for diagnostics and compatibility with the existing updater file list. Rebuild the package before testing setup.

## Play shortcuts | Protocol 94 draft

The two Play batch files return after starting a background PowerShell process. Keep the wait in Launch Online.ps1 so the profile lock, diagnostics and Steam Cloud sync last through game exit. Normal play and vanilla -Windowed show errors in a dialog. Other vanilla switches keep synchronous output for diagnostics. The installed Steam entry already runs without a console.

## Compact menu colors | Protocol 94 draft

Keep the 75% wheel, 84% award layout and translucent backgrounds. The wheel uses its original blue shading, silver edges, white text and player-colored focus. Road Awards uses the original bright yellow title again.

## Compact team menus | Protocol 94 draft

The wheel and its mouse hit test share a 75% centered layout. Mouse coordinates follow the same rounded edges as the rendered wedges. Road Awards uses 84% scale for the entire reveal including the spotlight. The field panels and call backgrounds are translucent. The notebook keeps its original scale and paper. The host bench clicks inside the old center dead zone while the guest uses the number key.

## One-step Greetings and Taunt | Protocol 94 draft

The wheel sends a category on the first click or number key. After room and cooldown checks the host samples a line from the remaining choices and publishes the same ID to all players. The host keeps the last three accepted lines per player and category across missions and held-seat reconnects. A new host session starts with empty history. Keep at least four distinct entries per list in call_lines.h. Six placeholders per category leave three options after the history fills. See [Team controls](docs/team-journal.md).

The call wheel now uses the game's cursor colors and current crew portrait. Its radial bevel follows the clickable wedge boundaries. The phrase picker, map and award screen use the stock blue fill and eight-piece frame. Use the independent gameplay renderer in journal_game.h for these panels so they never read the title screen's control tree. Keep the paper journal colors separate. This is a display change within Protocol 93.

## Field calls, campaign history and character awards | Protocol 93 draft

See [Team controls](docs/team-journal.md). The wheel uses one pixel grid for rendering and hit testing. Greetings (1) and Taunt (0) open local lists in call_lines.h. Help (7) sends immediately. Middle mouse still pings a location. M shows visited rooms and nearby positions. The host checks each call against the sender's room and mission. Only the selected ID travels. Keep the phrase lists in sync on every client.

The host keeps each seat's last controlled appearance across deaths and sends the lineup before the final report. The roll spotlight advances once per player. Campaign companions restore history, totals and appearances by returning player. They are optional and local to the host. Keep testing Continue after a full host restart, real Steam recovery and a full campaign with replacements.

The first 16 story stops and 89 forecast labels now use the supplied variants. Other stops keep their game text. Observe late results only while the same event remains open. The tracker checks secondary hits and retired searches. Environmental damage and silent scripts still need observable attribution.

## Rare character notebook entries | Protocol 92 draft

The host selects a joining or leaving story from outcome_rare_text.h for 38 rare characters. There are 940 new entries. Nine characters have 20 choices per outcome and the other 29 have ten. Keep the original 320 general and personality entries for fallback. When a confirmed replacement removes one survivor and recruits another, identify the departing survivor before the choice and the incoming survivor after it.

Use native character identity even if the player changes the display name. Separate characters can share a writing file. Keep Omentum's trainer stories on Arq (124) as the author requested. Brck (125) uses the general entries. Check Arq and Samedi's native metadata when only the body or head identifies them. An outfit alone is insufficient. Use the same P92 history message for the text chosen by the host. No new network fields are needed.

CrewEntry and the on-foot HUD send just the appearance prefix. For special characters restore the display-only rare flag and required health and slot fields before validation. Otherwise a guest can accept the history entry and disconnect on the next roster update. Never use these portraits for unlocks. Both players need the updated build. Verified A Lovely Horse with two simulated Steam clients. The same story stayed visible on both sides as the next event opened, without a disconnect.

## Confirmed character outcomes | Protocol 92 draft

The host snapshots the four active slots and four extra riders when a shared vote resolves or a private NPC choice executes. The post-choice roster, character IDs, identity seeds, health and team status determine whether anyone joined or left. Recruitment and rescue handlers in build.py supply context. A candidate alone never writes a page. Require a dead subject reported by a rescue handler and the same identity still dead at resolution for a failure. Skip unresolved cases. Party rotation, lost player connections and deaths do not count as departures.

Use the game's six combined personality checks for ordinary survivors. Pick among the matching personalities first and then among ten entries. The host sends the finished page through the existing P92 journal history channel. Guests and returning readers see the same text. The real event title remains red. Use the teal choice color for the separate status line with no dash, then the darker gold for the story. The 320 outcome lines in outcome_text.h are separate from stop and forecast previews.

Rebuild the script recipe along with the DLL on both copies. In a disposable two-copy bench with simulated Steam, set DRTC_TEST_OUTCOMES to open the captured page and log numeric IDs only. Check each side of a replacement separately. Unmarked events, transitions outside a captured choice, and changes after a choice has finished may have no outcome entry. A missed page is preferable to an invented rescue or hire.

## Notebook lettering | Protocol 92 draft

Keep the black notebook text shadows. Use the plain map sign font at 0x474bb0 for both layers. Round the line anchor once, draw one black copy down and right by a whole pixel offset scaled to the page, then draw the colored letters at the anchor. The standard menu label adds its own shadow. The sign font bypasses the menu slider, so use the page scale directly for both layers.

Keep the original darker gold (#D99B2B) on cream (#FFEDBE), including the selected tab. Keep red titles, teal choices and outcomes, gold rings (#FFC554), ring shadows and the separate HUD styles. Check Events, Crew and Report at 70% and 130% with the same viewport. At 1024 by 576, the visible shadow should match the lettering shifted one pixel down and right, excluding pixels covered by the foreground.

## Rejoining the event journal | Protocol 92 draft

Use matching P92 builds on every seat. After a returning guest passes the run and recovery checks, the host sends the current notebook, newest first. Up to 32 pages stay in host memory for this run only. An active vote uses its normal snapshot. History fills missing entries and choices without replaying actions, duplicating events or moving the reader off a retained page. It cannot restore a closed host's notebook.

Start measuring when the host applies the winning choice. The notebook lists immediate changes in food, fuel, meds, bullets, rifle ammo, shells and HP for the same character. Ignore cancelled choices and changes during voting. A delayed effect can still fall outside the observation window. Keep authored stories separate from measured outcomes.

For a disposable two-copy test with simulated Steam, interrupt the guest after several votes and relaunch during the seat hold. With DRTC_TEST_FAIR_RESTART, confirm the recovered page count and choices. Separately use DRTC_TEST_FINDS to verify the same guest's two finds and only the opened fridge checked after a restart. Real Steam on separate PCs and a complete victory run still need testing.

## Notebook contrast and story references | Protocol 91 draft

Render only the original dark notebook text in the binding rings' gold (#FFC554) with the original black shadow. Keep the cream paper, binding, tab colors, red headings, teal results, font sizes and positions as in 09a423a. This is a display change only. All three tabs were inspected in a two-copy bench. The item badges, mission HUD and network layout are unchanged.

The event history stores a temporary choice prompt number. Future authored pages need the host's stable encounter or selected stop and actual forecast. Two stops can share a title and a single stop can have different picker and panel names. Resolve the chosen stop separately from the route selection page. Preserve original text for an ambiguous match, never infer actual rewards from a story, and keep host outcomes separate.

## Run reports and shared searches | Protocol 91 draft

Use matching P91 builds on every seat. The journal snapshot now includes the current playing state and the name of the last character lost. Count a revival only after observing zero health and a living return with the same native character ID and seed. A replacement preserves the seat's losses. Observe death before ownership changes and freeze totals at the ending. A zombie label requires a lethal change during that zombie's update. Burning is the victim's observed condition. Keep the field or road context when there is no more specific evidence.

Count a find when a world pickup or container is consumed during that player's update and the matching inventory increases. One stack counts once. Moving items in a pack, changing loadouts and receiving ammo from teammates cannot create a find on their own. Indirect kills and scripted grants without a matching world transition can be missing. Road pixels are shared by living passengers across consecutive driving samples. Ignore resets, menus, walking and backwards motion.

The P90 list of positions has been retired. PropSearched rides on the reliable actor image, keyed by mission, object and generation. This also supplies current state on a fresh view. Check the actual opening, depleted contents, charges and retired interactions in every resident room. A cancelled or partial search stays available. A fresh generation or restock loses the check. Scripts with no observable change remain unmarked. A returning guest refreshes Steam lobby data during the existing preview window in case the host had yet to advertise the hold.

For regression testing, compare guest and host after a guest searches a stocked container and picks up a loose stack. In a disposable two-copy bench with fake Steam, set DRTC_TEST_FINDS on both seats to exercise guest Use and open the report. The host can use DRTC_TEST_GUEST_DROPS for the two pickups. Run combat separately with DRTC_TEST_FAIR_COMBAT to compare journal changes against the existing damage trace. Verify the same two finds on the guest row only. Try an inventory grant and gear swap separately. Rejoin during the hold and compare totals and marks after the fade. On a real Steam pair, also check full-run victory, defeat and character reassignment.

## Team journal and held seats | Protocol 90 draft

Press J or click the notebook during a session. Tabs 1-3 show the last 32 event pages, the eight-member roster and the four player totals. Use arrows, the wheel or Page Up and Page Down. Event results contain the host's chosen label and observed fuel and health changes. The journal stays in memory and does not pause the host.

A fresh guest process can rejoin a Steam friend through the existing reserved-seat path. A short-lived local hint in the per-account recovery INI names the previous owner, lobby, slot, run and time. The host advertises the seat's run number during recovery. The guest rechecks that marker and the lobby metadata and still needs Steam admission, the host handshake, the same Run and the recovery barrier. Let the title fade finish before switching to the replica. Jumping straight from startup can leave a black filter over the resumed scene. The default host hold is 120 seconds. Keep existing custom wait settings.

Both Use paths run on the host. Ammo indices are 4 through 6. Share only carried ammo for an empty equipped gun, rounding up. No input payload specifies a quantity. The searched mark requires a native openable prop to switch from closed to open near a survivor. The prop generation and mission epoch prevent carryover. New observers get the current marks in small batches.

Scoring counts directly observed lethal melee and shot damage, new weapon IDs and carried supply increases. A return to life counts for the same character. Distance uses the road renderer's game pixels and passengers share the trip. Source information can be absent. Preserve the field or road context in that case. Do not attribute a kill to the nearest player.

## Fair progression | Protocol 89 draft

The lobby uses 56 active shop fields. The two inactive positions stay reserved. Fourteen starter perks and the initial wallet count, so a new profile starts at 15. Only the host lends. Statue cosmetics can be borrowed without changing the guest's statue level. Shared results use local upgrade tiers, local wallet space and a fractional catch-up bonus. Choose practice or normal play before the countdown.

The native custom writer also serializes working slot 1. Keep the old working image around each save. Calling the slot resolver during output can change the active bank. Locked characters belong in online-locked-v1.dat and never enter stock slots until all their parts are owned. The file also tracks which recruits still need extraction and records original custom characters once.

This needs the companion maker, wardrobe and recruitment changes in the feature workspace. Build both from source for testing. No generated binaries are included in this change. Protocols 87 and 88 were reserved for separate development. Coordinate protocol numbers with other open branches before integration.
