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

// MM6 and MM7 retain saves through the same notice. Each scan returns only its own game's files.
_ = try transaction(5, original: "autosave.ec6", game: "mm6", reason: "The game could not read this save.")
_ = try transaction(6, original: "crashsave.mm7.bak", game: "mm7")
_ = try transaction(7, original: "save003.mm7", game: "mm6")
_ = try transaction(8, original: "save004.mm8", game: "mm9")
let mm6 = SaveQuarantine.pending(in: profile, game: "mm6")
precondition(mm6.map(\.originalName) == ["autosave.ec6"])
precondition(mm6[0].game == "mm6" && mm6[0].reason == "The game could not read this save.")
let mm7 = SaveQuarantine.pending(in: profile, game: "mm7")
precondition(mm7.map(\.originalName) == ["crashsave.mm7.bak"] && mm7[0].reason.isEmpty)
precondition(SaveQuarantine.pending(in: profile).isEmpty)
precondition(SaveQuarantine.pending(in: profile, game: "mm9").isEmpty)
print("Atlas local quarantine boundaries passed")
