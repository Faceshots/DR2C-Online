# Development notes

## Script lookup controls | Protocol 86 bench only

A deliberate missing word during first boot at trader-camp-shared.df line 1116 showed compile mode on and vocabulary depth 3 immediately before lookup. The existing script error callback saw compile mode off and depth 0 before the original cleanup. All five reference words resolved at both points. A zero depth in this callback cannot establish the cause of an earlier lookup failure. The original intermittent fault remains open.

Use tools/lookup_order.py only on isolated road-bench copies. The first-boot and title evaluation control pairs each had identical native error bodies and traces with and without the observer. The launcher preserved all four failed seats. A normal two-seat startup passed. The separate feature workspace has an opt-in diagnostic build. No first-boot mod initialization marker preceded the deliberate startup failure. No native pre-reset observer, spontaneous baseline or production fix. Do not count the controls as failures in a rate estimate. No protocol change.
