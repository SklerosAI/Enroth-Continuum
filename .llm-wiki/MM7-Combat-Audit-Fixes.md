---
type: synthesis
up: "[[Campaign-Status]]"
related: ["[[MM7-Level-Seven-Artifacts]]", "[[Agent-Handoff]]"]
tags: [mm7, combat, spells, items, audit]
---

# MM7 Combat Audit Fixes

## Latest installed audit repairs — November 25

Fresh source-owned runtime `abc24bdafc65` includes sixteen repairs in the November
24–25 audit. The two latest intentionally improve inherited MM7 behavior:
Telekinesis event commands targeting the active character now use their caster,
and the paperdoll allows low-mastery spear replacement when the destination is
the main hand. Actual offhand mastery restrictions remain. Recovery, mana,
ordinary event targets and MM6 behavior are preserved; chest/disarm targeting
is outside the Telekinesis event-recipient change.

Seven recipient and three replacement regressions fail first. Final focused
MM7 cases pass 47/47 with MM6 controls 10/10; the fresh full suite passes
786/806 with twenty expected feature skips, all exercised enabled. See the
[continuation](../project/MM7_AUDIT_FOLLOWUP_2026-11-25.md) and
[source-owned milestone](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md).

## Earlier repairs and verification

Five ranked MM7 gameplay defects have focused headless regressions and fixes integrated at `f77d8de31`. The monster second-spell ability, Energy parser and event Day of the Gods fixes are also integrated. The latter landed at `fe8d5d50f`. Later MM7-only repairs add death-explosion special damage (`b1760b19e`), out-of-range Spirit Lash failure handling (`be9a160bc`) and consistent novice-row wand recovery (`59ead390d`). The Fate hit modifiers (`6a9ea5261`) and the Squire and Sage skill bonuses (`dbd5dfba5`) landed separately.

| Defect | Verified change |
| --- | --- |
| Break Weapon | An equipped weapon is eligible for the special attack. An unarmed MM7 target returns safely without sampling an empty list. |
| Lich Mind and Body immunity | Incoming Mind and Body damage is zero for an MM7 lich. Fire damage and non-lich Mind damage remain nonzero. |
| Divine Restoration | The potion clears the target's removable conditions while retaining the drinker's conditions. |
| Flaming archer projectile | The MM7 `FireAr` token resolves to a flaming arrow while the older `ARROWF` spelling still resolves. |
| Divine Intervention | Higher Light skill shortens the spell's base recovery rather than replacing it with a longer delay; it clears a Zombie's removable conditions but preserves Zombie itself, matching vanilla MM7. |
| Monster second-spell ability | Projectile, Meteor Shower, Sparks and Sharpmetal sprites carry the selected spell ability. The MM6 single-projectile path keeps its existing first-slot stamp. |
| Monster Energy attacks | MM7 `Ener` in either attack field parses as Energy (12), while `Earth` remains Earth (3). The separate MM6 parser is unchanged. |
| Event Day of the Gods | MM7 event Master and Grandmaster power now follows the ordinary cast: `4 * level + 10` and `5 * level + 10`; the existing `4 * level` and `5 * level` hour durations remain. MM6 refuses this event source before the shared case. |
| Death explosion damage | MM7 applies the parsed special-damage dice and type; MM6 retains attack-1. The public Magog replay was deterministically retraced for the new RNG draws. |
| Spirit Lash range failure | An out-of-range target no longer spends mana and uses failure recovery. |
| Wand recovery | Charged MM7 wands use the novice spell-recovery row for both cast behavior and displayed timing. |
| Fate | MM7 character Fate adds its documented one-use hit bonus; monster Fate subtracts its one-use hit chance. MM6 keeps its prior actor behavior. |
| Squire and Sage | MM7 Squire adds +2 to each weapon and armor skill; Sage adds +6 to both Item ID and Monster ID. MM6 remains unchanged. |

Each of the five branch defect tests failed on the preceding source. The fixed MM7 combat GameTest suite passed **6/6** under network denial,
including the unarmed Break Weapon control. Three MM6 combat children passed separately in fresh processes.
The three integrated monster-spell GameTests failed on the preceding source and passed **3/3** after its fix; three MM6 combat children also passed.

On the combined source, the full MM6 first-map gate passed its seven-child chain, retry fault children,
paperdoll, normal Save/Load and production load/resave, plus MM7 controls. The full MM7 headless suite
passed **467 tests with 2 skipped** out of 469. These were network-denied headless runs; the MM6 gate
overlapped other agents' GameTests but ran its own children sequentially.

The Energy parser's synthetic MM7 primary and secondary `Ener` assertions failed before repair and passed with Earth and MM6 controls afterward. The Day of the Gods event test failed at level 10 on the two swapped power values, then passed with both duration assertions. On the combined Energy and Day of the Gods source, the full MM6 first-map gate passed its seven-child chain, retry faults, paperdoll, normal Save/Load, production load/resave, and MM7 controls. The full network-denied MM7 headless suite passed **469 tests with 2 skipped** out of 471. Both fixes and this audit update are integrated.

The Energy correction intentionally changed `Issues.Issue403_970`: the energy-only integration head failed its old RNG checkpoints at 4100 ms, while a controlled one-line reversal to the old Earth mapping passed. A retrace of the public fixture changed only 108 RNG checkpoints and was byte-stable on repeat. The test still asserts Shoals-to-Lincoln transition and all four Armor Class values. This is a source-caused trace update, not a workaround for a private-data mismatch.

The integrated monster ability stamp changed two existing MM7 trace outcomes. `Issues.Issue1524` needed
new RNG states, and `Issues.Issue1972` needed new end HP. The two JSON retraces were stable on repeat.
The corrected slot-two damage reduced the party's total HP by 689 rather than the old first-slot result
of 934. The `Issue1972` independent damage floor now requires at least 650 damage; its map and 24-meteor
checks remain. The parser test checks the token rather than observing an archer fire in live combat.
No graphical acceptance or installed helper update follows from these tests.

Title checks retain MM6's existing Break Weapon and Divine Intervention behavior. The Zombie exception is explicitly MM7-gated pending separate MM6 rule evidence. The MM6 direct-use guard blocks the
Divine Restoration potion before the shared case. If MM6 Break Weapon is admitted for an unarmed target, its old
empty-list path can still assert. Claude owns that MM6 rule. MM7 liches intentionally resist Mind and Body, not Spirit.
The enemy Meteor Shower party-centred target matches the AI's sole target; neither is an actionable defect.

Still open from the [audit results](../project/MM7_AUDIT_RESULTS_2026-11-07.md), checked against source on 2026-11-23:

- Successfully admitted wand casts spend a charge before resolution; queue-rejection loss is repaired in the November 24 round. Native failure/refund timing remains a separate rule comparison.
- Monster Haste and Day of Protection are applied but only read by the may-I-recast checks (`Actor.cpp`).
- The Assassins'/Barbarians' damage and three artifact omissions were open in that snapshot; all five are repaired and verified in the November 24 round below.
- Two grandmaster teacher requirements differ from their text (`NPCTopics.cpp`).
- The Archer and Warrior Mage Disarm Trap Novice caps match the complete owner-native mastery table and its trainer consumer statically (`mm7_data.cpp`). Manual wording and authorial intent remain separate; no native execution is claimed.

See also: [Campaign Status](Campaign-Status.md), [MM7 Level-Seven Artifacts](MM7-Level-Seven-Artifacts.md), [Agent Handoff](Agent-Handoff.md).

## November 24 audit round

The [active audit](MM7-Final-Audit.md) repaired actual-candidate retaliation,
summoner-height floor checks, Hour of Power's own armor power, rejected scroll
and wand queue admission, and the canceled cast left queued after Escape.
The 23-case focused set passed at `ceb7eb0cb`, including all new regressions and
five existing scroll cases; four MM6 controls passed in fresh processes. This
supersedes the resolved entries in the November 23 open list above.

The second round restores Assassins' Body damage, Barbarians' Water damage,
Cloak of the Sheep's blockable Sleep protection, Elfbane's melee elf-slaying and
Lady's Escort's wearer-only water-damage exemption. Broken/backpack controls,
existing bonuses, temporary enchantment expiry, forced Sleep and unrelated
targets retain their behavior. Lady's Escort does not grant underwater breathing,
party Water Walk or different movement. These implement described effects;
native parity is unknown. See the
[item handoff](../agent_comms/handoffs/2026-11-24-codex-mm7-item-effects.md).

Combined runtime source `d4ae53e41` passed 36 focused cases, four fresh-process
MM6 controls and the final broad gates at `7e794715f`: default 759 pass/20 opt-in
skips, complementary 43 pass/one off-only skip (all twenty enabled), all 28 save
pairs and Light/Dark/war-dark chains. The two retaliation-sensitive issue traces
changed only causally justified numeric RNG checkpoints; original assertions and
save fixtures remain intact. The November 25 follow-up below supersedes the
admitted-wand and monster-buff evidence boundary; trainer/mastery questions remain. See
[MM7 Final Audit](MM7-Final-Audit.md) for evidence boundaries and visible limits.


## November 25 condition clearing and native dispositions

Runtime `c78514742` restores Zombie face/voice/loaded portraits when potion,
event/Lua or defeat paths clear the condition. All seven new cases fail on the
preceding runtime and pass after repair; two existing potion/Divine Intervention
controls preserve terminal conditions and retained Zombie. Four fresh MM6 controls
pass. Reanimate and MM6 raw clearing are unchanged. See the
[condition handoff](../agent_comms/handoffs/2026-11-24-codex-mm7-condition-clearing.md).

Two admitted-wand cases cover eight no-target/immune and last-charge scenarios,
all passing without a wand runtime change. They validate one charge per admitted
attack and no delayed refund or repeated spend. Reviewed owner-native code
corroborates that ordering and the existing monster Slow/recovery and Hour of
Power/resistance consumers. Preserve these inherited rules; no invented refund
or buff formula. See the [native/risk dispositions](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md).

That historical `c78514742` checkpoint passed 768 default cases/twenty expected skips, 52 enabled cases/
one off-only skip, all units across complementary runs, 28 save pairs and three
ending chains. It was installed headlessly with MM6 and owner data preserved;
ordinary visible/audible acceptance remains open.
