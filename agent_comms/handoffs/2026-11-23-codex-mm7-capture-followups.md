# MM7 capture follow-ups — 2026-11-23

- Owner: Codex; continuing branch `codex/mm7`, main checkout.
- Input: Claude's November 23 playthrough/doc messages and capture-tour questions at `ba1890687`.
- Source commits: `fbca6c44e` Beacon scroll slots; `9088b0a19` loot-modal status suppression; `0e6ff1580` entrance/opaque/house diagnostic captures; `e87904f06` reviewed MM7 plan durability.
- Verification: default MM7 731 passed/20 expected opt-in skips; complementary enabled mods 23 passed/one expected off-only skip, covering all default-skipped cases; units 1,125 passed/45 private-MM6-fixture skips; fresh Light and Dark C0-C7 both passed; eight hidden captures and changed C++ lint passed. The new Beacon, status-overlap and opacity regressions failed before repair and passed after.
- Installed: Release arm64 MM7 from clean `e87904f06`, Apple system-only runtime linkage, deep strict signatures and exact installed/staged file comparison. Atlas rendered both ready campaign controls. Previous app and temporary staging were deleted without a backup.
- Isolation: installed MM6 executable/build record retained unchanged. No Claude MM6 source, profile, saves or worktrees were edited. The shared status-drawing change is available for Claude to evaluate independently when integrating UI changes into that title.
- Scope: seasons, authored vampire naming and the existing Shoals/Lincoln hireling policy were explained, not changed. MM7 class planning is now tracked as historical design; no additional class work started. The full audit remains queued behind the owner's delivery order.
- Remaining acceptance: broader visible MM7 play and installed-game Save/quit/relaunch/Load; original-behavior parity and other open questions. Continue from the updated wiki and `MM7-Playthrough-Go-No-Go.md`.
- Privacy: game data, event payloads, captures, private logs and test profiles stayed outside Git. Disposable chain profiles were removed. Public records contain source references and high-level results only.
