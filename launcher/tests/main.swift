import Foundation

let fileManager = FileManager.default
let supportPath = fileManager.temporaryDirectory.appendingPathComponent("atlas-profile-test-support", isDirectory: true)
let normalPath = supportPath.appendingPathComponent("Profiles/MM7-Atlas", isDirectory: true)
let key = MM7ProfilePath.overrideKey

precondition(MM7ProfilePath.resolve(environment: [:], supportPath: supportPath) == normalPath)
precondition(MM7ProfilePath.resolve(environment: [key: "relative/path"], supportPath: supportPath) == nil)
precondition(MM7ProfilePath.resolve(environment: [key: "/missing/mm7-visible-gate-profile"], supportPath: supportPath) == nil)

let profilePath = fileManager.temporaryDirectory.resolvingSymlinksInPath()
    .appendingPathComponent("mm7-visible-gate-test-\(UUID().uuidString)", isDirectory: true)
try fileManager.createDirectory(at: profilePath, withIntermediateDirectories: false,
                                attributes: [.posixPermissions: 0o700])
defer { try? fileManager.removeItem(at: profilePath) }
let marker = profilePath.appendingPathComponent(".ec-mm7-visible-gate")
try "EnrothContinuum-MM7-visible-gate-v1\n".write(to: marker, atomically: true, encoding: .utf8)

let selected = MM7ProfilePath.resolve(environment: [key: profilePath.path], supportPath: supportPath)
precondition(selected == profilePath)
try fileManager.removeItem(at: marker)
precondition(MM7ProfilePath.resolve(environment: [key: profilePath.path], supportPath: supportPath) == nil)
precondition(selected == profilePath) // A Play action retains its original validated URL.

try "EnrothContinuum-MM7-visible-gate-v1\n".write(to: marker, atomically: true, encoding: .utf8)
try fileManager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: profilePath.path)
precondition(MM7ProfilePath.resolve(environment: [key: profilePath.path], supportPath: supportPath) == nil)

// Legacy upstream helper resolution remains isolated, even though the release page omits its comparison button.
let stubApp = fileManager.temporaryDirectory.resolvingSymlinksInPath()
    .appendingPathComponent("atlas-build-test-\(UUID().uuidString).app", isDirectory: true)
defer { try? fileManager.removeItem(at: stubApp) }
let forkExecutable = GameBuild.fork.helperExecutable(in: stubApp)
try fileManager.createDirectory(at: forkExecutable.deletingLastPathComponent(), withIntermediateDirectories: true)
try "#!/bin/sh\n".write(to: forkExecutable, atomically: true, encoding: .utf8)
try fileManager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: forkExecutable.path)
precondition(GameBuild.fork.isAvailable(in: stubApp))
precondition(!GameBuild.mm6.isAvailable(in: stubApp))
let externalUpstream = fileManager.temporaryDirectory.resolvingSymlinksInPath()
    .appendingPathComponent("atlas-external-upstream-\(UUID().uuidString).app", isDirectory: true)
defer { try? fileManager.removeItem(at: externalUpstream) }
precondition(!GameBuild.upstream.isAvailable(in: stubApp, externalUpstreamApp: externalUpstream))
let mm6Executable = GameBuild.mm6.helperExecutable(in: stubApp)
try fileManager.createDirectory(at: mm6Executable.deletingLastPathComponent(), withIntermediateDirectories: true)
try "#!/bin/sh\n".write(to: mm6Executable, atomically: true, encoding: .utf8)
try fileManager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: mm6Executable.path)
precondition(GameBuild.mm6.isAvailable(in: stubApp))
let upstreamExecutable = GameBuild.upstream.bundledHelperExecutable(in: stubApp)
precondition(upstreamExecutable.path.hasSuffix("Contents/Helpers/OpenEnroth.app/Contents/MacOS/OpenEnroth"))
let externalExecutable = externalUpstream.appendingPathComponent("Contents/MacOS/OpenEnroth")
try fileManager.createDirectory(at: externalExecutable.deletingLastPathComponent(), withIntermediateDirectories: true)
try "#!/bin/sh\n".write(to: externalExecutable, atomically: true, encoding: .utf8)
try fileManager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: externalExecutable.path)
precondition(GameBuild.upstream.helperExecutable(in: stubApp, externalUpstreamApp: externalUpstream) == externalExecutable)
precondition(GameBuild.upstream.isAvailable(in: stubApp, externalUpstreamApp: externalUpstream))
try fileManager.createDirectory(at: upstreamExecutable.deletingLastPathComponent(), withIntermediateDirectories: true)
try "#!/bin/sh\n".write(to: upstreamExecutable, atomically: true, encoding: .utf8)
precondition(!GameBuild.upstream.isAvailable(in: stubApp, externalUpstreamApp: URL(fileURLWithPath: "/missing")))
try fileManager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: upstreamExecutable.path)
precondition(GameBuild.upstream.helperExecutable(in: stubApp, externalUpstreamApp: externalUpstream) == upstreamExecutable)
precondition(GameBuild.upstream.isAvailable(in: stubApp, externalUpstreamApp: externalUpstream))

let upstreamProfile = GameBuild.upstream.profilePath(environment: [key: profilePath.path], supportPath: supportPath)
precondition(upstreamProfile == supportPath.appendingPathComponent("Profiles/MM7-OpenEnroth", isDirectory: true))
precondition(upstreamProfile != GameBuild.fork.profilePath(environment: [:], supportPath: supportPath))
precondition(GameBuild.mm6.profilePath(environment: [key: profilePath.path], supportPath: supportPath)
             == supportPath.appendingPathComponent("Profiles/MM6-Atlas", isDirectory: true))

let data = URL(fileURLWithPath: "/data/MM7", isDirectory: true)
let profile = URL(fileURLWithPath: "/profiles/MM7-OpenEnroth", isDirectory: true)
precondition(GameBuild.upstream.arguments(dataPath: data, profilePath: profile)
             == ["--data-path", "/data/MM7", "--user-path", "/profiles/MM7-OpenEnroth"])
precondition(GameBuild.fork.arguments(dataPath: data, profilePath: profile)
             == ["--game", "mm7", "--data-path", "/data/MM7", "--user-path", "/profiles/MM7-OpenEnroth"])
precondition(GameBuild.mm6.arguments(dataPath: URL(fileURLWithPath: "/data/MM6"), profilePath: profile)
             == ["--game", "mm6", "--data-path", "/data/MM6", "--user-path", "/profiles/MM7-OpenEnroth"])

let base = ["OPENENROTH_MM7_PATH": "/elsewhere", "ENROTH_MM7_MOD_DIR": "/mods",
            "ENROTH_MM7_ALL_ARTIFACTS_STORAGE": "1", "ENROTH_MM7_CHEST_REROLL": "1",
            "ENROTH_MM7_MONSTER_LOOT_REROLL": "1", "ENROTH_MM7_DRAGOON_CLASS": "1", "HOME": "/home"]
let mods = URL(fileURLWithPath: "/mods/MM7", isDirectory: true)
let upstreamEnvironment = GameBuild.upstream.environment(base: base, modRoot: mods, vendorRefresh: true,
                                                         allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: true)
precondition(upstreamEnvironment == ["HOME": "/home"])
let forkEnvironment = GameBuild.fork.environment(base: base, modRoot: mods, vendorRefresh: true,
                                                 allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: true)
precondition(forkEnvironment["ENROTH_MM7_MOD_DIR"] == "/mods/MM7")
precondition(forkEnvironment["ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY"] == "1")
precondition(forkEnvironment["ENROTH_MM7_ALL_ARTIFACTS_STORAGE"] == "1")
precondition(forkEnvironment["ENROTH_MM7_CHEST_REROLL"] == "1")
precondition(forkEnvironment["ENROTH_MM7_MONSTER_LOOT_REROLL"] == "1")
precondition(forkEnvironment["ENROTH_MM7_DRAGOON_CLASS"] == "1")
let vanillaEnvironment = GameBuild.fork.environment(base: base, modRoot: nil, vendorRefresh: true,
                                                    allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: true)
precondition(vanillaEnvironment["ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY"] == "0")
precondition(vanillaEnvironment["ENROTH_MM7_ALL_ARTIFACTS_STORAGE"] == "0")
precondition(vanillaEnvironment["ENROTH_MM7_CHEST_REROLL"] == "0")
precondition(vanillaEnvironment["ENROTH_MM7_MONSTER_LOOT_REROLL"] == "0")
precondition(vanillaEnvironment["ENROTH_MM7_DRAGOON_CLASS"] == "0")
precondition(GameBuild.fork.environment(base: base, modRoot: mods, vendorRefresh: false,
                                        allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false)["ENROTH_MM7_MONSTER_LOOT_REROLL"] == "0")
precondition(GameBuild.mm6.environment(base: base, modRoot: mods, vendorRefresh: true,
                                       allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: false)
             == ["HOME": "/home", "ENROTH_MM6_HORSESHOE_SKILL_POINTS": "1", "ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY": "1", "ENROTH_MM6_ALL_ARTIFACTS": "0",
                 "ENROTH_MM6_CHEST_REROLL": "0", "ENROTH_MM6_MONSTER_LOOT_REROLL": "0", "ENROTH_MM6_MINOTAUR_CLERIC": "0"])
precondition(GameBuild.mm6.environment(base: base, modRoot: nil, vendorRefresh: false,
                                       allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false)
             == ["HOME": "/home", "ENROTH_MM6_HORSESHOE_SKILL_POINTS": "1", "ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY": "0", "ENROTH_MM6_ALL_ARTIFACTS": "0",
                 "ENROTH_MM6_CHEST_REROLL": "0", "ENROTH_MM6_MONSTER_LOOT_REROLL": "0", "ENROTH_MM6_MINOTAUR_CLERIC": "0"])
precondition(GameBuild.mm6.environment(base: base, modRoot: nil, vendorRefresh: false, allArtifactsStorage: false,
                                       chestReroll: false, monsterLootReroll: false, dragoonClass: false, mm6AllArtifacts: true)
             == ["HOME": "/home", "ENROTH_MM6_HORSESHOE_SKILL_POINTS": "1", "ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY": "0", "ENROTH_MM6_ALL_ARTIFACTS": "1",
                 "ENROTH_MM6_CHEST_REROLL": "0", "ENROTH_MM6_MONSTER_LOOT_REROLL": "0", "ENROTH_MM6_MINOTAUR_CLERIC": "0"])
precondition(GameBuild.mm6.environment(base: base, modRoot: nil, vendorRefresh: false, allArtifactsStorage: false,
                                       chestReroll: false, monsterLootReroll: false, dragoonClass: false, mm6ChestReroll: true)
             == ["HOME": "/home", "ENROTH_MM6_HORSESHOE_SKILL_POINTS": "1", "ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY": "0", "ENROTH_MM6_ALL_ARTIFACTS": "0",
                 "ENROTH_MM6_CHEST_REROLL": "1", "ENROTH_MM6_MONSTER_LOOT_REROLL": "1", "ENROTH_MM6_MINOTAUR_CLERIC": "0"])
precondition(GameBuild.mm6.environment(base: base, modRoot: nil, vendorRefresh: false, allArtifactsStorage: false,
                                       chestReroll: false, monsterLootReroll: false, dragoonClass: false, mm6MonsterLootReroll: true)
             == ["HOME": "/home", "ENROTH_MM6_HORSESHOE_SKILL_POINTS": "1", "ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY": "0", "ENROTH_MM6_ALL_ARTIFACTS": "0",
                 "ENROTH_MM6_CHEST_REROLL": "1", "ENROTH_MM6_MONSTER_LOOT_REROLL": "1", "ENROTH_MM6_MINOTAUR_CLERIC": "0"])
let mm6FlagBase = base.merging(["ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY": "1", "ENROTH_MM6_ALL_ARTIFACTS": "1",
                                 "ENROTH_MM6_CHEST_REROLL": "1", "ENROTH_MM6_MONSTER_LOOT_REROLL": "1", "ENROTH_MM6_MINOTAUR_CLERIC": "0"]) { $1 }
let mm6FromFlagBase = GameBuild.mm6.environment(base: mm6FlagBase, modRoot: nil, vendorRefresh: false,
                                                allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false)
precondition(mm6FromFlagBase["ENROTH_MM6_ALL_ARTIFACTS"] == "0")
precondition(mm6FromFlagBase["ENROTH_MM6_CHEST_REROLL"] == "0")
precondition(mm6FromFlagBase["ENROTH_MM6_MONSTER_LOOT_REROLL"] == "0")
for modRoot in [mods, nil] {
    let forkWithMM6Flags = GameBuild.fork.environment(base: mm6FlagBase, modRoot: modRoot, vendorRefresh: true,
                                                      allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: false,
                                                      mm6AllArtifacts: true, mm6ChestReroll: true, mm6MonsterLootReroll: true)
    precondition(forkWithMM6Flags["ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY"] == nil)
    precondition(forkWithMM6Flags["ENROTH_MM6_ALL_ARTIFACTS"] == nil)
    precondition(forkWithMM6Flags["ENROTH_MM6_CHEST_REROLL"] == nil)
    precondition(forkWithMM6Flags["ENROTH_MM6_MONSTER_LOOT_REROLL"] == nil)
    precondition(forkWithMM6Flags["ENROTH_MM7_CHEST_REROLL"] == (modRoot == nil ? "0" : "1"))
    precondition(forkWithMM6Flags["ENROTH_MM7_MONSTER_LOOT_REROLL"] == (modRoot == nil ? "0" : "1"))
}
precondition(GameBuild.upstream.environment(base: mm6FlagBase, modRoot: mods, vendorRefresh: true,
                                            allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: false,
                                            mm6AllArtifacts: true, mm6ChestReroll: true, mm6MonsterLootReroll: true)
             == ["HOME": "/home"])

// Either old MM7 reroll choice enables the complete mod. Vanilla still suppresses both.
for choices in [(true, false), (false, true)] {
    let merged = GameBuild.fork.environment(base: base, modRoot: mods, vendorRefresh: false,
                                             allArtifactsStorage: false, chestReroll: choices.0,
                                             monsterLootReroll: choices.1, dragoonClass: false)
    precondition(merged["ENROTH_MM7_CHEST_REROLL"] == "1")
    precondition(merged["ENROTH_MM7_MONSTER_LOOT_REROLL"] == "1")
}

print("MM7 profile path and game build checks passed")

// Either legacy choice migrates to the merged mod. MM6 flags never leak into another helper.
for (chests, loot) in [(true, false), (false, true), (false, false)] {
    let mm7 = GameBuild.fork.environment(base: base, modRoot: mods, vendorRefresh: false,
                                       allArtifactsStorage: false, chestReroll: chests, monsterLootReroll: loot, dragoonClass: false)
    precondition(mm7["ENROTH_MM7_CHEST_REROLL"] == (chests || loot ? "1" : "0"))
    precondition(mm7["ENROTH_MM7_MONSTER_LOOT_REROLL"] == mm7["ENROTH_MM7_CHEST_REROLL"])
    let mm6 = GameBuild.mm6.environment(base: base, modRoot: nil, vendorRefresh: false,
                                       allArtifactsStorage: true, chestReroll: true, monsterLootReroll: true, dragoonClass: true,
                                       mm6AllArtifacts: true, mm6ChestReroll: chests, mm6MonsterLootReroll: loot)
    precondition(mm6["ENROTH_MM6_ALL_ARTIFACTS"] == "1")
    precondition(mm6["ENROTH_MM6_CHEST_REROLL"] == (chests || loot ? "1" : "0"))
    precondition(mm6["ENROTH_MM6_MONSTER_LOOT_REROLL"] == mm6["ENROTH_MM6_CHEST_REROLL"])
    precondition(mm6["ENROTH_MM7_DRAGOON_CLASS"] == nil)
    for build in [GameBuild.fork, .upstream] {
        let clean = build.environment(base: mm6, modRoot: mods, vendorRefresh: false, allArtifactsStorage: false,
                                      chestReroll: false, monsterLootReroll: false, dragoonClass: false,
                                      mm6AllArtifacts: true, mm6ChestReroll: true, mm6MonsterLootReroll: true)
        precondition(clean.keys.allSatisfy { !$0.hasPrefix("ENROTH_MM6_") })
    }
}
print("Merged Fortune's Turn and MM6 mod isolation checks passed")

let minotaurBase = ["ENROTH_MM6_MINOTAUR_CLERIC": "1", "ENROTH_MM7_MINOTAUR_CLERIC": "1",
                    "ENROTH_MM7_MINOTAUR_ICONS": "/private/game-icons", "ENROTH_MINOTAUR_MM8_DATA": "/private/mm8"]
for build in [GameBuild.mm6, .fork, .upstream] {
    let enabled = build.environment(base: minotaurBase, modRoot: mods, vendorRefresh: false, allArtifactsStorage: false,
                                    chestReroll: false, monsterLootReroll: false, dragoonClass: false, minotaurCleric: true)
    precondition(enabled["ENROTH_MINOTAUR_MM8_DATA"] == nil)
    precondition(enabled["ENROTH_MM7_MINOTAUR_ICONS"] == nil)
    precondition(enabled["ENROTH_MM6_MINOTAUR_CLERIC"] == (build == .mm6 ? "1" : nil))
    precondition(enabled["ENROTH_MM7_MINOTAUR_CLERIC"] == (build == .fork ? "1" : nil))
}
print("Minotaur Cleric title isolation checks passed")

// Borrowed MM6 Arcomage media is supplied by Atlas after selecting the MM7 data root, never inherited accidentally.
for build in [GameBuild.mm6, .fork, .upstream] {
    let clean = build.environment(base: ["ENROTH_MM6_ARCOMAGE_MM7_DATA": "/stale"], modRoot: nil,
                                  vendorRefresh: false, allArtifactsStorage: false, chestReroll: false,
                                  monsterLootReroll: false, dragoonClass: false)
    precondition(clean["ENROTH_MM6_ARCOMAGE_MM7_DATA"] == nil)
}

// The MM7 torch art for the MM8 Arena likewise comes only from the MM7 data root Atlas selects for this launch.
for build in [GameBuild.mm8, .mm6, .fork, .upstream] {
    let clean = build.environment(base: ["ENROTH_MM8_MM7_DATA": "/stale"], modRoot: nil,
                                  vendorRefresh: false, allArtifactsStorage: false, chestReroll: false,
                                  monsterLootReroll: false, dragoonClass: false)
    precondition(clean["ENROTH_MM8_MM7_DATA"] == nil)
}

// MM8 uses its own persistent profile and ordinary menu, with title-isolated recording.
precondition(GameBuild.mm8.rawValue == "mm8")
precondition(GameBuild.mm8.helperName == "MM8")
func testMM8CampaignDisplayName() {
    precondition(GameBuild.mm8.displayName == "MM8")
}
testMM8CampaignDisplayName()
precondition(GameBuild.mm8.dataTitle == "mm8")
precondition(GameBuild.mm8.supportsRecording)
precondition(GameBuild.mm6.supportsRecording)
precondition(GameBuild.fork.supportsRecording)
precondition(!GameBuild.upstream.supportsRecording)
let mm8Profile = supportPath.appendingPathComponent("Profiles/MM8-Atlas", isDirectory: true)
for profileOverride in [[:], [key: profilePath.path], [key: "relative/invalid-mm7-profile"]] {
    precondition(GameBuild.mm8.profilePath(environment: profileOverride, supportPath: supportPath) == mm8Profile)
}
for other in [GameBuild.mm6, .fork, .upstream] {
    precondition(GameBuild.mm8.profilePath(environment: [:], supportPath: supportPath)
                 != other.profilePath(environment: [:], supportPath: supportPath))
}
let mm8Data = URL(fileURLWithPath: "/data/MM8", isDirectory: true)
let mm8Arguments = GameBuild.mm8.arguments(dataPath: mm8Data, profilePath: mm8Profile)
precondition(mm8Arguments == ["--game", "mm8", "--data-path", "/data/MM8", "--user-path", mm8Profile.path])
// Paths containing spaces stay single argv values. No fixture, save slot or alternate start is passed.
let spacedMM8Data = URL(fileURLWithPath: "/private/Game Data/MM8", isDirectory: true)
let spacedMM8Profile = URL(fileURLWithPath: "/private/Application Support/Profiles/MM8-Atlas", isDirectory: true)
precondition(GameBuild.mm8.arguments(dataPath: spacedMM8Data, profilePath: spacedMM8Profile)
             == ["--game", "mm8", "--data-path", spacedMM8Data.path, "--user-path", spacedMM8Profile.path])

let mm8Executable = GameBuild.mm8.helperExecutable(in: stubApp, externalUpstreamApp: externalUpstream)
precondition(mm8Executable.path.hasSuffix("Contents/Helpers/MM8.app/Contents/MacOS/MM8"))
precondition(!GameBuild.mm8.isAvailable(in: stubApp, externalUpstreamApp: externalUpstream))
try fileManager.createDirectory(at: mm8Executable.deletingLastPathComponent(), withIntermediateDirectories: true)
try "#!/bin/sh\n".write(to: mm8Executable, atomically: true, encoding: .utf8)
precondition(!GameBuild.mm8.isAvailable(in: stubApp))
try fileManager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: mm8Executable.path)
precondition(GameBuild.mm8.isAvailable(in: stubApp))

// Prefix removal includes future/unknown foreign flags, not only today's enumerated options.
let mm8ForeignFlags = mm6FlagBase.merging(minotaurBase) { $1 }.merging([
    "ENROTH_MM6_FUTURE_MOD": "1", "ENROTH_MM7_FUTURE_MOD": "1",
    "ENROTH_MINOTAUR_FUTURE_ART": "/stale/art", "ENROTH_MM8_UNRELATED": "preserve",
    "LANG": "en_US.UTF-8", "ENROTH_MM8_CHEST_REROLL": "stale", "ENROTH_MM8_MONSTER_LOOT_REROLL": "stale",
    "OPENENROTH_MM6_PATH": "/stale/mm6", "OPENENROTH_MM7_PATH": "/stale/mm7",
    "ENROTH_CONTINUUM_MM7_PATH": "/stale/preferred-mm7", "OPENENROTH_MM8_PATH": "/stale/mm8"
]) { $1 }
for enabled in [false, true] {
    let clean = GameBuild.mm8.environment(base: mm8ForeignFlags, modRoot: enabled ? mods : nil,
                                         vendorRefresh: enabled, allArtifactsStorage: enabled,
                                         chestReroll: enabled, monsterLootReroll: enabled,
                                         dragoonClass: enabled, mm6AllArtifacts: enabled,
                                         mm6ChestReroll: enabled, mm6MonsterLootReroll: enabled,
                                         minotaurCleric: enabled, mm8FortunesTurn: enabled)
    precondition(clean.keys.allSatisfy {
        !$0.hasPrefix("ENROTH_MM6_") && !$0.hasPrefix("ENROTH_MM7_") && !$0.hasPrefix("ENROTH_MINOTAUR_")
    })
    precondition(clean["HOME"] == "/home")
    precondition(clean["LANG"] == "en_US.UTF-8")
    precondition(clean["ENROTH_MM8_UNRELATED"] == "preserve")
    precondition(clean["OPENENROTH_MM6_PATH"] == nil)
    precondition(clean["OPENENROTH_MM7_PATH"] == nil)
    precondition(clean["ENROTH_CONTINUUM_MM7_PATH"] == nil)
    precondition(clean["ENROTH_MM8_CHEST_REROLL"] == (enabled ? "1" : "0"))
    precondition(clean["ENROTH_MM8_MONSTER_LOOT_REROLL"] == (enabled ? "1" : "0"))
}
print("MM8 campaign helper, persistent profile arguments, recording and environment isolation checks passed")

for build in [GameBuild.mm6, .fork, .upstream] {
    let sibling = build.environment(base: mm8ForeignFlags, modRoot: nil, vendorRefresh: false,
                                    allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false,
                                    dragoonClass: false, mm8FortunesTurn: true)
    precondition(sibling.keys.allSatisfy { !$0.hasPrefix("ENROTH_MM8_") })
    precondition(sibling["OPENENROTH_MM8_PATH"] == nil)
    precondition(sibling["LANG"] == "en_US.UTF-8")
}

// Opt-in policy retains legacy diagnostics while video is never used to arm the recorder.
precondition(!DiagnosticRecording.isEnabled([:]))
precondition(!DiagnosticRecording.isEnabled(["recording.mm7.video": true]))
precondition(DiagnosticRecording.isEnabled(["recording.mm7.diagnostics": true]))
precondition(!DiagnosticRecording.isEnabled(["recording.diagnostics.enabled": false, "recording.mm7.diagnostics": true]))
precondition(DiagnosticRecording.isEnabled(["recording.diagnostics.enabled": true]))
for build in [GameBuild.mm6, .fork, .mm8] {
    let directory = DiagnosticRecording.baseDirectory(for: build, support: supportPath, preferences: [:])
    precondition(directory == supportPath.appendingPathComponent("Recordings/" + build.dataTitle.uppercased(), isDirectory: true))
    let custom = DiagnosticRecording.baseDirectory(for: build, support: supportPath,
        preferences: ["recording.\(build.dataTitle).path": "/chosen folder/" + build.dataTitle])
    precondition(custom.path == "/chosen folder/" + build.dataTitle)
    let environment = build.environment(base: ["ENROTH_RECORDING_PATH": "/stale-session"], modRoot: nil,
        vendorRefresh: false, allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false)
    precondition(environment["ENROTH_RECORDING_PATH"] == nil)
    let argv = DiagnosticRecording.arguments(script: URL(fileURLWithPath: "/app path/recorder.py"),
        session: URL(fileURLWithPath: "/recording path/session"), build: build,
        profile: URL(fileURLWithPath: "/profile path/" + build.dataTitle), app: URL(fileURLWithPath: "/app path/App.app"),
        helper: URL(fileURLWithPath: "/app path/" + build.helperName), volumeID: "123", gameArguments: ["--game", build.dataTitle])
    precondition(argv.suffix(3) == ["--", "--game", build.dataTitle])
    precondition(!argv.contains("--video"))
    precondition(argv[argv.firstIndex(of: "--session")! + 1] == "/recording path/session")
}
precondition(DiagnosticRecording.marker == Data("Enroth Continuum rolling diagnostics v1\n".utf8))
print("Cross-title diagnostic opt-in, spaced argv and stale-session isolation checks passed")

// MM8's choices cannot inherit stale environment values or affect another title.
let mm8ChoiceBase = ["ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY": "1", "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE": "0"]
for enabled in [false, true] {
    let choice = GameBuild.mm8.environment(base: mm8ChoiceBase, modRoot: nil, vendorRefresh: !enabled,
                                         allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false,
                                         dragoonClass: false, mm8VendorRefresh: enabled, mm8HorseshoeSkillPoints: enabled)
    precondition(choice["ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"] == (enabled ? "1" : "0"))
    precondition(choice["ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"] == (enabled ? "1" : "0"))
}
let mm8ChoiceDefaults = GameBuild.mm8.environment(base: mm8ChoiceBase, modRoot: nil, vendorRefresh: true,
                                                allArtifactsStorage: false, chestReroll: false,
                                                monsterLootReroll: false, dragoonClass: false)
precondition(mm8ChoiceDefaults["ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"] == "0")
precondition(mm8ChoiceDefaults["ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"] == "1")
for build in [GameBuild.mm6, .fork, .upstream] {
    let clean = build.environment(base: mm8ChoiceBase, modRoot: nil, vendorRefresh: false,
                                  allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false,
                                  dragoonClass: false, mm8VendorRefresh: true, mm8HorseshoeSkillPoints: true)
    precondition(clean["ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"] == nil)
    precondition(clean["ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"] == nil)
}

for enabled in [false, true] {
    let setting = GameBuild.mm8.environment(base: ["ENROTH_MM8_ENHANCED_MINOTAUR": enabled ? "0" : "1"],
                                           modRoot: nil, vendorRefresh: false, allArtifactsStorage: false,
                                           chestReroll: false, monsterLootReroll: false, dragoonClass: false,
                                           mm8EnhancedMinotaur: enabled)
    precondition(setting["ENROTH_MM8_ENHANCED_MINOTAUR"] == (enabled ? "1" : "0"))
}
for build in [GameBuild.mm6, .fork, .upstream] {
    let setting = build.environment(base: ["ENROTH_MM8_ENHANCED_MINOTAUR": "1"], modRoot: nil,
                                    vendorRefresh: false, allArtifactsStorage: false, chestReroll: false,
                                    monsterLootReroll: false, dragoonClass: false, mm8EnhancedMinotaur: true)
    precondition(setting["ENROTH_MM8_ENHANCED_MINOTAUR"] == nil)
}

for dark in [false, true] {
    let setting = GameBuild.mm8.environment(base: ["ENROTH_MM8_MINOTAUR_DEFAULT_PATH": "stale"],
                                           modRoot: nil, vendorRefresh: false, allArtifactsStorage: false,
                                           chestReroll: false, monsterLootReroll: false, dragoonClass: false,
                                           mm8EnhancedMinotaur: true, mm8MinotaurDefaultDark: dark)
    precondition(setting["ENROTH_MM8_MINOTAUR_DEFAULT_PATH"] == (dark ? "dark" : "light"))
}
for build in [GameBuild.mm6, .fork, .upstream] {
    let setting = build.environment(base: ["ENROTH_MM8_MINOTAUR_DEFAULT_PATH": "dark"], modRoot: nil,
                                    vendorRefresh: false, allArtifactsStorage: false, chestReroll: false,
                                    monsterLootReroll: false, dragoonClass: false, mm8MinotaurDefaultDark: true)
    precondition(setting["ENROTH_MM8_MINOTAUR_DEFAULT_PATH"] == nil)
}

for artifacts in [false, true] {
    for storage in [false, true] {
        let chosen = GameBuild.mm8.environment(base: ["ENROTH_MM8_ALL_ARTIFACTS": "1", "ENROTH_MM8_STORAGE": "1"],
            modRoot: nil, vendorRefresh: false, allArtifactsStorage: false, chestReroll: false,
            monsterLootReroll: false, dragoonClass: false, mm8AllArtifacts: artifacts, mm8Storage: storage)
        precondition(chosen["ENROTH_MM8_ALL_ARTIFACTS"] == (artifacts ? "1" : "0"))
        precondition(chosen["ENROTH_MM8_STORAGE"] == (storage ? "1" : "0"))
    }
}
for build in [GameBuild.mm6, .fork, .upstream] {
    let clean = build.environment(base: ["ENROTH_MM8_ALL_ARTIFACTS": "1", "ENROTH_MM8_STORAGE": "1"],
        modRoot: nil, vendorRefresh: false, allArtifactsStorage: false, chestReroll: false,
        monsterLootReroll: false, dragoonClass: false, mm8AllArtifacts: true, mm8Storage: true)
    precondition(clean["ENROTH_MM8_ALL_ARTIFACTS"] == nil)
    precondition(clean["ENROTH_MM8_STORAGE"] == nil)
}

for build in [GameBuild.mm8, .mm6, .fork, .upstream] {
    let chosen = build.environment(base: ["ENROTH_MM8_DRAGOON_CLASS": "1"], modRoot: nil, vendorRefresh: false,
        allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false, mm8DragoonClass: true)
    precondition(chosen["ENROTH_MM8_DRAGOON_CLASS"] == (build == .mm8 ? "1" : nil))
}

// Optional MM8 cosmetic choices are independent and never inherit a sibling-title directory or capability.
let privateMM8Root = URL(fileURLWithPath: "/private/mm8-mod-fixture", isDirectory: true)
let privateMM8Inherited = ["ENROTH_MM8_MOD_DIR": "/stale", "ENROTH_MM8_PRIVATE_PORTRAITS": "1",
                           "ENROTH_MM8_ARMOR_OVERRIDES": "1", "ENROTH_MM7_MOD_DIR": "/foreign"]
for portraits in [false, true] {
    for armor in [false, true] {
        let chosen = GameBuild.mm8.environment(base: privateMM8Inherited, modRoot: nil, vendorRefresh: false,
            allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false,
            mm8PrivatePortraits: portraits, mm8ArmorOverrides: armor, mm8ModRoot: privateMM8Root)
        precondition(chosen["ENROTH_MM8_PRIVATE_PORTRAITS"] == (portraits ? "1" : "0"))
        precondition(chosen["ENROTH_MM8_ARMOR_OVERRIDES"] == (armor ? "1" : "0"))
        precondition(chosen["ENROTH_MM8_MOD_DIR"] == (portraits || armor ? privateMM8Root.path : nil))
        precondition(chosen["ENROTH_MM7_MOD_DIR"] == nil)
    }
}
for build in [GameBuild.mm6, .fork, .upstream] {
    let chosen = build.environment(base: privateMM8Inherited, modRoot: nil, vendorRefresh: false,
        allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false,
        mm8PrivatePortraits: true, mm8ArmorOverrides: true, mm8ModRoot: privateMM8Root)
    precondition(chosen["ENROTH_MM8_PRIVATE_PORTRAITS"] == nil)
    precondition(chosen["ENROTH_MM8_ARMOR_OVERRIDES"] == nil)
    precondition(chosen["ENROTH_MM8_MOD_DIR"] == nil)
}

// Every MM8 choice sets only its own flag, whatever the other choices are. The mods folder goes with portraits or armor.
let mm8StaleChoices = ["ENROTH_MM8_MONSTER_LOOT_REROLL": "stale", "ENROTH_MM8_CHEST_REROLL": "stale",
                       "ENROTH_MM8_ALL_ARTIFACTS": "stale", "ENROTH_MM8_STORAGE": "stale",
                       "ENROTH_MM8_DRAGOON_CLASS": "stale", "ENROTH_MM8_ENHANCED_MINOTAUR": "stale",
                       "ENROTH_MM8_MINOTAUR_DEFAULT_PATH": "stale", "ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY": "stale",
                       "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE": "stale", "ENROTH_MM8_PRIVATE_PORTRAITS": "stale",
                       "ENROTH_MM8_ARMOR_OVERRIDES": "stale", "ENROTH_MM8_MOD_DIR": "/stale"]
for choices in 0..<1024 {
    let chosen = (0..<10).map { choices & (1 << $0) != 0 }
    let setting = GameBuild.mm8.environment(base: mm8StaleChoices, modRoot: nil, vendorRefresh: false,
        allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false,
        mm8FortunesTurn: chosen[0], mm8VendorRefresh: chosen[1], mm8HorseshoeSkillPoints: chosen[2],
        mm8EnhancedMinotaur: chosen[3], mm8MinotaurDefaultDark: chosen[4], mm8AllArtifacts: chosen[5],
        mm8Storage: chosen[6], mm8DragoonClass: chosen[7], mm8PrivatePortraits: chosen[8],
        mm8ArmorOverrides: chosen[9], mm8ModRoot: privateMM8Root)
    let flag = { (on: Bool) in on ? "1" : "0" }
    precondition(setting["ENROTH_MM8_MONSTER_LOOT_REROLL"] == flag(chosen[0]))
    precondition(setting["ENROTH_MM8_CHEST_REROLL"] == flag(chosen[0]))
    precondition(setting["ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"] == flag(chosen[1]))
    precondition(setting["ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"] == flag(chosen[2]))
    precondition(setting["ENROTH_MM8_ENHANCED_MINOTAUR"] == flag(chosen[3]))
    precondition(setting["ENROTH_MM8_MINOTAUR_DEFAULT_PATH"] == (chosen[4] ? "dark" : "light"))
    precondition(setting["ENROTH_MM8_ALL_ARTIFACTS"] == flag(chosen[5]))
    precondition(setting["ENROTH_MM8_STORAGE"] == flag(chosen[6]))
    precondition(setting["ENROTH_MM8_DRAGOON_CLASS"] == flag(chosen[7]))
    precondition(setting["ENROTH_MM8_PRIVATE_PORTRAITS"] == flag(chosen[8]))
    precondition(setting["ENROTH_MM8_ARMOR_OVERRIDES"] == flag(chosen[9]))
    precondition(setting["ENROTH_MM8_MOD_DIR"] == (chosen[8] || chosen[9] ? privateMM8Root.path : nil))
}
print("MM8 independent launch choice checks passed")

// Atlas writes its MM8 gameplay choices into the profile's ini and keeps everything else in the file.
precondition(GameBuild.mm8ConfigName == "enroth-continuum-mm8.ini")
for monstersBlockingShots in [false, true] {
    precondition(GameBuild.mm8GameplayConfig(monstersBlockingShots: monstersBlockingShots).map(\.value)
                 == [monstersBlockingShots ? "true" : "false"])
}
let shotsOff = [(key: "fix_mm8_monsters_blocking_shots", value: "false")]
precondition(GameBuild.settingConfigValues(shotsOff, section: "gameplay", in: "")
             == "[gameplay]\nfix_mm8_monsters_blocking_shots = false\n")
precondition(GameBuild.settingConfigValues(shotsOff, section: "gameplay",
                                           in: "[window]\nmode = windowed\n\n[gameplay]\n; Default is 'true'.\n"
                                               + "fix_mm8_monsters_blocking_shots = true\nfix_map_timers = true\n\n[audio]\nmusic = 1\n")
             == "[window]\nmode = windowed\n\n[gameplay]\n; Default is 'true'.\n"
                + "fix_mm8_monsters_blocking_shots = false\nfix_map_timers = true\n\n[audio]\nmusic = 1\n")
precondition(GameBuild.settingConfigValues(shotsOff, section: "gameplay",
                                           in: "[gameplay]\nfix_map_timers = true\n\n[audio]\nmusic = 1\n")
             == "[gameplay]\nfix_map_timers = true\nfix_mm8_monsters_blocking_shots = false\n\n[audio]\nmusic = 1\n")
precondition(GameBuild.settingConfigValues(shotsOff, section: "gameplay", in: "[audio]\nmusic = 1")
             == "[audio]\nmusic = 1\n\n[gameplay]\nfix_mm8_monsters_blocking_shots = false\n")
print("MM8 Atlas gameplay config checks passed")

func testCreationBudgetRangeAndNativeDefault() {
    for (build, size, native) in [(GameBuild.mm6, 4, 12.5), (.fork, 4, 12.5), (.mm8, 1, 15.0)] {
        precondition(build.creationPartySize == size)
        precondition(build.creationPointPoolRange == (10 * size)...(200 * size))
        precondition(Double(build.defaultCreationPointPool) / Double(size) == native)
    }
}

func testCreationBudgetPreferencePersistenceAndIsolation() {
    let domain = "atlas-creation-budget-tests.\(UUID().uuidString)"
    let defaults = UserDefaults(suiteName: domain)!
    defer { defaults.removePersistentDomain(forName: domain) }
    let builds: [GameBuild] = [.mm6, .fork, .mm8]
    for build in builds {
        precondition(build.savedCreationPointPool(in: defaults) == nil)
        precondition(build.saveCreationPointPool(build.defaultCreationPointPool, in: defaults))
    }
    precondition(GameBuild.mm6.saveCreationPointPool(40, in: defaults))
    precondition(GameBuild.fork.saveCreationPointPool(800, in: defaults))
    precondition(GameBuild.mm8.saveCreationPointPool(200, in: defaults))

    let reopened = UserDefaults(suiteName: domain)!
    for (build, points) in zip(builds, [40, 800, 200]) {
        precondition(build.savedCreationPointPool(in: reopened) == points)
        precondition(!build.saveCreationPointPool(build.creationPointPoolRange.lowerBound - 1, in: reopened))
        precondition(!build.saveCreationPointPool(build.creationPointPoolRange.upperBound + 1, in: reopened))
        precondition(build.savedCreationPointPool(in: reopened) == points)
        precondition(build.saveCreationPointPool(nil, in: reopened))
        precondition(build.savedCreationPointPool(in: reopened) == nil)
        precondition(build.saveCreationPointPool(build.defaultCreationPointPool, in: reopened))
        precondition(build.savedCreationPointPool(in: reopened) == build.defaultCreationPointPool)
    }
    precondition(!GameBuild.upstream.saveCreationPointPool(50, in: reopened))
}

func testCreationBudgetLaunchEnvironment() {
    let flag = "ENROTH_CREATION_POINT_POOL"
    for build in [GameBuild.mm6, .fork, .mm8, .upstream] {
        func launch(_ points: Int?) -> String? {
            build.environment(base: [flag: "600"], modRoot: nil, vendorRefresh: false,
                              allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false,
                              dragoonClass: false, creationPointPool: points)[flag]
        }
        precondition(launch(nil) == nil)
        precondition(launch(1000) == nil)
        let low = build.creationPointPoolRange.lowerBound
        let high = build.creationPointPoolRange.upperBound
        precondition(launch(low) == (build != .upstream ? String(low) : nil))
        precondition(launch(high) == (build != .upstream ? String(high) : nil))
    }
}

testCreationBudgetRangeAndNativeDefault()
testCreationBudgetPreferencePersistenceAndIsolation()
testCreationBudgetLaunchEnvironment()

// Horseshoe choice defaults on for MM6/MM7, including MM7 without Private mods.
let horseshoeBase = ["ENROTH_MM6_HORSESHOE_SKILL_POINTS": "stale", "ENROTH_MM7_HORSESHOE_SKILL_POINTS": "stale"]
for build in [GameBuild.mm6, .fork, .mm8, .upstream] {
    let activeFlag = build == .mm6 ? "ENROTH_MM6_HORSESHOE_SKILL_POINTS" : "ENROTH_MM7_HORSESHOE_SKILL_POINTS"
    for enabled in [false, true] {
        let value = build.environment(base: horseshoeBase, modRoot: nil, vendorRefresh: false,
                                      allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false,
                                      dragoonClass: false, horseshoeSkillPoints: enabled)
        if build == .mm6 || build == .fork {
            precondition(value[activeFlag] == (enabled ? "1" : "0"))
            precondition(value[activeFlag == "ENROTH_MM6_HORSESHOE_SKILL_POINTS" ? "ENROTH_MM7_HORSESHOE_SKILL_POINTS" : "ENROTH_MM6_HORSESHOE_SKILL_POINTS"] == nil)
        } else {
            precondition(value["ENROTH_MM6_HORSESHOE_SKILL_POINTS"] == nil && value["ENROTH_MM7_HORSESHOE_SKILL_POINTS"] == nil)
        }
    }
    let defaultValue = build.environment(base: horseshoeBase, modRoot: nil, vendorRefresh: false,
                                        allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false, dragoonClass: false)
    if build == .mm6 || build == .fork { precondition(defaultValue[activeFlag] == "1") }
}
