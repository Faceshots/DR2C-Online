# Development notes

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
