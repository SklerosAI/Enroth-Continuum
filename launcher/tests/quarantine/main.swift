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

func transaction(_ index: Int, original: String = "save001.mm8", payload: Bool = true) throws -> URL {
    let folder = root.appendingPathComponent(String(format: "save-%04d", index), isDirectory: true)
    try manager.createDirectory(at: folder, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    let notice = folder.appendingPathComponent("notice.json")
    let data = try JSONSerialization.data(withJSONObject: ["formatVersion": 1, "game": "mm8", "file": original, "byteCount": 3])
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
print("Atlas local quarantine boundaries passed")
