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
precondition(pack.manifest.worldTextureScale == 4 && pack.summary.hasPrefix("Preview"))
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
