# MM7 character and book capture packets

Two opt-in tests are prepared on `codex/mm7-paperdoll-replacement`. They complete the
second and third thrusts of this managed checkout, following the separately verified
paperdoll replacement repair. Compilation, execution and visual acceptance are pending.
No build, owned-source overlay, production helper change or installed-app operation was
performed for these packets.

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
mouse mode off. Visual inspection remains necessary after those assertions pass.

## Verification commands and pass criteria

Use the centrally composed GameTest binary, owned MM7 data and the frozen test-data
directory. Set all optional MM7 mods off/unset their private directory using the same
clean environment as the established hidden capture runner. Run one process at a time:

```sh
MM7_INTERFACE_CAPTURE_PATH=/private/tmp/mm7-interface-PRIVATE/frame.png \
  "$GAME_TEST" --game mm7 --data-path "$MM7_DATA" --test-path "$TEST_DATA" \
  --offscreen-gl --gtest_also_run_disabled_tests \
  --gtest_filter=MM7InterfaceCapture.DISABLED_CharacterScreens

MM7_INTERFACE_CAPTURE_PATH=/private/tmp/mm7-interface-PRIVATE/frame.png \
  "$GAME_TEST" --game mm7 --data-path "$MM7_DATA" --test-path "$TEST_DATA" \
  --offscreen-gl --gtest_also_run_disabled_tests \
  --gtest_filter=MM7InterfaceCapture.DISABLED_BooksAndSpellbook
```

Replace the placeholder temp directory with a fresh owner-only normalized directory;
the tests do not create it. Each path must be a normalized `.png` under `/private/tmp`
or `/tmp`. The base file is not written; each view writes a named suffix. Five and
fifteen PNGs respectively must exist, be nonblank and be inspected privately for
layout, clipping, text, icons, paperdoll and school art. Preserve the logs, exact
binary/input fingerprints and images in ignored audit storage. The test profile
continues to use the existing in-memory filesystem; no disk-profile flag is used.

Do not mark visible input, audio, full interface coverage or production-artifact
acceptance from these test-only packets. No frontend screens, combat spell effects,
party creation or full native behavioral parity are covered here. No original game
text, geometry table or screenshot is added to Git.
