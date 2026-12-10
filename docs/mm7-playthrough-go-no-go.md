# MM7 playthrough go/no-go

Whether MM7 is ready for an end-to-end playthrough and what the recorded automated verdict establishes.

## Verdict

The installed `96cf08e84` passes the December 10 full guarded matrix, hidden GPU/map-entry/repeated-process
checks and headless copied-owner save checks with the new renderer and generated artwork off. Signed installed
code identity passes, original owner saves remain unchanged and superseded bundles are removed. The owner explicitly
deferred visual testing. Full ordinary campaign, native save/quit/relaunch, input and audible acceptance remain open.
Earlier SSD-unmounted and ending-chain results retain their historical identities. See
[MM7 status](mm7-status.md#december-10-headless-renderer-installation).
Use [MM7-R1 through R5](remaining-work-plan.md#mm7-remaining-order) for remaining work after authorization.

### Historical automated verdict

**November 26 installed `0c6f95bab`: automated MM7 playthrough GO. Identity and copied-save loads pass.**

The earlier installed `6e779e1dd` identity and copied-save evidence remain historical.

Full ordinary Mac, audible and long graphical acceptance remain open.

The default and enabled-mod gates, fresh save pairs and Light, Dark and war-dark ending chains pass for the
November 26 source-owned Release test artifact. The default suite also passes after the MM6-only initialization
repair at `8bf46bef1`. The earlier `6e779e1dd` helper inputs are byte-identical to that runtime, and the remaining
changes are MM6 test fixtures and documentation. That earlier installed app matched its candidate and passed signature,
architecture, linkage and provenance checks. Copied-save production-helper snapshots match staging, and original
saves and settings remain unchanged. The November 25 installed record remains historical.
The later frozen `0c6f95bab` runtime repeats the full default/enabled MM7 matrix and established baseline durability
and ending chains, with the session status panel included. Its refreshed metadata, signed installation and bounded
copied-save checks pass. Original protected files are unchanged, and a fresh verified safety copy is retained.
[MM7 status](mm7-status.md#final-installed-candidate) holds the current results and each artifact's identity.
Ordinary graphical acceptance remains separate.

The later owner revision removes Dragoon promotion elemental damage and retires its damage test. It preserves the
class's creation, progression and save behavior. The consolidation also includes a shared rest-overlay lifetime
repair with an MM7 input regression. These source changes pass the MM7 matrix and fresh-process durability gates
at `fe4cdeab7` and are included in the installed replacement. See [Dragoon](mm7-dragoon.md).

## Systems

| System | Recorded readiness | Remaining boundary |
|---|---|---|
| Launch and party creation | Headless GO and current bounded native launch | Broader focus, creation and owner-input contexts |
| Save, load and quick save | Atomic writes, structural preflight, selected fresh-process and owner-copy admissions pass | Every legacy state and production-helper Save action |
| Main quest and promotions | Both alignment endings, war-dark alternative and promotion endpoints execute | Long ordinary graphical campaign |
| Maps, travel and side quests | All maps have bounded runtime references and selected routes have input coverage | Every room, route, schedule and interaction combination |
| Spells, items and combat | Reviewed consumers and focused regressions pass | Named native/reference questions and unexercised combinations |
| Vanilla and private mods | Default and enabled complement pass with title/profile isolation | Ordinary visible toggle, relaunch and owner transaction |
| Interface and Atlas | Inspected hidden game frames, native menu plumbing and WebKit navigation pass | Physical Mac input, display scales and native commands |
| Music, sound and movies | Decoding and representative hidden presentation pass | Current heard-media acceptance |
| Recording | Current nonvideo native launches finalize complete journals | Ordinary owner-play diagnostic context, not deterministic replay |
| Successive titles | Title locks and preserved sibling helper checks pass | Ordinary visible save/reload across title sessions |

The [audit page](mm7-audit.md) distinguishes reviewed facts, intentional fork improvements and unresolved native
questions. The full audit remains open at its ordinary Mac, audible and long-play scope.

## Re-evaluation

A new player-reachable crash or failed durable save invalidates the corresponding GO. Changed runtime paths need
the affected checks in [testing](testing.md#required-regression-cadence), with campaign chains at their affected
transaction or campaign milestone. A new installed candidate receives its required final checkpoint and provenance
review. Compatible historical evidence is not relabeled as a new run. An expected
Dragoon-off refusal preserves the selected custom-class save and is part of the supported toggle behavior.

Old upstream reports and general non-exhaustiveness are not automatically new blockers. A fresh end-to-end wrapper
run is separate from the accepted source-owned component milestone. Public release work is optional.

## Source

- [MM7AtomicSaveFile.cpp](../src/Engine/MM7/MM7AtomicSaveFile.cpp),
  [MM7SaveValidation.cpp](../src/Engine/MM7/MM7SaveValidation.cpp)
- [GameTests_MM7DisposableSave.cpp](../test/Bin/GameTest/GameTests_MM7DisposableSave.cpp),
  [MM7CampaignChain.h](../test/Bin/GameTest/MM7CampaignChain.h)
- [GameTestMain.cpp](../test/Bin/GameTest/GameTestMain.cpp), the registered checkpoint pairs
- [probe_mm7_owned_save.py](../tools/probe_mm7_owned_save.py)

See also: [MM7 status](mm7-status.md), [MM7 audit](mm7-audit.md), [Dragoon](mm7-dragoon.md), [Testing](testing.md)
