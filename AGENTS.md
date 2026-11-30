# Maintainer notes

## Two independent online mods

Faceshots/DR2C-Online is the original Online Mod. SicksSens3/death-road-together is a separate implementation under active collaboration. Claude, Codex and human maintainers should name the receiving project before changing it. Each project owns its source, protocol, build, test evidence and releases. A change accepted in one project has to earn its place in the other.

When adapting a change in either direction, record the source repository and revision, the behavior carried over, and what passed in the receiving build. Credit original-mod contributions to Faceshots/DR2C-Online and contributions from Death Road Together to SicksSens3/death-road-together. Keep both implementations available for the owner's later comparison and decision.

Before importing anything, compare it with the receiving project's latest local development build, including tested changes ahead of GitHub main or the last release. Keep the receiving implementation whenever it already covers or improves on the candidate. For each accepted port, record the remaining gap and verify it with a regression check. A higher version number in the other project does not establish that its behavior is newer.

Death Road Together owns the seeded dripping vote-tag artwork and the animated d20. Preserve the custom art and per-vote drip variation when porting voting changes. Timed ballots roll only for a tie for the highest positive vote count.
