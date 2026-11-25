# MM7 audit continuation — November 25, 2026

The installed source-owned runtime remains `3dd3a3eec`. The
[component milestone](MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md) is accepted;
the full audit remains active and fully headless.

## Exact installed-revision follow-up

The final rebuilt GameTest now passes the 28 fresh writer/reader pairs and
Light, Dark and war-dark eight-chapter chains: 80 sequential processes. Four
copied owner-slot primary/backup loads and the expected Dragoon-off refusal
pass. The sealed installed helper passes two native-load replays with externally
compared recorded snapshots after an existing native writer. All 39 marked
temporary profiles were validated and removed. Source, tests, dependencies,
game data, owner profiles/recordings and final executable fingerprints stayed
unchanged during these checks.

Four additional hidden frames on the exact final GameTest show the outdoor,
real shop, cured Zombie portraits and Temple crossing endpoint. All assertions
and image inspections pass; 22 private references are now retained. Earlier
pre-style records remain historical evidence. This closes their revision gap,
not the visible-input, heard-media or graphical long-play acceptance gap.

Private results are under `final-artifact-acceptance/` in the ignored November
24 audit root. Original assets, saves, images, raw logs and detailed tables stay
outside Git. Production replay still bypasses expected-state/RNG assertions;
the saved snapshots are compared externally at the stated scope.

## Verified behavior repairs and interface packets

The two code lanes are merged into `codex/mm7`. Telekinesis has seven
failure-first recipient regressions and ten final cases; paperdoll has three
failure-first replacement cases and three passing controls across 25 scenarios.
The combined focused MM7 selection passes 47/47, and MM6 controls pass 10/10.
Independent review found no concrete production issue. These are the fifteenth
and sixteenth repairs in this audit; the installed helper remains the earlier
fourteen-repair `3dd3a3eec` until fresh merged-source acceptance and replacement.

Three test-only hidden interface packets pass: five character views, fifteen
books/maps/spellbook views, and nine frontend/menu views. All 29 images were
inspected, including a populated RAMFS Load panel; no blank/broken panel or
obvious clipping was found. Eight unsafe destination probes refuse as expected.
Initial navigation/constructor-timing fixture failures are retained separately;
they are not production defect findings. The accepted reference set now has 51
images. The source is still limited to canonical 640×480 hidden frames, without
ordinary Mac interaction, display-scale, audible or graphical long-play claims.

See the committed [Telekinesis handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-telekinesis-recipient.md),
[paperdoll handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-paperdoll-replacement.md),
[interface packet handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-interface-capture.md)
and [frontend packet handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-frontend-capture.md).

## Investigated scope and boundaries

- **Telekinesis event recipient:** the picker puts the caster into recovery,
  changing the active member before a cauldron/barrel or face event runs.
  Existing tests cover party food/items, not the character receiving a bonus.
  The verified repair supplies explicit MM7 caster context while preserving
  recovery and all default/MM6 event behavior. This intentionally improves an
  inherited quirk; native parity is not the repair's claim. See the
  [upstream report](https://github.com/OpenEnroth/OpenEnroth/issues/2786) and
  [proposed event-context approach](https://github.com/OpenEnroth/OpenEnroth/pull/2989).
- **Paperdoll replacement:** an early Spear-mastery guard rejects a held sword
  or dagger before deciding whether the click replaces the main hand or equips
  the offhand. Actual-input tests prove ordinary main-hand replacement and item
  conservation, retaining mastery restrictions for actual offhand use.
  The original engine has the same guard; this is an intended transaction
  improvement, not a demonstrated fork divergence.
- **Monster preference count:** a parsed/saved count has no located attack
  consumer. Bounded native/source tracing corroborates current melee,
  projectile and area targeting. Shot x2/x3 uses a separate field; the count
  remains preserved metadata. No new target fanout is justified. This is not
  a whole-program alias proof, native execution or authorial-intent claim.

Only two code-changing scopes run concurrently. Each temporary lane is bounded
to at most three major thrusts, then verified and consolidated into `codex/mm7`.
The shared owned test build is serialized; the dependency unit and installed
app stay fixed until a verified integration. Claude retains MM6 ownership.

See the [completion matrix](MM7_AUDIT_COMPLETION_MATRIX_2026-11-25.md) and
[current work board](../agent_comms/CURRENT_WORK.md).
