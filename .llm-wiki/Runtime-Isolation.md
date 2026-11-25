---
type: concept
up: "[[index_Enroth-Continuum]]"
tags: [architecture, launcher, saves]
---

# Runtime Isolation

The installed Atlas places title-locked MM6 and MM7 engine helpers side by side,
each with its own local profile. MM8 remains reserved and disabled.

## Installed app

The [November 25 audited app](Release-Milestones.md) contains Release arm64 MM7
runtime `abc24bdafc65` with native Atlas controls and inherited MM6 `626f5f431`.
Both retain system-only dynamic linkage, title locks and deep strict signatures.
The replacement was performed headlessly; installed-helper smoke passed, MM6
bundle/build info and profiles/recordings stayed unchanged. Superseded app/stages
were removed, with no retained app backup. Actual Mac control/media acceptance
remains open. The installed MM7 helper now uses source-owned static media libraries;
its [component build/test/install milestone](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md) passes.
The current source is a fresh complete tracked archive, with no overlay exception; final exact-artifact
automated, durability, helper-load and hidden-frame gates pass.

`MM6.app` and `MM7.app` are separate helper slots under Atlas. MM6 uses
`Profiles/MM6-Atlas`; MM7 uses `Profiles/MM7-Atlas`. Atlas clears the other
title’s mod flags and keeps upstream OpenEnroth free of fork mod flags. MM6
has its own All Artifacts and merged Fortune’s Turn choices; MM7 applies its
own choices through Private mods. The HUD X controls non-chest reward rerolls,
while the chest’s Reroll button remains available with X off. MM6 does not
use the MM7 recording collector. Visible Atlas rendering and launch readiness
passed. MM6 on this build is not ready for an end-to-end playthrough: reading a
spellbook ends the game, and the blockers are tracked in
`docs/mm6-playthrough-go-no-go.md` on `claude/mm6`. The MM7 verdict is in
[MM7 Playthrough Go/No-Go](MM7-Playthrough-Go-No-Go.md).

The [Atlas assembler](../launcher/assemble.py) validates bundle identity,
arm64 code and foreign-title rejection, carries existing siblings and media
notices from an explicit Atlas input, and stages outside Applications. Its
build-info records identify each helper’s own source commit and tree.
The title branches are `codex/mm7` and `claude/mm6`. `mm8-isolated-runtime`
identifies a reserved baseline, not an implemented runtime.

Profiles, game installations, saves, backups, and mods remain local. The Atlas is intended to show true per-title readiness and to keep the original campaign experience available alongside optional private mods and eventual transfer features.

The later [MM7 self-contained source gate](MM7-Self-Contained-Source.md) makes a clean Mac build independent of
OpenEnroth-hosted dependency releases and external Git submodules, with permanent upstream attribution. The
installed helper uses the unchanged complete validated source-owned nine-archive/23-notice unit; a fresh current
wrapper end-to-end run is separate.

Source: [project/LOCAL_STATUS.md](../project/LOCAL_STATUS.md), [project/ROADMAP.md](../project/ROADMAP.md), [launcher/README.md](../launcher/README.md), reviewed for the installed checkpoint on 2026-11-25.

See also: [Campaign Status](Campaign-Status.md), [MM7 Self-Contained Source](MM7-Self-Contained-Source.md), [Source and Privacy Boundary](Source-and-Privacy-Boundary.md), [Project Overview](Project-Overview.md), [Agent Handoff](Agent-Handoff.md).

Native launcher menus and Quit/Close/reopen protection are described in [Atlas Native Controls](Atlas-Native-Controls.md). This changes no title routes or profile roots.
