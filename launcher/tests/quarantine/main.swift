import Foundation

// The caller supplies an empty SSD scratch directory. These are explicit metadata fixtures, never game saves.
precondition(CommandLine.arguments.count == 2)
let profile = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true)
precondition(profile.path.hasPrefix("/Volumes/EnrothDev/Enroth-Continuum/artifacts/"))
let manager = FileManager.default
let initialEntries = try manager.contentsOfDirectory(atPath: profile.path)
precondition(initialEntries.isEmpty)
let root = profile.appendingPathComponent("quarantined-saves", isDirectory: true)
try manager.createDirectory(at: root, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])

func transaction(_ index: Int, original: String = "save001.mm8", game: String = "mm8", reason: String? = nil,
                 payload: Bool = true) throws -> URL {
    let folder = root.appendingPathComponent(String(format: "save-%04d", index), isDirectory: true)
    try manager.createDirectory(at: folder, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    let notice = folder.appendingPathComponent("notice.json")
    var fields: [String: Any] = ["formatVersion": 1, "game": game, "file": original, "byteCount": 3]
    if let reason { fields["reason"] = reason }
    let data = try JSONSerialization.data(withJSONObject: fields)
    try data.write(to: notice, options: .withoutOverwriting)
    try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: notice.path)
    if payload {
        let file = folder.appendingPathComponent(original)
        try Data("bad".utf8).write(to: file, options: .withoutOverwriting)
        try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: file.path)
    }
    return folder
}

let complete = try transaction(0)
precondition(SaveQuarantine.pending(in: profile).map(\.originalName) == ["save001.mm8"])
let notice = SaveQuarantine.pending(in: profile)[0]
try notice.acknowledge()
precondition(SaveQuarantine.pending(in: profile).isEmpty)
let retainedBytes = try Data(contentsOf: complete.appendingPathComponent("save001.mm8"))
precondition(retainedBytes == Data("bad".utf8))
_ = try transaction(1, payload: false)
_ = try transaction(2, original: "../save002.mm8", payload: false)
let linked = try transaction(3, payload: false)
try manager.createSymbolicLink(at: linked.appendingPathComponent("save001.mm8"), withDestinationURL: complete.appendingPathComponent("save001.mm8"))
let publicFolder = try transaction(4)
try manager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: publicFolder.path)
precondition(SaveQuarantine.pending(in: profile).isEmpty)

// Each game lists complete notices for its own save suffix.
_ = try transaction(5, original: "autosave.ec6", game: "mm6", reason: "The game could not read this save.")
_ = try transaction(6, original: "crashsave.mm7.bak", game: "mm7")
_ = try transaction(7, original: "save003.mm7", game: "mm6")
_ = try transaction(8, original: "save004.mm8", game: "mm9")
let mm6Written = Date(timeIntervalSince1970: 1_000_000)
try manager.setAttributes([.modificationDate: mm6Written], ofItemAtPath: root.appendingPathComponent("save-0005/notice.json").path)
let mm6 = SaveQuarantine.pending(in: profile, game: "mm6")
precondition(mm6.map(\.originalName) == ["autosave.ec6"])
precondition(mm6[0].game == "mm6" && mm6[0].reason == "The game could not read this save.")
precondition(mm6[0].retainedAt == mm6Written)
let mm7 = SaveQuarantine.pending(in: profile, game: "mm7")
precondition(mm7.map(\.originalName) == ["crashsave.mm7.bak"] && mm7[0].reason.isEmpty)
precondition(SaveQuarantine.pending(in: profile).isEmpty)
precondition(SaveQuarantine.pending(in: profile, game: "mm9").isEmpty)
// A save over 64 MiB that a game moved aside without reading it was left out of the review.
let oversized = root.appendingPathComponent("save-0090", isDirectory: true)
try manager.createDirectory(at: oversized, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
let oversizedBytes: UInt64 = 64 * 1024 * 1024 + 1
let oversizedNotice = try JSONSerialization.data(withJSONObject: ["formatVersion": 1, "game": "mm7", "file": "quicksave1.mm7",
                                                                  "byteCount": oversizedBytes, "reason": "The save is too large to read."])
try oversizedNotice.write(to: oversized.appendingPathComponent("notice.json"), options: .withoutOverwriting)
try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: oversized.appendingPathComponent("notice.json").path)
let oversizedFile = oversized.appendingPathComponent("quicksave1.mm7")
precondition(manager.createFile(atPath: oversizedFile.path, contents: nil, attributes: [.posixPermissions: 0o600]))
precondition(truncate(oversizedFile.path, off_t(oversizedBytes)) == 0) // Sparse, so the fixture takes no space.
try manager.setAttributes([.posixPermissions: 0o200], ofItemAtPath: oversizedFile.path) // Listing must not need to read it.
let large = SaveQuarantine.pending(in: profile, game: "mm7").filter { $0.transaction.lastPathComponent == "save-0090" }
precondition(large.map(\.originalName) == ["quicksave1.mm7"] && large[0].byteCount == oversizedBytes)
precondition(large[0].reason == "The save is too large to read.")
try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: oversizedFile.path)
try manager.removeItem(at: oversized)

// Returning from MM7 kept showing an older MM6 notice, while the save MM7 had just retained waited behind it.
func listed(_ game: String, _ name: String, _ seconds: TimeInterval) -> SaveQuarantineNotice {
    SaveQuarantineNotice(transaction: root, file: root.appendingPathComponent(name), originalName: name, byteCount: 3, game: game,
                         retainedAt: Date(timeIntervalSince1970: seconds))
}
let waiting = [listed("mm6", "old.ec6", 100), listed("mm7", "older.mm7", 50), listed("mm8", "newest.mm8", 400),
               listed("mm7", "newer.mm7", 300)]
precondition(SaveQuarantine.reviewOrder(waiting, returningGame: "mm7").map(\.originalName) == ["newer.mm7", "older.mm7", "newest.mm8", "old.ec6"])
precondition(SaveQuarantine.reviewOrder(waiting, returningGame: nil).map(\.originalName) == ["newest.mm8", "newer.mm7", "old.ec6", "older.mm7"])
print("Atlas local quarantine boundaries passed")
