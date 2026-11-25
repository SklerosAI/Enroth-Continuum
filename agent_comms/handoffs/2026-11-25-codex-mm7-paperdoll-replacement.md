# MM7 main-hand spear replacement

## Change and scope

One bounded correctness thrust on `codex/mm7-paperdoll-replacement`, based on `e4a762e8e`.
Regression-first commit: `31f8e2a28`. Separate repair: `2265f0e7e`, plus destination-parity follow-up `e81b1a5c3`.

The old paperdoll precheck rejects an incoming sword/dagger whenever a sub-Master spear occupies the main
hand, before selecting the incoming item's destination. An ordinary main-hand swap removes that spear, so
one-handed spear eligibility does not apply to the resulting equipment. The MM7 guard now distinguishes
main-hand replacement from an offhand addition, using the same click side, Sword/Dagger mastery and
two-handed-main-item fallback as the later destination branch. The destination/swap implementation is unchanged.

Shield combinations and qualified right-side offhand additions still require Spear Master. Sword Master and
Dagger Expert still control offhand routing. Two-handed incoming swords replace the main hand from either side.
The title check scopes the correction to MM7; the original guard remains for other titles, and MM6's earlier
held-item delegate is unchanged. No Event, Character, item table, save or installed-app code changed.

## Native/reference disposition

The earliest source and bounded owner-native paperdoll handler have the same overbroad early guard. This is an
explicit intended UI correctness improvement to an inherited quirk, not a native-parity restoration. Reviewed
native behavior is retained as evidence rather than silently called a fork regression. The actual one-handed
spear restriction and dual-wield mastery requirements remain intact. Private bounded disassembly and source
locators stay under the ignored `paperdoll-swap-review/` audit directory; no original bytes or addresses are copied here.

## Regression packet

`MM7PaperdollReplacement.*` has six cases and 25 real paperdoll input scenarios. Setup uses a Knight with legal
Novice/Expert/Master levels 1/4/7, an equipped Crude Spear, an empty offhand/backpack, and a held incoming item.
Input clicks the actual inventory paperdoll. Every outcome checks main/offhand/cursor placement and exactly one
of each item, preventing loss/duplication from being hidden by a slot-only assertion.

- `LowSpearMasteryAllowsMainHandSwordAndDagger`: eight left-side replacement scenarios.
- `IneligibleOffhandClickFallsBackToMainHand`: three right-side below-dual-wield scenarios.
- `TwoHandedSwordReplacesSpearOnEitherSide`: four incoming two-hander scenarios.
- `OffhandAndShieldStillRequireMasterSpear`: six refusal controls.
- `MasterSpearAllowsQualifiedOffhandAndShield`: three permitted offhand controls.
- `OtherMainHandWeaponReplacementRemainsAvailable`: existing axe-replacement control.

Content's central production-unmodified baseline compiled all six cases: the first three failed concrete
slot/cursor replacement assertions, while the final three controls passed, with no skips. The test file was
exactly `31f8e2a28` and `UICharacter.cpp` remained unchanged. Private XML/log evidence is retained under
`telekinesis-recipient/combined-baseline/` in the ignored audit root. No lane build or game run was performed.
Content owns the serialized central baseline/repair build; source-owned overlay, installation and visible
launches are outside this lane.

## Verification status

Central compilation and failure-before execution are established above. Content's combined fixed-final run
passes 47/47 with no skips, including all six paperdoll cases/25 input scenarios and the existing controls.
The exact reviewed `UICharacter.cpp` through `e81b1a5c3` and regression file from `31f8e2a28` were retained as
separate tracked overlays. Private evidence is under `telekinesis-recipient/fixed-final/` in the ignored audit root.
The tested GameTest SHA256 is `683ce0f4cdd964dd3010c5c5e8c7fc8f1b94ac958ea8f96156e4a9db79418efb`.
Changed C++ lint, non-MM7 controls and broader integration are not claimed complete by this focused result.
Suggested focused filter is `MM7PaperdollReplacement.*:Prs.Pr2157*`; the existing full-inventory controls protect
equipment-capacity refusal. No broad-gate or release acceptance is claimed by these unexecuted test commits.

This completes the first behavior thrust. The same worktree is now authorized for two additional test-only
capture thrusts (character screens, then books/maps/spellbook), reaching its cap of three. No further production
paperdoll changes are planned. Consolidate all verified work into `codex/mm7` and archive the checkout/ref after
those packets finish, preserving private files. Parent owns milestone/wiki reconciliation and final artifacts.
