import Darwin
import Foundation

/** A retained local save and its quarantine transaction. */
struct SaveQuarantineNotice {
    let transaction: URL
    let file: URL
    let originalName: String
    let byteCount: UInt64
    var game = "mm8" // `mm6`, `mm7` or `mm8`, as the notice names it.
    var reason = "" // The game's sentence on why it moved the save, empty when the notice gives none.

    func acknowledge() throws {
        let marker = transaction.appendingPathComponent("acknowledged")
        try Data("acknowledged locally\n".utf8).write(to: marker, options: .withoutOverwriting)
        try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: marker.path)
    }
}

enum SaveQuarantine {
    /** Save file suffix of each game that retains saves. */
    static let suffixes = ["mm6": ".ec6", "mm7": ".mm7", "mm8": ".mm8"]

    private static func metadata(_ url: URL, directory: Bool) -> stat? {
        var value = stat()
        guard lstat(url.path, &value) == 0, value.st_uid == geteuid(),
              (value.st_mode & mode_t(S_IFMT)) == (directory ? mode_t(S_IFDIR) : mode_t(S_IFREG)),
              (value.st_mode & 0o077) == 0 else { return nil }
        return value
    }

    /**
     * Scans only complete local quarantine transactions. Prepared notices without retained files are ignored.
     *
     * @param profile                   Profile folder that holds `quarantined-saves`.
     * @param game                      Game whose notices to return, `mm6`, `mm7` or `mm8`. Notices of another game
     *                                  are ignored.
     * @param includeAcknowledged       Whether to return notices the player already acknowledged.
     */
    static func pending(in profile: URL, game: String = "mm8", includeAcknowledged: Bool = false) -> [SaveQuarantineNotice] {
        guard let suffix = suffixes[game] else { return [] }
        let root = profile.standardizedFileURL.resolvingSymlinksInPath().appendingPathComponent("quarantined-saves", isDirectory: true)
        guard metadata(root, directory: true) != nil,
              let children = try? FileManager.default.contentsOfDirectory(at: root, includingPropertiesForKeys: nil) else { return [] }
        return children.sorted { $0.lastPathComponent < $1.lastPathComponent }.prefix(10_000).compactMap { transaction in
            let name = transaction.lastPathComponent
            guard name.count == 9, name.hasPrefix("save-"), name.dropFirst(5).allSatisfy({ $0.isASCII && $0.isNumber }),
                  metadata(transaction, directory: true) != nil else { return nil }
            let acknowledgement = transaction.appendingPathComponent("acknowledged")
            var marker = stat()
            let markerExists = lstat(acknowledgement.path, &marker) == 0
            guard includeAcknowledged || (!markerExists && errno == ENOENT) else { return nil }
            let notice = transaction.appendingPathComponent("notice.json")
            guard let info = metadata(notice, directory: false), info.st_size > 0, info.st_size <= 4096,
                  let bytes = try? Data(contentsOf: notice), bytes.count == Int(info.st_size),
                  let value = try? JSONSerialization.jsonObject(with: bytes) as? [String: Any],
                  value["formatVersion"] as? Int == 1, value["game"] as? String == game,
                  let original = value["file"] as? String, original.utf8.count <= 255,
                  original.hasSuffix(suffix) || original.hasSuffix(suffix + ".bak"),
                  !original.contains("/"), !original.contains("\\"), !original.contains("\0"),
                  let count = value["byteCount"] as? NSNumber,
                  count.doubleValue >= 0, count.doubleValue <= 64 * 1024 * 1024,
                  count.doubleValue == Double(count.uint64Value) else { return nil }
            let file = transaction.appendingPathComponent(original)
            guard let retained = metadata(file, directory: false), retained.st_size >= 0,
                  UInt64(retained.st_size) == count.uint64Value else { return nil }
            let reason = (value["reason"] as? String).flatMap { $0.utf8.count <= 512 ? $0 : nil } ?? ""
            return SaveQuarantineNotice(transaction: transaction, file: file, originalName: original, byteCount: count.uint64Value,
                                        game: game, reason: reason)
        }
    }
}
