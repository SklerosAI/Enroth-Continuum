import Foundation
import CryptoKit

/** A separate, title-owned data root. Selection never writes the original archives. */
struct GeneratedArtworkPack {
    struct Archive: Codable {
        let path: String
        let byteCount: Int
        let sha256: String
        let sourceSHA256: String
    }

    struct Manifest: Codable {
        let formatVersion: Int
        let game: String
        let status: String
        let worldTextureScale: Int
        let generatedAssetCount: Int
        let nativeUIUnchanged: Bool
        let archives: [Archive]
        var spriteScale: Int? = nil // Legacy combined packs infer the world scale.
        var uiScale: Int? = nil // Missing means the legacy native-UI contract.
        var renderScale: Int? = nil // UI packs default to a conservative session-only 2x framebuffer.
    }

    struct InvalidPack: LocalizedError {
        let errorDescription: String?
        init(_ message: String) { errorDescription = message }
    }

    let root: URL
    let manifest: Manifest

    struct LaunchSelection {
        let root: URL
        let worldTextureScale: Int?
        let spriteScale: Int?
        let renderScale: Int?
        let fellBackToOriginal: Bool
    }

    /**
     * @param support                   The Atlas support folder.
     * @param game                      `mm6`, `mm7` or `mm8`.
     * @return                          `Mods/<GAME>/Upscale` when it holds a pack manifest, otherwise `nil`.
     */
    static func defaultRoot(support: URL, game: String) -> URL? {
        let root = support.appendingPathComponent("Mods/\(game.uppercased())/Upscale", isDirectory: true)
        return FileManager.default.fileExists(atPath: root.appendingPathComponent("generated-art.json").path) ? root : nil
    }

    /**
     * @param stored                    The player's saved switch, `nil` if it was never set.
     * @param defaultPackPresent        Whether `defaultRoot` found a pack.
     * @return                          Whether the title launches with upscaled artwork.
     */
    static func isEnabled(stored: Bool?, defaultPackPresent: Bool) -> Bool { stored ?? defaultPackPresent }

    /** Invalid optional artwork must not block the original game or select another save profile. */
    static func forLaunch(nativeRoot: URL, enabled: Bool,
                          load: () throws -> GeneratedArtworkPack?) -> LaunchSelection {
        if enabled {
            do {
                if let pack = try load() {
                    return LaunchSelection(root: pack.root, worldTextureScale: pack.manifest.worldTextureScale, spriteScale: pack.spriteScale, renderScale: pack.renderScale,
                                           fellBackToOriginal: false)
                }
            } catch {}
        }
        return LaunchSelection(root: nativeRoot, worldTextureScale: nil, spriteScale: nil, renderScale: nil, fellBackToOriginal: enabled)
    }

    var spriteScale: Int { manifest.spriteScale ?? manifest.worldTextureScale }

    var hasUpscaledUI: Bool { !manifest.nativeUIUnchanged }
    var renderScale: Int? { hasUpscaledUI ? (manifest.renderScale ?? 2) : nil }

    func requireHelper(independentSpriteScale: Bool, scaledUI: Bool) throws {
        if spriteScale != manifest.worldTextureScale && !independentSpriteScale {
            throw InvalidPack("An updated \(manifest.game.uppercased()) helper is required for independent sprite scaling.")
        }
        if hasUpscaledUI && !scaledUI {
            throw InvalidPack("An updated \(manifest.game.uppercased()) helper is required for upscaled interface artwork.")
        }
    }

    var summary: String {
        let kind = manifest.status == "complete" ? "Upscaled artwork" : "Preview"
        return "\(kind)\(hasUpscaledUI ? " + UI" : "") · \(manifest.generatedAssetCount) replaced assets"
    }

    static func load(at root: URL, game: String, nativeRoot: URL, verifyHashes: Bool = false) throws -> GeneratedArtworkPack {
        let selected = root.standardizedFileURL.resolvingSymlinksInPath()
        let original = nativeRoot.standardizedFileURL.resolvingSymlinksInPath()
        guard selected != original else { throw InvalidPack("Choose the separate artwork pack, not the original game folder.") }
        let data = try Data(contentsOf: selected.appendingPathComponent("generated-art.json"))
        guard data.count <= 65536 else { throw InvalidPack("The artwork pack manifest is invalid.") }
        let manifest = try JSONDecoder().decode(Manifest.self, from: data)
        let tables = ["mm6": "data/icons.lod", "mm7": "data/events.lod", "mm8": "data/englisht.lod"]
        guard let table = tables[game] else { throw InvalidPack("Unsupported artwork title.") }
        let scaledUI = !manifest.nativeUIUnchanged
        let validUI = scaledUI ? ([2, 4, 8].contains(manifest.uiScale ?? 0) && (1...4).contains(manifest.renderScale ?? 2)) :
            ((manifest.uiScale ?? 1) == 1 && (manifest.renderScale ?? 1) == 1)
        var paths = game == "mm8" ? Set(["data/sprites.lod", table]) : Set(["data/bitmaps.lod", "data/sprites.lod", table])
        if scaledUI { paths.insert("data/icons.lod") }
        guard manifest.formatVersion == 1, manifest.game == game,
              ["verified-preview", "complete"].contains(manifest.status),
              [1, 2, 4, 8].contains(manifest.worldTextureScale),
              [1, 2, 4, 8].contains(manifest.spriteScale ?? manifest.worldTextureScale), manifest.generatedAssetCount > 0,
              validUI, manifest.archives.count == paths.count,
              Set(manifest.archives.map { $0.path.lowercased() }) == paths else {
            throw InvalidPack("Choose a verified \(game.uppercased()) artwork pack with matching sprite and UI metadata.")
        }
        let originalData = try child(named: "data", in: original)
        if game == "mm8" {
            guard manifest.worldTextureScale == 1 else {
                throw InvalidPack("The MM8 sprite-only pack must retain native world bitmap sizing.")
            }
            let selectedData = try child(named: "data", in: selected)
            let selectedBitmaps = try child(named: "bitmaps.lod", in: selectedData).resolvingSymlinksInPath()
            let originalBitmaps = try child(named: "bitmaps.lod", in: originalData).resolvingSymlinksInPath()
            guard selectedBitmaps == originalBitmaps else {
                throw InvalidPack("The MM8 sprite-only pack must reference the selected original world bitmaps.")
            }
        }
        for archive in manifest.archives {
            guard archive.byteCount > 0, validSHA256(archive.sha256), validSHA256(archive.sourceSHA256) else {
                throw InvalidPack("The artwork pack verification record is invalid.")
            }
            let replacement = selected.appendingPathComponent(archive.path).resolvingSymlinksInPath()
            let source = try child(named: URL(fileURLWithPath: archive.path).lastPathComponent, in: originalData)
                .resolvingSymlinksInPath()
            guard replacement != source else { throw InvalidPack("Artwork replacements must be separate from the original archives.") }
            let values = try replacement.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
            guard values.isRegularFile == true, values.fileSize == archive.byteCount else {
                throw InvalidPack("An artwork archive is missing or has changed. Choose a verified pack again.")
            }
            if verifyHashes {
                guard try digest(replacement) == archive.sha256, try digest(source) == archive.sourceSHA256 else {
                    throw InvalidPack("The artwork pack or its original game data has changed. Choose a matching verified pack.")
                }
            }
        }
        return GeneratedArtworkPack(root: selected, manifest: manifest)
    }

    private static func child(named name: String, in folder: URL) throws -> URL {
        let matches = try FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)
            .filter { $0.lastPathComponent.caseInsensitiveCompare(name) == .orderedSame }
        guard matches.count == 1 else { throw InvalidPack("The original game data is missing or ambiguous.") }
        return matches[0]
    }

    private static func validSHA256(_ value: String) -> Bool {
        value.utf8.count == 64 && value.utf8.allSatisfy { (48...57).contains($0) || (97...102).contains($0) }
    }

    private static func digest(_ file: URL) throws -> String {
        let stream = try FileHandle(forReadingFrom: file)
        defer { try? stream.close() }
        var hash = SHA256()
        // Darwin FileHandle reads can autorelease their backing buffers. Release each chunk before the next
        // read, so hashing several large optional packs stays bounded rather than retaining every chunk.
        while try autoreleasepool(invoking: { () throws -> Bool in
            guard let block = try stream.read(upToCount: 1024 * 1024), !block.isEmpty else { return false }
            hash.update(data: block)
            return true
        }) {}
        return hash.finalize().map { String(format: "%02x", $0) }.joined()
    }
}
