import Foundation
import CryptoKit

let fm = FileManager.default
let temp = fm.temporaryDirectory.appendingPathComponent("atlas-artwork-\(UUID().uuidString)")
defer { try? fm.removeItem(at: temp) }
let native = temp.appendingPathComponent("original")
let generated = temp.appendingPathComponent("generated")
let profile = temp.appendingPathComponent("Profiles/MM6-Atlas")
try fm.createDirectory(at: native.appendingPathComponent("Data"), withIntermediateDirectories: true)
try fm.createDirectory(at: generated.appendingPathComponent("data"), withIntermediateDirectories: true)
func digest(_ data: Data) -> String { SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined() }
var originals: [String: Data] = [:]
var archives: [GeneratedArtworkPack.Archive] = []
for name in ["bitmaps.lod", "sprites.lod", "icons.lod"] {
    let source = Data("original \(name)".utf8), replacement = Data("generated \(name)".utf8)
    originals[name] = source
    try source.write(to: native.appendingPathComponent("Data/\(name.uppercased())"))
    try replacement.write(to: generated.appendingPathComponent("data/\(name)"))
    archives.append(.init(path: "data/\(name)", byteCount: replacement.count,
                          sha256: digest(replacement), sourceSHA256: digest(source)))
}
func writeManifest(game: String = "mm6", status: String = "verified-preview", ui: Bool = true,
                   scale: Int = 4, records: [GeneratedArtworkPack.Archive]? = nil) throws {
    let value = GeneratedArtworkPack.Manifest(formatVersion: 1, game: game, status: status,
        worldTextureScale: scale, generatedAssetCount: 8, nativeUIUnchanged: ui, archives: records ?? archives)
    try JSONEncoder().encode(value).write(to: generated.appendingPathComponent("generated-art.json"))
}
func rejected(_ body: () throws -> Void) {
    do { try body(); preconditionFailure("Invalid pack was accepted") } catch {}
}
try writeManifest()
let pack = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native, verifyHashes: true)
precondition(pack.manifest.worldTextureScale == 4 && pack.spriteScale == 4 && pack.summary.hasPrefix("Preview"))
let originalLaunch = GeneratedArtworkPack.forLaunch(nativeRoot: native, enabled: false) {
    preconditionFailure("Disabled artwork must not read a pack")
}
precondition(originalLaunch.root == native && originalLaunch.worldTextureScale == nil && !originalLaunch.fellBackToOriginal)
let packLaunch = GeneratedArtworkPack.forLaunch(nativeRoot: native, enabled: true) { pack }
precondition(packLaunch.root == pack.root && packLaunch.worldTextureScale == 4 && !packLaunch.fellBackToOriginal)
let missingLaunch = GeneratedArtworkPack.forLaunch(nativeRoot: native, enabled: true) {
    try GeneratedArtworkPack.load(at: temp.appendingPathComponent("disconnected-drive"), game: "mm6", nativeRoot: native)
}
let unselectedLaunch = GeneratedArtworkPack.forLaunch(nativeRoot: native, enabled: true) { nil }
for launch in [missingLaunch, unselectedLaunch] {
    precondition(launch.root == native && launch.worldTextureScale == nil && launch.fellBackToOriginal)
    let arguments = GameBuild.mm6.arguments(dataPath: launch.root, profilePath: profile, worldTextureScale: launch.worldTextureScale)
    precondition(arguments[arguments.firstIndex(of: "--user-path")! + 1] == profile.path)
    precondition(!arguments.contains("--world-texture-scale"))
}
let off = GameBuild.mm6.arguments(dataPath: native, profilePath: profile)
let on = GameBuild.mm6.arguments(dataPath: pack.root, profilePath: profile, worldTextureScale: 4)
precondition(!off.contains("--world-texture-scale"))
precondition(Array(on.suffix(2)) == ["--world-texture-scale", "4"])
precondition(on[on.firstIndex(of: "--user-path")! + 1] == off[off.firstIndex(of: "--user-path")! + 1])
precondition(on[on.firstIndex(of: "--data-path")! + 1] != off[off.firstIndex(of: "--data-path")! + 1])
precondition(!GameBuild.upstream.arguments(dataPath: native, profilePath: profile, worldTextureScale: 4).contains("--world-texture-scale"))
rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm7", nativeRoot: native) }
rejected { _ = try GeneratedArtworkPack.load(at: native, game: "mm6", nativeRoot: native) }
for (status, ui, scale) in [("building", true, 4), ("verified-preview", false, 4), ("verified-preview", true, 3)] {
    try writeManifest(status: status, ui: ui, scale: scale)
    rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native) }
}
try writeManifest(records: [archives[0], archives[0], archives[2]])
rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native) }
try writeManifest()
let replacement = generated.appendingPathComponent("data/bitmaps.lod")
let saved = try Data(contentsOf: replacement)
var changed = saved
changed[0] ^= 1
try changed.write(to: replacement)
rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native, verifyHashes: true) }
let changedLaunch = GeneratedArtworkPack.forLaunch(nativeRoot: native, enabled: true) {
    try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native, verifyHashes: true)
}
precondition(changedLaunch.root == native && changedLaunch.worldTextureScale == nil && changedLaunch.fellBackToOriginal)
try saved.write(to: replacement)
let source = native.appendingPathComponent("Data/BITMAPS.LOD")
var changedSource = originals["bitmaps.lod"]!
changedSource[0] ^= 1
try changedSource.write(to: source)
rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native, verifyHashes: true) }
try originals["bitmaps.lod"]!.write(to: source)
try fm.removeItem(at: replacement)
rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native) }
try fm.createSymbolicLink(at: replacement, withDestinationURL: source)
rejected { _ = try GeneratedArtworkPack.load(at: generated, game: "mm6", nativeRoot: native) }
for (name, bytes) in originals {
    let actual = try Data(contentsOf: native.appendingPathComponent("Data/\(name.uppercased())"))
    precondition(actual == bytes)
}
let native7 = temp.appendingPathComponent("original7"), generated7 = temp.appendingPathComponent("generated7")
try fm.createDirectory(at: native7.appendingPathComponent("DATA"), withIntermediateDirectories: true)
try fm.createDirectory(at: generated7.appendingPathComponent("data"), withIntermediateDirectories: true)
var archives7: [GeneratedArtworkPack.Archive] = []
for name in ["bitmaps.lod", "sprites.lod", "events.lod"] {
    let source = Data("original mm7 \(name)".utf8), replacement = Data("upscaled mm7 \(name)".utf8)
    try source.write(to: native7.appendingPathComponent("DATA/\(name.uppercased())"))
    try replacement.write(to: generated7.appendingPathComponent("data/\(name)"))
    archives7.append(.init(path: "data/\(name)", byteCount: replacement.count, sha256: digest(replacement), sourceSHA256: digest(source)))
}
func writeManifest7(records: [GeneratedArtworkPack.Archive]) throws {
    let value = GeneratedArtworkPack.Manifest(formatVersion: 1, game: "mm7", status: "complete", worldTextureScale: 4,
                                              generatedAssetCount: 8, nativeUIUnchanged: true, archives: records)
    try JSONEncoder().encode(value).write(to: generated7.appendingPathComponent("generated-art.json"))
}
try writeManifest7(records: archives7)
let pack7 = try GeneratedArtworkPack.load(at: generated7, game: "mm7", nativeRoot: native7, verifyHashes: true)
precondition(pack7.summary.hasPrefix("Upscaled artwork"))
precondition(Array(GameBuild.fork.arguments(dataPath: pack7.root, profilePath: profile, worldTextureScale: 4).suffix(2)) == ["--world-texture-scale", "4"])
rejected { _ = try GeneratedArtworkPack.load(at: generated7, game: "mm6", nativeRoot: native7) }
try writeManifest7(records: [archives7[0], archives7[1], .init(path: "data/icons.lod", byteCount: 1, sha256: archives7[2].sha256, sourceSHA256: archives7[2].sourceSHA256)])
rejected { _ = try GeneratedArtworkPack.load(at: generated7, game: "mm7", nativeRoot: native7) }
print("Artwork pack checks passed: title separation, original/pack launch paths, unchanged save profile, missing/changed archives, source hashes, UI protection and no original overwrites.")

// MM8 owns its English language-table archive rather than MM7's events.lod.
let native8 = temp.appendingPathComponent("original8"), generated8 = temp.appendingPathComponent("generated8")
try fm.createDirectory(at: native8.appendingPathComponent("Data"), withIntermediateDirectories: true)
try fm.createDirectory(at: generated8.appendingPathComponent("data"), withIntermediateDirectories: true)
var archives8: [GeneratedArtworkPack.Archive] = []
for name in ["sprites.lod", "englisht.lod"] {
    let source = Data("original mm8 \(name)".utf8), replacement = Data("upscaled mm8 \(name)".utf8)
    try source.write(to: native8.appendingPathComponent("Data/\(name.uppercased())"))
    try replacement.write(to: generated8.appendingPathComponent("data/\(name)"))
    archives8.append(.init(path: "data/\(name)", byteCount: replacement.count,
                           sha256: digest(replacement), sourceSHA256: digest(source)))
}
let nativeBitmaps8 = native8.appendingPathComponent("Data/BITMAPS.LOD")
let selectedBitmaps8 = generated8.appendingPathComponent("data/bitmaps.lod")
try Data("native mm8 world bitmaps".utf8).write(to: nativeBitmaps8)
try fm.createSymbolicLink(at: selectedBitmaps8, withDestinationURL: nativeBitmaps8)
let manifest8 = GeneratedArtworkPack.Manifest(formatVersion: 1, game: "mm8", status: "complete", worldTextureScale: 1,
                                             generatedAssetCount: 8, nativeUIUnchanged: true, archives: archives8, spriteScale: 4)
try JSONEncoder().encode(manifest8).write(to: generated8.appendingPathComponent("generated-art.json"))
let pack8 = try GeneratedArtworkPack.load(at: generated8, game: "mm8", nativeRoot: native8, verifyHashes: true)
let profile8 = temp.appendingPathComponent("Profiles/MM8-Atlas")
precondition(pack8.manifest.worldTextureScale == 1 && pack8.spriteScale == 4)
let args8 = GameBuild.mm8.arguments(dataPath: pack8.root, profilePath: profile8,
                                  worldTextureScale: pack8.manifest.worldTextureScale, spriteScale: pack8.spriteScale)
precondition(Array(args8.suffix(4)) == ["--world-texture-scale", "1", "--sprite-scale", "4"])
let legacy7 = GameBuild.fork.arguments(dataPath: pack7.root, profilePath: profile,
                                     worldTextureScale: pack7.manifest.worldTextureScale, spriteScale: pack7.spriteScale)
precondition(pack7.spriteScale == 4 && !legacy7.contains("--sprite-scale"))
precondition(!GameBuild.upstream.arguments(dataPath: native, profilePath: profile,
                                         worldTextureScale: 1, spriteScale: 4).contains("--sprite-scale"))
precondition(args8[args8.firstIndex(of: "--user-path")! + 1] == profile8.path)
rejected { _ = try GeneratedArtworkPack.load(at: generated8, game: "mm7", nativeRoot: native8) }
rejected { _ = try GeneratedArtworkPack.load(at: generated7, game: "mm8", nativeRoot: native7) }
rejected { _ = try GeneratedArtworkPack.load(at: generated8, game: "unknown", nativeRoot: native8) }
print("MM8 artwork checks passed: English table ownership and separate save profile.")

var invalid8 = manifest8
invalid8.spriteScale = 3
try JSONEncoder().encode(invalid8).write(to: generated8.appendingPathComponent("generated-art.json"))
rejected { _ = try GeneratedArtworkPack.load(at: generated8, game: "mm8", nativeRoot: native8) }

try JSONEncoder().encode(manifest8).write(to: generated8.appendingPathComponent("generated-art.json"))
try fm.removeItem(at: selectedBitmaps8)
try Data("unverified replacement world bitmaps".utf8).write(to: selectedBitmaps8)
rejected { _ = try GeneratedArtworkPack.load(at: generated8, game: "mm8", nativeRoot: native8) }
print("MM8 two-archive sprite pack preserves its selected native world bitmap owner.")

// UI packs remain distinct, exact title-owned archive sets. Every legacy launch above omits render-scale.
precondition(pack.renderScale == nil && pack7.renderScale == nil && pack8.renderScale == nil)
try pack.requireHelper(independentSpriteScale: false, scaledUI: false)
rejected { try pack8.requireHelper(independentSpriteScale: false, scaledUI: true) }
for title in ["mm6", "mm7", "mm8"] {
    let original = temp.appendingPathComponent("ui-original-\(title)")
    let replacement = temp.appendingPathComponent("ui-pack-\(title)")
    try fm.createDirectory(at: original.appendingPathComponent("Data"), withIntermediateDirectories: true)
    try fm.createDirectory(at: replacement.appendingPathComponent("data"), withIntermediateDirectories: true)
    let names = title == "mm6" ? ["bitmaps.lod", "sprites.lod", "icons.lod"] :
        title == "mm7" ? ["bitmaps.lod", "sprites.lod", "events.lod", "icons.lod"] :
        ["sprites.lod", "englisht.lod", "icons.lod"]
    var records: [GeneratedArtworkPack.Archive] = []
    for name in names {
        let nativeBytes = Data("native ui fixture \(title) \(name)".utf8)
        let packBytes = Data("upscaled ui fixture \(title) \(name)".utf8)
        try nativeBytes.write(to: original.appendingPathComponent("Data/\(name)"))
        try packBytes.write(to: replacement.appendingPathComponent("data/\(name)"))
        records.append(.init(path: "data/\(name)", byteCount: packBytes.count,
                             sha256: digest(packBytes), sourceSHA256: digest(nativeBytes)))
    }
    if title == "mm8" {
        let nativeWorld = original.appendingPathComponent("Data/bitmaps.lod")
        try Data("unchanged native world".utf8).write(to: nativeWorld)
        try fm.createSymbolicLink(at: replacement.appendingPathComponent("data/bitmaps.lod"), withDestinationURL: nativeWorld)
    }
    func writeUI(nativeUI: Bool = false, ui: Int? = 4, render: Int? = nil,
                 archives: [GeneratedArtworkPack.Archive]? = nil) throws {
        let manifest = GeneratedArtworkPack.Manifest(formatVersion: 1, game: title, status: "complete",
            worldTextureScale: title == "mm8" ? 1 : 4, generatedAssetCount: 8, nativeUIUnchanged: nativeUI,
            archives: archives ?? records, spriteScale: title == "mm8" ? 4 : nil, uiScale: ui, renderScale: render)
        try JSONEncoder().encode(manifest).write(to: replacement.appendingPathComponent("generated-art.json"))
    }
    try writeUI()
    let uiPack = try GeneratedArtworkPack.load(at: replacement, game: title, nativeRoot: original, verifyHashes: true)
    precondition(uiPack.hasUpscaledUI && uiPack.renderScale == 2 && uiPack.summary.contains("+ UI"))
    rejected { try uiPack.requireHelper(independentSpriteScale: true, scaledUI: false) }
    try uiPack.requireHelper(independentSpriteScale: true, scaledUI: true)
    let launch = GeneratedArtworkPack.forLaunch(nativeRoot: original, enabled: true) { uiPack }
    let build: GameBuild = title == "mm6" ? .mm6 : title == "mm7" ? .fork : .mm8
    let args = build.arguments(dataPath: launch.root, profilePath: profile, worldTextureScale: launch.worldTextureScale,
                               spriteScale: launch.spriteScale, renderScale: launch.renderScale)
    precondition(Array(args.suffix(2)) == ["--render-scale", "2"])
    precondition(args[args.firstIndex(of: "--user-path")! + 1] == profile.path)
    let unsupported = GeneratedArtworkPack.forLaunch(nativeRoot: original, enabled: true) {
        try uiPack.requireHelper(independentSpriteScale: true, scaledUI: false)
        return uiPack
    }
    precondition(unsupported.root == original && unsupported.renderScale == nil && unsupported.fellBackToOriginal)
    for (nativeUI, ui, render) in [(false, nil, nil), (false, 1, nil), (false, 3, nil),
                                   (false, 4, 0), (false, 4, 5), (true, 4, nil), (true, 1, 2)] as [(Bool, Int?, Int?)] {
        try writeUI(nativeUI: nativeUI, ui: ui, render: render)
        rejected { _ = try GeneratedArtworkPack.load(at: replacement, game: title, nativeRoot: original) }
    }
    try writeUI(archives: Array(records.dropLast()))
    rejected { _ = try GeneratedArtworkPack.load(at: replacement, game: title, nativeRoot: original) }
    try writeUI(archives: records + [records.last!])
    rejected { _ = try GeneratedArtworkPack.load(at: replacement, game: title, nativeRoot: original) }
    try writeUI(render: 4)
    let explicitUI = try GeneratedArtworkPack.load(at: replacement, game: title, nativeRoot: original)
    precondition(explicitUI.renderScale == 4)
    print("\(title) UI contract, helper refusal, legacy separation and launch/profile checks passed")
}
precondition(!GameBuild.upstream.arguments(dataPath: native, profilePath: profile, renderScale: 2).contains("--render-scale"))

let support = temp.appendingPathComponent("support")
let mm8Default = support.appendingPathComponent("Mods/MM8/Upscale", isDirectory: true)
try fm.createDirectory(at: mm8Default, withIntermediateDirectories: true)
precondition(GeneratedArtworkPack.defaultRoot(support: support, game: "mm8") == nil)
try Data("{}".utf8).write(to: mm8Default.appendingPathComponent("generated-art.json"))
precondition(GeneratedArtworkPack.defaultRoot(support: support, game: "mm8")?.path == mm8Default.path)
precondition(GeneratedArtworkPack.defaultRoot(support: support, game: "mm7") == nil)
precondition(GeneratedArtworkPack.isEnabled(stored: nil, defaultPackPresent: true))
precondition(!GeneratedArtworkPack.isEnabled(stored: nil, defaultPackPresent: false))
precondition(!GeneratedArtworkPack.isEnabled(stored: false, defaultPackPresent: true))
precondition(GeneratedArtworkPack.isEnabled(stored: true, defaultPackPresent: false))
print("Default Upscale pack lookup and switch checks passed")
