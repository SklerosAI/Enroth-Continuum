# Local status

The owner's Mac as it stands on 2026-11-25. This page holds no game assets. Title status lives in
[Campaign Status](../.llm-wiki/Campaign-Status.md) for MM7 and in `docs/mm6-campaign-status.md` on `claude/mm6` for MM6.

## Machine

Apple M2 MacBook Air with 16 GB of memory, macOS 27.2.1 (26B131), arm64. The data volume is 228 GiB APFS and is
shared with the owner's other work, so free space is the binding limit.

## Toolchain

Everything the project adds lives in `~/enroth-tools/`. Homebrew and Anaconda stay installed for other work, and this
project never builds against them.

- `env.sh` sets a clean `PATH` (the venv, `~/enroth-tools/bin` and the system directories), unsets compiler and
  library variables, points `OPENENROTH_MM7_PATH` at the private MM7 data and configures ccache.
- `venv/` holds CMake, Ninja and the Python the build and test targets use.
- ccache lives in `ccache/` with a 2 GB cap.
- `bin/` holds `enroth-build`, `enroth-capture`, `enroth-capture-loop`, `play-mm6` and a source-built `innoextract`.

Builds go through `~/enroth-tools/bin/enroth-build <target> ...`, run from a checkout root that has `build/`
configured. It sources `env.sh`, holds one of two machine-wide build slots under `/private/tmp/enroth-build-slots`
and runs `cmake --build` niced with three jobs. Never delete a slot directory while another build holds it.

## Game data and profiles

Original GOG installers and bonus files stay in the ignored `local-game-data/mm6`, `mm7` and `mm8`. The extracted
data and every profile live under `~/Library/Application Support/Enroth Continuum/`.

| Title | Data | Atlas profile |
| --- | --- | --- |
| MM6 | `Game Data/MM6/app` | `Profiles/MM6-Atlas` |
| MM7 | `Game Data/MM7` | `Profiles/MM7-Atlas` |
| MM8 | `Game Data/MM8` | None yet, no MM8 helper exists |

`Profiles/MM6` is the profile `play-mm6` uses for a playtest of a local Release build. The upstream OpenEnroth MM7
button in the Atlas would use `Profiles/MM7-OpenEnroth`, but `/Applications/OpenEnroth.app` is not installed, so that
button has nothing to launch. `~/.openenroth` and `~/Library/Application Support/OpenEnroth` no longer exist.

## Installed app

`/Applications/Enroth Continuum.app` is the Atlas. It carries two helpers.

| Helper | Version string | Built from |
| --- | --- | --- |
| `Contents/Helpers/MM6.app` | `ECv0.1.1-255-g626f5f431` | `claude/mm6` at `626f5f431`, Release arm64 |
| `Contents/Helpers/MM7.app` | See signed BUILD-INFO | `codex/mm7` runtime `abc24bdafc65`, Release arm64, source-owned media libraries |

The current [source-owned component milestone](MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md) passes build, tests and
installation. The fresh complete tracked-source archive `abc24bdafc65` passes exact-artifact 806/55/unit/MM6
gates, 80 fresh durability children, owner/helper loads and final UI/map checks. There is no current
archive/overlay exception. The complete validated nine-archive/23-notice dependency unit is unchanged; current
retained `source/`, `build/` and provenance live under `~/enroth-tools/mm7-owned-20261125/final-abc24bdafc65/`.
Earlier fa27/3dd milestones remain historical. This is the component route, not a fresh current end-to-end
wrapper run.

All 13 final postflight checks pass; the superseded raw 3dd helper was retired with its record. Postflight free
disk is about 37.88 GiB, distinct from the sampled build minimum of 38.21 GiB.

The install record is [Release Milestones](../.llm-wiki/Release-Milestones.md). The MM7 playthrough verdict is
[MM7 Playthrough Go/No-Go](../.llm-wiki/MM7-Playthrough-Go-No-Go.md), and the MM6 one is
`docs/mm6-playthrough-go-no-go.md` on `claude/mm6`.

## Owner runtime rules

- No Docker and no devcontainer. Use the native `~/enroth-tools` toolchain.
- Current owner instruction: work fully headlessly with periodic hidden captures. Visible launches require a later
  change to that instruction.
- During concurrent title work use direct title-locked capture commands into the audit's private directory. The
  shared `enroth-capture` helpers can select another title's binary and prune both title folders. The general
  rolling collector has a 100-image cap; this audit retains 127 curated references (22 prior + 29 final UI + 76 reviewed map frames), with failed attempts separate without pruning
  Claude's active captures.
- Continuous MM7 screen recording keeps only the last two minutes. A clip is kept only when the owner asks, or on an
  abnormal exit.
- An Atlas install replaces the old app in place. No old app version, rollback copy or `ditto` backup is kept. Git is
  the record, and a bad build is rebuilt from a commit.
- Anything that accumulates (saves, clips, sessions, logs, caches) needs an explicit cap.
- Keep at least 10 GB free on the data volume at all times. Check `df -h /System/Volumes/Data`, load and swap before
  build-heavy work.
- Keep the installed MM7 helper fast. MM6 work must not slow it.
- Keep MM6, MM7 and MM8 data, profiles and helpers separate. A title screen, parser probe or partial map load is not a
  playable campaign.
