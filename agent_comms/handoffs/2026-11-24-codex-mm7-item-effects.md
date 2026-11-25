# MM7 intended item effects handoff — 2026-11-24

Lane: `codex/mm7-audit-item-effects`, based on `143c64fd1`.

Exactly three thrusts: composite-enchantment damage, defensive artifact
effects, and Elfbane melee slaying. No teacher/mastery-cap change, new save
field, checkpoint pair or launcher change is included.

## Evidence and policy

The November 24 content audit reverified unchanged shipped archives. A
targeted reread of their retained item/enchantment descriptions establishes
the intended effects below. `ItemEnums.h` also documents both composite
enchantment damage packets. The earlier private rules audit independently
identified the same omissions.

Native-executable parity is unknown. These changes implement the described
effects and are not claims about MM7.exe's behavior. No applicable project
policy requires preserving vanilla bugs; `project/plan.md` makes upstream
parity nongating for this personal project. Existing code also deliberately
repairs other vanilla rule defects. Private descriptions remain outside Git.

## Commits and scope

- `129a2321a`: six `MM7ItemEffects.*` regressions/controls, CMake registration
  and lane claim.
- `b3ab04ca8`: four-file MM7-only repair.

`Item.cpp` adds Body damage for Assassins' and Water damage for Barbarians'.
Their existing Disarm/AC bonuses and temporary-enchantment expiry are left
in place. MM6 retains its prior zero-damage result for these cases.

`Conditions.cpp` adds Sheep sleep protection through `blockCondition`, so
unblockable sleep (including rest) still applies. The item must be functional
and equipped. The shared condition table is unchanged for MM6.

`Engine.cpp` adds Lady's Escort to the wearer's water-damage exemption,
following existing water-walking equipment. It does not enable the party
Water Walk spell, change movement, or grant underwater breathing.

`Character.cpp` adds Elfbane to the established melee elf-slaying branch.
Only the weapon's existing damage packet is doubled against elf targets;
unrelated attacks and other target types are unchanged.

## Tests and remaining verification

The parent must run the tests before and after the repair. They cover:

- Both damage types and ranges, their endpoints, non-vampiric output and
  ordinary temporary-enchantment expiration.
- Existing Disarm and Armor Class bonuses.
- Actual melee damage with independent immunity and broken/backpack controls.
- Sheep's blockable sleep protection, forced sleep, and broken/backpack cases.
- Lady's Escort's wearer-only protection through the production water-damage
  tick, an unprotected party member, existing water-walking enchantment, and
  broken/backpack cases; the party spell remains inactive.
- Elfbane versus the existing elf-slaying enchantment with matched random
  seeds, two elf target types, an unrelated target, and broken-weapon control.

This lane ran no builds or game processes. `git diff --check` passed. Compile,
failure-before/pass-after results, changed-file lint and MM6 controls remain
pending parent verification. Broad MM7 suites, installed runtime and visible
acceptance are not established by these authored tests.

There are no ignored private files or build outputs to preserve in this
worktree. Parent owns consolidation and archival after verification.

## Verified central results — 2026-11-24 follow-up

This section supersedes the pending focused-test and MM6-control statements
above. The parent observed **five item cases failing before the repair**, with
the existing ancillary Disarm/AC bonus control passing. All **six item cases
passed** afterward on central source `012c9ee8d`.

The final combined focused run at `9f4827f3b` passed **36/36**. Its runtime
source is equivalent to `012c9ee8d`; intervening changes finalized the separate
environment fixtures. All four fresh-process MM6 controls passed again:
startup/chest guard, first-map monster spells, archer and Goblin King.

These results were run centrally by the parent; this lane ran no build or
game process. Its source and MM7 gating review was accepted. Broad MM7 game
and unit suites, campaign chains, installed runtime and graphical acceptance
remain separate gates and are not claimed by the focused results.

The lane is frozen, with all three thrusts complete and no private or ignored
outputs to preserve. It is ready for parent consolidation and archival.
