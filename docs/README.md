# Enroth Continuum docs

The project's knowledge base: how the engine and the MM6 port work, where each title stands, and how to build, test
and contribute. Start here.

Enroth Continuum is a source fork of [OpenEnroth](https://github.com/OpenEnroth/OpenEnroth) that runs Might and Magic
VII, provides an MM6 alpha and an MM8 opening-area playtest. The [project overview](project-overview.md) has the scope
and title boundaries. Complete campaign and audit acceptance remain distinct from bounded playtest readiness.

## Checkout scope

This checkout carries `codex/mm8`. Current title behavior follows the source on its continuing branch.
This checkout carries `codex/mm7`. Current title behavior follows the source on its continuing branch.
Use `codex/mm7` for MM7, `claude/mm6` for MM6 and `codex/mm8` for MM8. Locate them with
`git worktree list`. The installed app has separate per-helper build records and can differ from this checkout.
For MM8's current status and execution order, read these files on `codex/mm8`:

```sh
git show codex/mm8:docs/mm8-status.md
git show codex/mm8:docs/mm8-validation-plan.md
```

The December 12–13 MM8 100-outcome source milestone is complete. [MM8 status](mm8-status.md) owns its accepted
scope and final regression. Complete campaign, original-save compatibility, required-mod combinations and physical
Mac delivery remain separate. The installed app and owner saves are unchanged by this source milestone.
The December 12 owner instruction authorizes documentation cleanup followed by MM8 development in ten-item
rounds. Resume in the continuing MM8 checkout after cleanup, with the affected build and tests after each round.
The current owner request covers documentation cleanup and SSD readiness only. MM8 implementation awaits
a new restart instruction. Preserve existing source lanes and unfinished checks in place. MM6/MM7 and artwork
work retain their separate scopes. The continuing MM8 status owns the restart boundary.

## Reading order

For anyone new, human or agent:
1. [Project overview](project-overview.md), for what the fork is and who owns what.
2. [HACKING.md](../HACKING.md), the development rules. It is required reading before any change.
3. [Build and dev setup on macOS](build-and-dev-setup.md) and [testing](testing.md).
4. [Source and privacy](source-and-privacy.md), before touching game data.
5. The status page for your title, [MM6 campaign status](mm6-campaign-status.md), [MM7 status](mm7-status.md) or
   [MM8 status](mm8-status.md).
   Use the [remaining-work plan](remaining-work-plan.md) for proposed priorities and acceptance boundaries.
   Use the [remaining-work plan](remaining-work-plan.md) for the current proposed order and acceptance boundaries.
6. For MM6 work, [MM6 port architecture](mm6-port-architecture.md) and then the topic page for your area.
7. For agents, [agent workflow](agent-workflow.md).

The [index](index.md) lists every page. The [schema](SCHEMA.md) says how pages are written and kept current. Its
first rule is that current source and tests outrank anything written here.

## Pages

- **Status:** [MM6 campaign status](mm6-campaign-status.md), [MM6 playthrough go/no-go](mm6-playthrough-go-no-go.md),
  [MM7 status](mm7-status.md),
  [open questions](open-questions.md), [releases](releases.md)
- **Remaining work:** [trilogy plan](remaining-work-plan.md), including current scope, priorities and playtest triggers.
- **Phase IV:** [Enroth Architect](enroth-architect.md), deferred content creation after all three games are functionally complete.
- **Engine:** [engine architecture and runtime map](engine-architecture.md)
- **Arcomage artifacts:** [The Three Rings of Arcomage](arcomage-three-rings.md)
- **MM8:** [status](mm8-status.md), [asset readiness](mm8-assets.md), [implementation plan](mm8-implementation-plan.md),
  [full implementation to-do](mm8-full-implementation-todo.md),
  [architecture](mm8-architecture.md), [data and rules](mm8-data-and-rules.md),
  [mods and custom characters](mm8-mods-and-custom-characters.md),
  [custom class pack guide](mm8-custom-class-pack-guide.md),
  [custom character artwork guide](custom-character-art-guide.md)
- **MM6 port:** [port architecture](mm6-port-architecture.md), [rules from MM6.exe](mm6-executable-rules.md),
  [characters, items and spells](mm6-characters-items-spells.md), [events](mm6-events.md),
  [combat and monsters](mm6-combat-and-monsters.md), [houses and services](mm6-houses-and-services.md),
  [travel and maps](mm6-travel-and-maps.md), [media and UI](mm6-media-and-ui.md), [save format](mm6-save-format.md),
  [GrayFace patch reference](mm6-grayface-patch-reference.md)
- **Graphics:** [MM6 HD rendering](mm6-hd-rendering.md), shared renderer integration and the separate optional artwork pack.
  The [artwork state](mm6-campaign-status.md#artwork-state) holds progress and the next step.
  [Local image tools](mm6-local-image-tools.md) explains the reference-edit pipeline, CRC rendering and review boards.
- **Tooling:** [gameplay diagnostics](gameplay-diagnostics.md), [testing](testing.md), [build and dev setup](build-and-dev-setup.md),
  [planned trilogy agent interface](trilogy-agent-interface.md),
  [mods and the Atlas launcher](mods-and-atlas.md), [cross-game character plan](cross-game-characters.md),
  [The Three Rings of Arcomage](arcomage-three-rings.md)
- **Process:** [agent workflow](agent-workflow.md), [upstream relationship](upstream.md),
  [source and privacy](source-and-privacy.md)

## History

Until 2026-11-19 the project kept its notes in three trees: `.llm-wiki/` (an LLM wiki built on the CRC
llm-wiki-memory-template), `project/` (per-packet reverse-engineering notes, specs and status files) and
`agent_comms/` (Codex and Claude coordination, claims, handoffs and reviews). This folder replaced all three. Their
durable facts were distilled into the pages above, and the per-packet narratives were left in history.

The MM6 branch kept its old trees through `a927bd004`. Later MM7 audit and mod facts live in the current
MM7 status, audit and Dragoon pages. Read older files with `git show`, for example:

```
git show a927bd004:project/MM6_SAVE_SPEC.md
git show a927bd004:.llm-wiki/log_Enroth-Continuum.md
git ls-tree -r --name-only a927bd004 -- project .llm-wiki agent_comms
```

The live agent mailbox in `agent_comms/live/` was never tracked and stays where it is. See
[agent workflow](agent-workflow.md).

See also: [index](index.md), [schema](SCHEMA.md), [log](log.md)
