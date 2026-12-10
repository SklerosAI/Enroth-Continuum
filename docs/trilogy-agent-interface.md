# Trilogy agent interface

Planned machine-readable gameplay interfaces and outcomes for an agent to play MM6, MM7 and MM8.

## Status and scope

The owner requests this trilogy-wide update on 2026-11-27 for eventual agent play. It is planned work after MM8
delivery. Its order relative to the other deferred features is not set. No agent-play interface or agent controller
is implemented by this plan.

Cover the whole play loop in each game, including character creation, exploration, conversations, combat, quests,
inventory, services, menus, saving, loading and campaign completion. Include machine-readable endings and other
terminal outcomes so an agent can tell when its task or campaign is complete.

## Planned contract

| Surface | Required information or behavior |
| --- | --- |
| State | Title, build, session, current screen, map, position, time, party and roster, character progression, inventory, nearby entities, quests and available interactions. |
| Actions | Discover valid actions and submit bounded input or commands for movement, interaction, dialogue, combat, spells, menus and save/load. Report completion or a reason for refusal. |
| Events | Structured changes, prompts, action results, transitions, quest progress, combat results and errors, with ordering and enough context to relate them to the preceding action. |
| Outcomes | Explicit campaign completion and ending branch, party defeat, session closure, interruption, unsupported behavior, error and a request for player input. Keep these outcomes distinct. |
| Timing | Define action boundaries, frame or tick advancement, pause behavior and bounded waits so an agent can observe the result before choosing its next action. |
| Compatibility | A versioned common contract with explicit title capabilities, native ID mappings and game-specific behavior. Preserve each title's rules and save format. |

An ending must come from the game's actual completion state. A closed window, absent dialogue, a paused session or
party defeat must not be reported as a campaign win. Preserve the title's ending variants and distinguish recoverable
defeat from campaign completion.

Use stable identities for party members, maps, entities and actions. Report unavailable capabilities explicitly.
Keep game-specific details available where an agent needs them instead of treating MM6 or MM8 values as MM7 values.

## Atlas and existing foundations

Atlas records this as one planned capability spanning all three games. Future Atlas integration should select the
campaign and agent session, show progress and the current prompt, expose start/stop or return-to-player controls,
and display the reported final outcome. Observation, action and session records remain local under the project's
[source and privacy rules](source-and-privacy.md).

Reuse the existing engine controller, input-based tests, deterministic traces and save/load gates where suitable.
The stable external contract, per-title coverage and agent-driven campaign acceptance are future work. Select the
transport and agent implementation during that work.

## Future delivery gates

1. Define observations, legal actions, ordered events and outcome schemas, including title and capability metadata.
2. Add adapters for all three games and verify the same common contract against each title's own data and rules.
3. Demonstrate agent-driven creation, exploration, dialogue, combat and save/relaunch/load in isolated sessions.
4. Demonstrate each campaign's actual completion and ending outcome through the normal game path.
5. Keep MM6/MM7/MM8 regression and save-durability gates passing as these interfaces are added.

The cross-game character interpreter is a separate planned capability. It can share identities and session metadata
with agent play, while party transfer remains an explicit operation.

## Deferred environment generation

[Enroth Architect](enroth-architect.md) is the separate Phase IV plan for content creation after all three games reach
functional completion. It could supply reproducible, headless environments for Theseus, the separate game-playing AI
project in the Skleros AI ecosystem. This page continues to own gameplay observation, action, event and outcome
contracts. Architect owns proposed generation and content validation. Neither project requires the other for its
core use, and Theseus playtesting is a future extension rather than a prerequisite for human content creation.
This connection changes neither plan's authorization nor the unresolved order of deferred work after MM8 delivery.

## Source

- Owner request, 2026-11-27, for machine-readable interfaces across all three games and eventual agent play.
- [EngineController.h](../src/Engine/Components/Control/EngineController.h)
- [TestController.h](../test/Testing/Game/TestController.h)
- [GameTestMain.cpp](../test/Bin/GameTest/GameTestMain.cpp)
- [Atlas page](../launcher/Atlas/index.html)

See also: [Project overview](project-overview.md), [Testing](testing.md), [Atlas](mods-and-atlas.md), [Cross-game characters](cross-game-characters.md), [MM8 status](mm8-status.md)
