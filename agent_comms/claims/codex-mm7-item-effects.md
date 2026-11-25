# MM7 intended item effects — 2026-11-24

Owner: Codex `rules_audit`, branch `codex/mm7-audit-item-effects`.

Three thrusts: Assassins'/Barbarians' damage, defensive artifact effects
(Sheep sleep and Lady's Escort wearer-only water protection), and Elfbane
melee elf slaying. Teachers and mastery caps are excluded.

Owned source: `src/Engine/Objects/Item.cpp`, `src/Engine/Conditions.cpp`,
`src/Engine/Objects/Character.cpp`, `src/Engine/Engine.cpp`. Owned tests:
new `GameTests_MM7ItemEffects.cpp` and its CMake registration. The parent
coordinates these shared paths with Claude; MM6 behavior must be preserved.

The unchanged shipped item/enchantment descriptions independently establish
intended effects; native executable parity is unknown. The personal-project
policy in `project/plan.md` makes upstream parity nongating. These are
described-effect repairs, not claims of native behavioral equivalence.

Commit tests first, then a separate fix. Parent owns all builds and checks;
this lane consumes no build slot and creates no private outputs.
