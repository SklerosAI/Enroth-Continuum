# MM7 native-rule and upstream-risk dispositions — November 25, 2026

These conclusions distinguish observed fork defects from inherited behavior and
unreproduced reports. Original engine bytes, disassembly, asset/geometry crosswalks
and guide text remain private. The owner executable was extracted selectively
without execution; it is the unmodified GOG-delivered member, not a claim of
pristine retail equivalence.

| Question | Evidence and disposition |
| --- | --- |
| Admitted wand failure/refund | Earliest source queues then decrements; owner-native code corroborates ordering. Two new acceptance cases cover eight no-target/immune and last-charge scenarios. Preserve one charge per admitted attack. Queue rejection remains separately repaired. |
| Monster Haste/Day of Protection | Owner-native reviewed melee/turn recovery reads Slow without a Haste adjustment; reviewed resistance reads Hour of Power, not Day of Protection. Preserve these inherited consumers; no invented multiplier or replacement buff. Authorial intent and unreviewed dynamic interactions are not established. |
| SetSprite missing-name requests | Owner-native lookup is case-insensitive and stores descriptor zero after no match, matching the fork. No invented alias. This settles lookup/assignment statically, not intended or rendered appearance. |
| Invalid house script | No live face/decoration/trigger binding, timer or authored redirect targets the local script. Dormant original content; arbitrary custom/debug invocation is outside this conclusion. |
| Strange Temple exit | Native raw-coordinate storage/confirmation/placement handoff is corroborated. First settled outdoor position/dialog still needs live native evidence. Keep the bounded current landing. |
| Trainer descriptions/admission | Bounded owner-native trainer dispatch corroborates Master level 7/prior Expert plus the respective 50-point Endurance/Intelligence checks, and GM level 10/prior Master with no Bodybuilding/Learning stat recheck. Native stat getters include item bonuses, matching current `GetBaseStat`. The earliest decompile omitted the prior-Master gate; no current eligibility defect or new gate is justified. Description/manual intent remains separate; no native execution or whole-program equivalence is claimed. |
| Telekinesis event recipient | Resolved intentional improvement in installed `abc24bdafc65`. Explicit MM7 caster context fixes active-target event recipients after picker recovery; native code has the same old quirk. Recovery/admission, explicit targets, MM6 and chest/disarm boundaries are preserved. Seven failure-first cases and final recipient/target controls pass; no native-parity claim. |
| Main-hand spear replacement | Resolved intentional improvement in installed `abc24bdafc65`. The native guard also rejected replacement before destination choice. Current MM7 guard respects actual destination, preserving offhand restrictions and item conservation; three failure-first regressions plus controls pass. |
| Monster preference count | Accepted preserved metadata. Bounded source/native consumer tracing corroborates current targeting; shot multiplicity is a separate field. No located consumer justifies new fanout. This does not establish whole-program alias absence or authorial intent. |
| Archer/Warrior Mage Disarm Trap mastery | All 1,332 bytes of the earliest class/skill mastery table match the owner's executable. Its actual trainer consumer reads that table by class and skill and compares requested mastery. Both classes' Novice caps match current `mm7_data.cpp`; the native-data/consumer question is resolved statically. Manual wording and authorial intent remain separate; no native execution is claimed. |

## Capture diagnostic disposition

Static source and selected current-table review explain diagnostics shared by all four source-owned captures.
An authored optional/non-drawing sound marker has an empty filename, so the audio loader returns before creating
a sample. A seasonal flower-hiding path deliberately selects a null sprite; initialization attempts its sentinel
texture before the renderer discards nulls. These are not evidence of a missing real shop sprite or codec failure.
No exact emitting runtime stack or native audible expectation was established. No playability defect or replacement
asset is justified; optional diagnostic hygiene remains separate from heard-media acceptance.

The final 76 map probes and all frames are reviewed. The zero-placeholder teleport explanation is rejected: this
capture uses normal named-party-start/arrival handling, and the reviewed warning coordinates are not zero.
Twenty-one GetSector warning occurrences match original BLV spawn coordinates, while three match original
decoration position plus descriptor height and the renderer's stationary-light loop. Spawn consumers are
source-compatible; repeated individual call stacks were not recorded. One fractional query in probe 51 remains
unattributed and returns a nonzero backup bounding sector. No new texture, codec, geometry or light repair is
established; original data stays unchanged.

Probe 12 is an authored Archibald NPC Exit dialogue, not a failed framebuffer, and obscures the world. A
concrete headless follow-up remains: a small test-only capture hook can send normal Escape plus two ticks, or
use the existing goToGame controller API, assert dialogue release/normal screen, then capture. It is not
implemented; current map/path options cannot inject that step. NoMargaret or quest-bit suppression would not
establish normal dismissal. Dark/close starts and this obscured world view remain bounded capture limits rather
than all-room traversal acceptance.

## Upstream report review

| Report | Current fork evidence and limit |
| --- | --- |
| [Zombie appearance #2867](https://github.com/OpenEnroth/OpenEnroth/issues/2867) | Confirmed locally through seven failure-first potion/event/Lua/defeat regressions; repaired in runtime `c78514742`. Divine Intervention deliberately retains Zombie and remains a control. |
| [Inventory click #2068](https://github.com/OpenEnroth/OpenEnroth/issues/2068) | Report remains unresolved. A related suspected cause has `Issues.Issue2124_1283`; that is not an exact reproduction or proof of this report's closure. |
| [Haunted Mansion #1560](https://github.com/OpenEnroth/OpenEnroth/issues/1560) | Discussion distinguishes an earlier fixed crash from localized malformed texture data. Current `BLVFace::SetTexture` has missing-animation fallback; do not claim arbitrary malformed animation indices safe or every localization verified. |
| [Temple of the Moon #2276](https://github.com/OpenEnroth/OpenEnroth/issues/2276) | Shipped trap is timer-driven, with no pressure-plate faces. New walking/jump/landing cases observe natural projectiles/damage and continued motion: 4/4 with existing controls, 2/2 hidden OpenGL. Exact reporter location/save remains unlocated, so no upstream-fix claim. |
| [Colony Zod movie #2778](https://github.com/OpenEnroth/OpenEnroth/issues/2778) | Existing once-only movie and patched-shape control tests cover the fork's repair; the old watch-list entry is superseded. |
| [Bow report #2982](https://github.com/OpenEnroth/OpenEnroth/issues/2982) | Report was explained by the AllMagic debug option, not an established ordinary bow defect. Do not invent a runtime repair from that report. |

The [audit register](MM7_FINAL_AUDIT_2026-11-24.md) and
[Temple handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-temple-crossing.md)
record exact source/test scope. Static native corroboration and focused tests do
not replace ordinary Mac input, audible media or graphical campaign acceptance.
