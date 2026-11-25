# MM7 character and book capture packets

- Owner: Codex runtime-audit subagent, same `codex/mm7-paperdoll-replacement` managed checkout.
- Thrusts two and three of this checkout's three-thrust cap: character Stats/Skills/Awards/Inventory; books/maps/spellbook.
- Exact new scope: `test/Bin/GameTest/GameTests_MM7InterfaceCapture.cpp`, its one-line CMake registration, exactly two MM7-only filters in `GameTestMain.cpp`, this claim and capture handoff.
- Filters: `MM7InterfaceCapture.DISABLED_CharacterScreens` and `MM7InterfaceCapture.DISABLED_BooksAndSpellbook`.
- Normal input and actual screen/tab assertions. Preserve screen/game state when drawing. Require a hidden non-grabbing real renderer and validated temporary PNG destinations; use the existing RAMFS test profile.
- No front-end/party-creation/menus this round, no new production edits, builds, owned-source overlays, installation or visible launch. Content owns serialized build access until explicitly released.
- Original content screenshots and raw observations remain private. Runtime acceptance is pending compilation/captures and image inspection; counts alone are not visual proof.
