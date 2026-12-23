# Gameplay diagnostics

The optional passive recorder retains a recent engine and process history for the bundled MM6, MM7 and MM8 helpers.

## Recording and retention

Enable **Record diagnostics** in Atlas before pressing Play. The setting applies to all three bundled titles.
The old MM7 diagnostic preference supplies the initial value until the shared toggle is changed. Video recording
is disabled. The recorder uses no screen or microphone capture and supplies no starting save or quest route.

Each launch creates a private session in its title's recording folder. Keep the active recording root on local storage for offline play.
Archived recordings and development caches can remain on an external SSD. The default is
`~/Library/Application Support/Enroth Continuum/Recordings/MM6`, `MM7` or `MM8`. An existing per-title destination
remains selected. Choosing a new common folder creates separate title folders beneath it. The launcher displays
all three paths. Earlier sessions and existing saves remain intact.

Two completed 60-second blocks plus the current block remain for each journal. After warmup this keeps at least the
last two minutes and at most three minutes. A shorter session retains its available history. The window freezes on
exit or crash. Only this session's expired chunks are removed. There is no automatic deletion of older sessions.

## What it contains

- Normalized keyboard, mouse, wheel, text, controller and window events, observed before engine consumers.
- GUI message enqueue, dequeue and clear operations with their numeric parameters.
- Semantic engine output requests, including sound, music and speech identifiers, and changed rendered GUI text.
- Per-frame interval and present timing, 2D draw counts and a draw summary hash.
- Numeric title, screen, map, party position and occupied character HP/MP samples, at most ten times per second.
- Emitted engine log messages at the unchanged configured log level, and stdout and stderr bytes from launch onward.
- Child executable and source identity, arguments, process identity, CPU/RSS samples and final exit or signal status.

Engine and supervisor streams include clock metadata for correlation. Stable runtime, state and GUI text context is
carried into new engine blocks. Raw stdout and stderr payloads use Base64 to preserve bytes and decoding boundaries.

This is diagnostic evidence. It does not contain pixels, audible output, all 3D draw commands, every internal variable
or a deterministic replay. Sound records describe requests rather than proof of audible playback. It does not create
save snapshots or copy macOS crash reports. Proprietary text and local paths can appear in private journals, so
recordings stay outside Git and public documentation.

## Interpreting a session

Start with `diagnostic-guide.json`, then read `process.json` for the exact helper/source identity and both status files
for recording integrity. New Atlas sessions include the guide before the child starts. It travels with a copied
session and explains the legacy warning patterns below. Older sessions may lack the guide or use the older wording.

| Observation | Meaning and next check |
|---|---|
| MM6 sound IDs `1403`, `1443` or `1453`, with empty filename `()` | Verified empty villager idle slots. Expected silence. Other empty native slots also have no sample. |
| `ffmpeg: unable to find audio stream` in older builds | Check the movie. MM6 Bank is silent. Optional missing audio is expected. Codec errors and missing required video remain failures. |
| `Unhandled message type: 0` in older builds | A button with no click action, such as an HP/MP hover area. Other unhandled message IDs require investigation. |
| Nonempty missing sound filename, decoder failure, save/load refusal or exception | Investigate the named resource or operation. Do not classify it as expected from the patterns above. |
| Clean exit, complete recording, matching sequences and no gaps | Recording integrity passed. Gameplay, saves, audible playback and visual correctness still need their own checks. |

Current source skips empty sound slots, traces optional missing movie audio and ignores no-action clicks.
Warnings remain enabled for named missing sound files, real decoder failures and other unhandled UI messages.
The regression `MM6Diagnostics.OptionalMediaAndHoverOnlyButtons` exercises the expected cases and checks that a
named missing sample still warns. The rolling window cannot establish what happened earlier in a long session.

## Bounds and failure handling

The engine writer uses an asynchronous bounded queue and three blocks capped at 32 MiB each. The supervisor keeps
three output blocks capped at 64 MiB each with a bounded pending queue. Process metadata and status files are small.
This bounds each running session, while retained sessions continue to consume space until the owner removes them.
Atlas refuses to start recording below its free-space floor or into protected profile, data, mod or backup paths.
The supervisor pins the prepared session's canonical path, volume, ownership and private marker.

Queue overflow, an oversized diagnostic record, unavailable storage or an unsupported observed payload marks the
record incomplete. Recording failure does not kill the game. A crash can leave a partial final JSONL line or the most
recent unflushed data. Inspect status before relying on a journal. A clean session requires the supervisor's final
complete state and the engine's stopped state with equal accepted and written sequence counts and no reported gap.

## Installed delivery checks

Run these checks against one installed candidate and record its Atlas and per-title helper build identities. Use an
isolated macOS test account for Atlas fault and permission cases. Atlas resolves its MM8 profile in that account's
Application Support folder. For ordinary installed-helper checks outside Atlas, pass a fresh private `--user-path`
and the title's game data path. Keep the account's test profiles and all receipts outside the checkout.

1. **Recording on and off.** Use the Atlas switch and a private writable destination. Relaunch Atlas to check
   that the requested setting persists. With recording off, launch MM8, use keyboard and mouse, and quit. Confirm
   that no session appears. With recording on, repeat and confirm a fresh MM8 session with input, engine output,
   frame and process samples. Check that video stays off and the session works with screen and microphone access
   denied. Separately, deny access to the selected disposable destination, then verify the warning, absence of a
   launched helper and absence of a fallback journal. Restore access and repeat the same launch successfully.
2. **Quit and crash.** After ordinary Quit, verify Atlas's return message, the helper and supervisor have exited,
   the collector reports exit code zero and no signal, and both journals finish cleanly. In an isolated profile,
   use the authorized fatal case and check Atlas's unexpected-exit notice, any local OS crash report, and the
   collector's matching nonzero return code or signal. Record the exact cause. For an eligible gameplay crash,
   also load the dedicated crash slot in a fresh process and compare the ordinary save files before and after.
   Record the crash journal's completeness separately from the exit reason. Test the normal and fatal paths in
   separate sessions.
3. **Retention and long play.** Keep recording on through active MM8 play beyond a fourth one-minute bucket.
   Sample once after warmup, at intervals through the play session, and just after ordinary Quit. Collect comparable
   play windows with the same display and frame cap. A 30-minute sample with checks at 5, 15 and 25 minutes gives
   comparable early and late windows. Record elapsed time, RSS range and peak, CPU median and p95,
   frame interval and present median and p95, journal bytes, and profile bytes. Include a repeat of the first scene
   near the end to distinguish warmup from sustained growth. Compare early and late bucket IDs. Each journal must
   retain at most three chunks within its byte cap, and expired chunks from this session must disappear. Earlier
   sessions must still exist. Check that the exact helper and supervisor processes exit and that this session's
   bytes stop changing. Repeat title launches in the order MM8, MM6, MM7, MM8 with independent profiles and journals.
   Verify each helper's identity and cleanup, and compare like-for-like MM8 samples across the two launches.
4. **Ordinary installed save and media.** Use physical keyboard and mouse to make a named manual save in MM8 after
   observable progress. Record its identifying party/map state and confirm a real preview in Load. Quit normally,
   confirm the helper exits, and relaunch the same installed helper. Select the slot via Load, confirm the recorded
   state and continue moving or interacting. Record heard music, an effect and speech where available, and check
   a visible movie and its return to gameplay. Engine sound requests and headless save tests provide separate evidence.

The read-only [session summary tool](../tools/summarize_diagnostic_session.py) reports observed bucket IDs and bytes,
retained frame and process distributions, helper identity, exit agreement, and any partial trailing lines. Run it
at each sample point to retain numeric evidence across rotations. An active read can race a rotation. Retry a failed
read and use the finalized session for the exit and retention verdicts. Use a separate size check for the disposable
profile and a process inventory for cleanup. Numeric summaries and human observations belong with the private receipt.

```sh
python3 -B tools/summarize_diagnostic_session.py "$RECORDING_SESSION" > "$PRIVATE_RECEIPT/after-quit.json"
```

## Crash autosave

The journal holds no save, so a crash also writes the game into a dedicated save slot, `crashsave.mm7`,
`crashsave.ec6` or `crashsave.mm8`. Its Load-menu label is the current localized Autosave text prefixed by `(!)`.
The native header stores only the neutral `(!)` marker so translated labels cannot exceed its fixed byte limit.
The Save menu does not offer it. Each crash replaces it through the title's atomic save path, and no other slot is
selected. Its previous contents become the slot's backup. There is no prompt.

An exception escaping the game loop saves on the game thread after unwinding. The optional
`gameplay.fix_crash_autosave_on_abort`, on by default, also attempts that same slot when a fatal signal, assertion
or termination reaches the crash handler. Its watchdog thread is created during healthy game startup. Fatal entry
starts its deadline before the crash reason is printed, and before trace formatting or saving. On Linux and macOS the
crash reason is written without formatting or buffered output. A stalled attempt, a blocked stderr included, ends the
process after the five-second deadline.
Normal game exit disarms and joins the watchdog. A reentrant fatal action is not entered again.

Crash saves remain best effort. The party must be in play on the game screen, outside the Arena, with no menu,
transition or load under way. The title's save rules still apply, including MM8 turn/action admission and MM6's
session limits. Existing atomic staging and validation can refuse a broken state without publishing it. An expired
watchdog exits immediately instead of waiting on broken locks. It does not guarantee that a corrupted gameplay
state is usable. Successful handler return retains the original fatal termination and crash report.

Trace playback and ordinary game tests do not arm fatal crash saves. Exact disposable fatal-profile tests opt in
explicitly. Existing platform exclusions, including Rosetta's abort-handler exclusion and Android's lack of these
handlers, still apply.

## Retained saves

Every title retains unreadable saves through `atomic_save::retainSaveFile`. Each file is moved into its own owner-only
`quarantined-saves/save-NNNN` directory in the same profile, with a `notice.json` that names the game, the file, its
size and the reason. The file is pinned and checked before anything is created, and its bytes are checked again
after the move. A file larger than the slot's size limit is moved without being read. Its identity, size and
modification time are checked instead. A refused move leaves no folder behind. Files are never deleted by this
process.

Writing an autosave, quicksave or crash save retains the slot's unreadable primary or backup once the new save is
durable. Writing any slot retains an unreadable backup behind a valid primary. A valid backup is never retained. An
MM8 save that loads with the standby Dragoon resources while the Dragoon option is off counts as valid.

Each write and each retention holds an exclusive lock on the profile's `saves` folder, so two game processes that share
a profile take turns. A process waits about five seconds for the other one and then refuses its save without changing
any file.

Opening MM8's Load menu also moves fully read files with a malformed native envelope or header, unterminated header
text included, out of the active saves folder, when `gameplay.fix_mm8_quarantine_damaged_saves` is enabled (the default). A valid backup stays usable.
Compatibility refusals, missing runtime resources, unreadable files and unclassified semantic failures are not
quarantined there. The Save menu does not initiate quarantine. Atlas reports retained files of all three games when it
starts or returns from MM6, MM7 or MM8 and offers Show File. It does not report a retained file larger than 64 MiB yet. Acknowledging that notice retains the save. The optional Fix with Claude scaffold
requires a new per-save review and explicit Send this save action. Without a configured CLI/destination it remains
disabled. Returned candidates stay separate and unvalidated. See [the launcher](../launcher/README.md#optional-per-save-mm8-repair-scaffold).

## Source

- [Atlas recording policy](../launcher/DiagnosticRecording.swift), [launcher](../launcher/AtlasApp.swift)
- [Supervisor](../tools/engine_diagnostic_recording.py), [tooling controls](../tools/tests/test_engine_diagnostic_recording.py)
- [Engine observer](../src/Engine/Components/Diagnostics/EngineDiagnosticRecorder.cpp)
- [Rolling writer](../src/Library/Diagnostics/RollingDiagnosticWriter.cpp)
- [Crash autosave](../src/Engine/CrashAutosave.cpp)

See also: [Mods and Atlas](mods-and-atlas.md), [Testing](testing.md), [Source and privacy](source-and-privacy.md)
