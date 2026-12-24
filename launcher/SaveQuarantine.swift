import Darwin
import Foundation

/** A retained local save and its quarantine transaction. */
struct SaveQuarantineNotice {
    let transaction: URL
    let file: URL
    let originalName: String
    let byteCount: UInt64
    var game = "mm8"
    var reason = "" // Empty when the notice omits a usable reason.
    var retainedAt = Date.distantPast // When the notice was written.

    func acknowledge() throws {
        let marker = transaction.appendingPathComponent("acknowledged")
        try Data("acknowledged locally\n".utf8).write(to: marker, options: .withoutOverwriting)
        try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: marker.path)
    }
}

enum SaveQuarantine {
    static let suffixes = ["mm6": ".ec6", "mm7": ".mm7", "mm8": ".mm8"]

    private static func metadata(_ url: URL, directory: Bool) -> stat? {
        var value = stat()
        guard lstat(url.path, &value) == 0, value.st_uid == geteuid(),
              (value.st_mode & mode_t(S_IFMT)) == (directory ? mode_t(S_IFDIR) : mode_t(S_IFREG)),
              (value.st_mode & 0o077) == 0 else { return nil }
        return value
    }

    /**
     * @param profile                   Profile folder that holds `quarantined-saves`.
     * @param game                      Game ID used in retention notices.
     * @param includeAcknowledged       Whether to include notices the player already acknowledged.
     * @return                          Notices backed by a retained file, in transaction folder order.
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
                  count.doubleValue >= 0, count.doubleValue <= Double(1 << 53),
                  count.doubleValue == Double(count.uint64Value) else { return nil }
            let file = transaction.appendingPathComponent(original)
            guard let retained = metadata(file, directory: false), retained.st_size >= 0,
                  UInt64(retained.st_size) == count.uint64Value else { return nil } // Listing reads only metadata, so a file of any size can be listed.
            let reason = (value["reason"] as? String).flatMap { $0.utf8.count <= 512 ? $0 : nil } ?? ""
            let written = Date(timeIntervalSince1970: TimeInterval(info.st_mtimespec.tv_sec) + TimeInterval(info.st_mtimespec.tv_nsec) / 1e9)
            return SaveQuarantineNotice(transaction: transaction, file: file, originalName: original, byteCount: count.uint64Value,
                                        game: game, reason: reason, retainedAt: written)
        }
    }

    /**
     * @param notices                   Pending notices of every game.
     * @param returningGame             Game ID of the game that just exited, or nil when the player opened the review.
     * @return                          The returning game's notices, then the others, each newest first.
     */
    static func reviewOrder(_ notices: [SaveQuarantineNotice], returningGame: String?) -> [SaveQuarantineNotice] {
        notices.enumerated().sorted { lhs, rhs in
            let lhsReturning = lhs.element.game == returningGame
            let rhsReturning = rhs.element.game == returningGame
            if lhsReturning != rhsReturning { return lhsReturning }
            if lhs.element.retainedAt != rhs.element.retainedAt { return lhs.element.retainedAt > rhs.element.retainedAt }
            return lhs.offset < rhs.offset
        }.map(\.element)
    }
}
