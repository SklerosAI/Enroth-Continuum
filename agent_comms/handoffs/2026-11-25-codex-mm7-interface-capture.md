# MM7 character and book capture packets

Two opt-in tests are prepared on `codex/mm7-paperdoll-replacement`. They complete the
second and third thrusts of this managed checkout, following the separately verified
paperdoll replacement repair. Both filters, including the `ca68fcd40` local safety
amendment, compiled and passed centrally. All twenty final images match the independently
inspected original output byte for byte, and the bounded destination-refusal probes
passed. No lane build, owned-source overlay, production helper change or installed-app
operation was performed by this lane for these packets; the content lane composed and
built the test-only files centrally. This checkout is frozen at exactly three thrusts,
ready for consolidation and retirement.

## Scope

`GameTests_MM7InterfaceCapture.cpp` contains two isolated MM7 tests:

- `MM7InterfaceCapture.DISABLED_CharacterScreens`: Stats, Skills, Awards, Inventory and
  the inventory rings overlay. The fixture equips a legal Knight with visible sword,
  shield, armor, cloak, boots and ring, gives the backpack several differently shaped
  items, and sets one existing award. Real keys select the four tabs; an actual mouse
  click opens the rings detail overlay. Screen, window and tab are asserted.
- `MM7InterfaceCapture.DISABLED_BooksAndSpellbook`: quests, autonotes, journal,
  calendar, outdoor map, indoor map and all nine spellbook schools. Existing new-game
  quests, one existing autonote and an isolated history timestamp provide book content.
  The indoor map uses an existing Temple entrance placement. Two promoted caster
  fixtures use the actual class mastery caps and corresponding learned spell counts;
  normal cast input opens the spellbook, and real school buttons change each page.
  These are UI fixtures, not campaign progress or spell-effect acceptance.

The only shared plumbing is one CMake entry and exactly two MM7-only allowlist entries
in `GameTestMain.cpp`. The required disabled-test opt-in and exact-filter restrictions
are retained. Content's independent frontend packet owns a separate test translation
unit and additive registration; it is outside this checkout's scope.

The local draw helper reads the framebuffer without presentation and asserts that
screen, game state and current menu identity survive drawing. It does not set
`SCREEN_GAME` or force a playing game state. Every image requires a real renderer,
640×480 output, a nonuniform frame, and a hidden non-grabbing window with relative
mouse mode off. The safety amendment explicitly requires RAMFS and checks a canonical
owner-only temporary directory, with no existing or symlink base/derived output.

## Actual immutable-packet verification

Both exact filters returned zero on the composed GameTest SHA256
`af0ea917d4b9e12846e5f250f87703ea367ab4c091ceca065a5833c131f5966a`, using
exact Interface source from `ad7562c27`. Five character frames and fifteen book/school
frames were produced at 640×480. The runs used fresh owner-only canonical temporary
directories; owner profiles/recordings fingerprints and the tested binary were
unchanged, temporary directories were removed, and network/owned-prefix/owner-data
writes were denied by the runner sandbox. Private results are under
`local-game-data/mm7/audit-2026-11-24/frontend-capture/interface-characters/` and
`interface-books/` in the primary checkout. Screenshots and original text remain private.

All twenty images were independently viewed. Stats and skills columns, award text,
tabs, backpack grid and controls are legible and correctly bounded. The equipped
paperdoll layers fit the body panel; the ring detail view displays its occupied ring
slot and empty remaining slots. The fixture's equipment is green because the existing
`CharacterUI_DrawItem` unidentified-item branch deliberately applies that tint; these
captures therefore verify item layers and silhouettes rather than untinted colors.
No blank or missing panel or obvious clipping was seen.

Quest, autonote, journal and calendar content is readable with intact art and controls.
The outdoor map retains new-game fog and the indoor map shows only the explored entry
area, so these are sparse-map rendering checks, not complete-map acceptance. Each of
the nine spellbook schools has distinct visible art, learned-spell glyphs, school tabs
and matching selected-school label. The assertions confirmed the page changed through
real input. No spell effect, visible interaction or sound was exercised.

## Final composed acceptance

The final composed GameTest SHA256 is
`a8503f65f33c142e06464833103d15b22f14f029da7f13c68384ba9c19ce9eb7`.
Exact Interface source matches `ca68fcd40`. Both exact Interface filters passed again,
producing five and fifteen PNGs, and all twenty image hashes match the independently
inspected `ad7562c27` output above. The composed independent frontend filter also
passed with nine images; its detailed visual acceptance belongs to the content lane.

Eight expected destination refusals passed: an existing base file, dangling base-file
symlink, symlink parent and mode-0755 parent were each refused by the Interface shared
guard (through the CharacterScreens filter) and by the separate frontend packet. No
derived image was written; existing sentinels were unchanged, and temporary directories
were removed. These are four Interface guard scenarios plus four frontend scenarios,
not eight different Interface scenarios or separate probes of both Interface filters.
Derived-output collision guards and other invalid path forms remain statically reviewed
without a separate negative probe claim.

Private final evidence is in the primary checkout under
`local-game-data/mm7/audit-2026-11-24/frontend-capture/`: `final-summary.json`,
`final-interface-characters/result.json`, `final-interface-books/result.json`,
`final-guard-refusals/results.json` and `source-after.json`. The source ledger confirms
the exact test-only additions; dependencies and raw/installed helpers were unchanged.
The final runs also preserved owner profiles/recordings and the tested binary, and
removed their validated temporary directories. No production-artifact rebuild or
installation is implied by this composed test-binary acceptance.

## Verification commands and pass criteria

Use the centrally composed GameTest binary, owned MM7 data and the frozen test-data
directory. Set all optional MM7 mods off/unset their private directory using the same
clean environment as the established hidden capture runner. Run one process at a time:

```sh
MM7_INTERFACE_CAPTURE_PATH=/private/tmp/mm7-interface-capture-PRIVATE/frame.png \
  "$GAME_TEST" --game mm7 --data-path "$MM7_DATA" --test-path "$TEST_DATA" \
  --offscreen-gl --gtest_also_run_disabled_tests \
  --gtest_filter=MM7InterfaceCapture.DISABLED_CharacterScreens

MM7_INTERFACE_CAPTURE_PATH=/private/tmp/mm7-interface-capture-PRIVATE/frame.png \
  "$GAME_TEST" --game mm7 --data-path "$MM7_DATA" --test-path "$TEST_DATA" \
  --offscreen-gl --gtest_also_run_disabled_tests \
  --gtest_filter=MM7InterfaceCapture.DISABLED_BooksAndSpellbook
```

Replace the placeholder temp directory with a fresh canonical mode-0700 directory
directly under `/private/tmp`, with the `mm7-interface-capture-` prefix; the tests do not
create it. The input must be a normalized `.png` path. The base file is not written;
it and every derived output must be absent and not symlinks. Each view writes a named suffix. Five and
fifteen PNGs respectively must exist, be nonblank and be inspected privately for
layout, clipping, text, icons, paperdoll and school art. Preserve the logs, exact
binary/input fingerprints and images in ignored audit storage. The test profile
continues to use the existing in-memory filesystem; no disk-profile flag is used.

Do not mark visible input, audio, full interface coverage or production-artifact
acceptance from these test-only packets. No frontend screens, combat spell effects,
party creation or full native behavioral parity are covered here. No original game
text, geometry table or screenshot is added to Git.
