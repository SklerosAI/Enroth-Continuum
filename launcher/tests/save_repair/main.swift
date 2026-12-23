import CryptoKit
import Foundation

// Source fixtures exercise the outbound boundary through a mock, never through a real model or account.
precondition(CommandLine.arguments.count == 2)
let profile = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true).standardizedFileURL.resolvingSymlinksInPath()
precondition(profile.path.hasPrefix("/Volumes/EnrothDev/Enroth-Continuum/artifacts/"))
let manager = FileManager.default
let initial = try manager.contentsOfDirectory(atPath: profile.path)
precondition(initial.isEmpty)
let root = profile.appendingPathComponent("quarantined-saves", isDirectory: true)
try manager.createDirectory(at: root, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
let executable = profile.appendingPathComponent("mock-cli-never-executed")
let executableBytes = Data("#!/bin/sh\nexit 89\n".utf8)
try executableBytes.write(to: executable, options: .withoutOverwriting)
try manager.setAttributes([.posixPermissions: 0o700], ofItemAtPath: executable.path)
let configFile = profile.appendingPathComponent("repair-config.json")
let build = "commit:" + String(repeating: "a", count: 40)
func digest(_ bytes: Data) -> String { SHA256.hash(data: bytes).map { String(format: "%02x", $0) }.joined() }
var configuration = SaveRepairConfiguration(formatVersion: 1, enabled: true, provider: "Anthropic", modelDisplayName: "Claude Opus 5.5",
                                            modelIdentifier: "configured-model-fixture", executable: executable.path,
                                            executableSHA256: digest(executableBytes), maximumBudgetUSD: 0.25)
func saveConfiguration() throws {
    try JSONEncoder().encode(configuration).write(to: configFile)
    try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: configFile.path)
}
try saveConfiguration()
var counter = 0
func notice(_ name: String = "save001.mm8", bytes: Data = Data("bad".utf8)) throws -> SaveQuarantineNotice {
    let directory = root.appendingPathComponent(String(format: "save-%04d", counter), isDirectory: true)
    counter += 1
    try manager.createDirectory(at: directory, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    let file = directory.appendingPathComponent(name)
    try bytes.write(to: file, options: .withoutOverwriting)
    try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: file.path)
    let metadata = directory.appendingPathComponent("notice.json")
    try JSONSerialization.data(withJSONObject: ["formatVersion": 1, "game": "mm8", "file": name, "byteCount": bytes.count]).write(to: metadata)
    try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: metadata.path)
    return SaveQuarantineNotice(transaction: directory, file: file, originalName: name, byteCount: UInt64(bytes.count))
}
func expectFailure(_ label: String, _ body: () throws -> Void) {
    do { try body(); preconditionFailure("Expected refusal: " + label) } catch {}
}
final class MockTransport: SaveRepairTransport {
    var calls = 0
    var requests: [[String: Any]] = []
    var reply: (([String: Any], URL) throws -> Data)?
    func exchange(_ request: Data, configuration: SaveRepairConfiguration, directory: URL) throws -> Data {
        calls += 1
        let input = try JSONSerialization.jsonObject(with: request) as! [String: Any]
        requests.append(input)
        if let reply { return try reply(input, directory) }
        return try JSONSerialization.data(withJSONObject: ["sourceSHA256": input["sha256"]!, "candidateBase64": Data("separate candidate".utf8).base64EncodedString()])
    }
}

let original = try notice()
let review = try SaveRepair.review(original, buildID: build, configurationFile: configFile)
let transport = MockTransport()
precondition(transport.calls == 0)
precondition(review.disclosure.contains(original.originalName))
precondition(review.disclosure.contains(review.sha256))
precondition(review.disclosure.contains("has not been verified"))
precondition(review.disclosure.contains("Anthropic Claude Opus 5.5"))
expectFailure("missing per-save consent") { _ = try SaveRepair.send(review, consent: nil, transport: transport) }
precondition(transport.calls == 0)
let consent = SaveRepairConsent.sendThisSave(review)
let candidate = try SaveRepair.send(review, consent: consent, transport: transport)
precondition(transport.calls == 1)
precondition(candidate.file.lastPathComponent == "candidate.mm8.unvalidated")
precondition(candidate.file.deletingLastPathComponent().deletingLastPathComponent() == original.transaction)
let candidateBytes = try Data(contentsOf: candidate.file)
let originalBytes = try Data(contentsOf: original.file)
precondition(candidateBytes == Data("separate candidate".utf8) && originalBytes == Data("bad".utf8))
precondition(candidate.sha256 == digest(candidateBytes))
precondition(Set(transport.requests[0].keys) == Set(["formatVersion", "game", "fileName", "byteCount", "sha256", "failure", "buildID", "saveBase64"]))
precondition(transport.requests[0]["saveBase64"] as? String == originalBytes.base64EncodedString())
precondition(transport.requests[0]["buildID"] as? String == build)
expectFailure("reused consent") { _ = try SaveRepair.send(review, consent: consent, transport: transport) }
precondition(transport.calls == 1)

let other = try notice("save002.mm8")
let otherReview = try SaveRepair.review(other, buildID: build, configurationFile: configFile)
expectFailure("same bytes in a different save") {
    _ = try SaveRepair.send(otherReview, consent: SaveRepairConsent.sendThisSave(review), transport: transport)
}
precondition(transport.calls == 1)
let changed = try notice()
let changedReview = try SaveRepair.review(changed, buildID: build, configurationFile: configFile)
try Data("sad".utf8).write(to: changed.file)
expectFailure("same-size changed hash") {
    _ = try SaveRepair.send(changedReview, consent: SaveRepairConsent.sendThisSave(changedReview), transport: transport)
}
precondition(transport.calls == 1)
let sized = try notice()
let sizedReview = try SaveRepair.review(sized, buildID: build, configurationFile: configFile)
try Data("changed size".utf8).write(to: sized.file)
expectFailure("changed byte count") {
    _ = try SaveRepair.send(sizedReview, consent: SaveRepairConsent.sendThisSave(sizedReview), transport: transport)
}
precondition(transport.calls == 1)
let oversized = try notice(bytes: Data(repeating: 0, count: SaveRepair.maximumSaveBytes + 1))
expectFailure("oversized selected save") { _ = try SaveRepair.review(oversized, buildID: build, configurationFile: configFile) }
let linked = try notice()
let linkedPath = linked.transaction.appendingPathComponent("linked.mm8")
try manager.createSymbolicLink(at: linkedPath, withDestinationURL: original.file)
let linkedNotice = SaveQuarantineNotice(transaction: linked.transaction, file: linkedPath, originalName: "linked.mm8", byteCount: 3)
expectFailure("symlink or unregistered retained file") { _ = try SaveRepair.review(linkedNotice, buildID: build, configurationFile: configFile) }
let outside = profile.appendingPathComponent("active.mm8")
try Data("bad".utf8).write(to: outside)
try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: outside.path)
let outsideNotice = SaveQuarantineNotice(transaction: profile, file: outside, originalName: "active.mm8", byteCount: 3)
expectFailure("outside quarantine transaction") { _ = try SaveRepair.review(outsideNotice, buildID: build, configurationFile: configFile) }

let missing = profile.appendingPathComponent("not-configured.json")
expectFailure("missing configuration") { _ = try SaveRepair.review(original, buildID: build, configurationFile: missing) }
let disabled = SaveRepairConfiguration(formatVersion: 1, enabled: false, provider: "Anthropic", modelDisplayName: "Claude Opus 5.5",
                                      modelIdentifier: "configured-model-fixture", executable: executable.path,
                                      executableSHA256: digest(executableBytes), maximumBudgetUSD: 0.25)
try JSONEncoder().encode(disabled).write(to: configFile)
expectFailure("disabled configuration") { _ = try SaveRepair.review(original, buildID: build, configurationFile: configFile) }
let optionModel = SaveRepairConfiguration(formatVersion: 1, enabled: true, provider: "Anthropic", modelDisplayName: "Claude Opus 5.5",
                                         modelIdentifier: "--dangerously-skip-permissions", executable: executable.path,
                                         executableSHA256: digest(executableBytes), maximumBudgetUSD: 0.25)
try JSONEncoder().encode(optionModel).write(to: configFile)
expectFailure("model option injection") { _ = try SaveRepair.review(original, buildID: build, configurationFile: configFile) }
try saveConfiguration()
precondition(transport.calls == 1)

let changedConfiguration = try notice()
let configurationReview = try SaveRepair.review(changedConfiguration, buildID: build, configurationFile: configFile)
configuration = SaveRepairConfiguration(formatVersion: 1, enabled: true, provider: "Anthropic", modelDisplayName: "Claude Opus 5.5",
                                         modelIdentifier: "different-configured-model", executable: executable.path,
                                         executableSHA256: digest(executableBytes), maximumBudgetUSD: 0.25)
try saveConfiguration()
expectFailure("changed destination") {
    _ = try SaveRepair.send(configurationReview, consent: SaveRepairConsent.sendThisSave(configurationReview), transport: transport)
}
precondition(transport.calls == 1)
let executableReview = try SaveRepair.review(changedConfiguration, buildID: build, configurationFile: configFile)
try Data("#!/bin/sh\nexit 88\n".utf8).write(to: executable)
expectFailure("changed executable") {
    _ = try SaveRepair.send(executableReview, consent: SaveRepairConsent.sendThisSave(executableReview), transport: transport)
}
precondition(transport.calls == 1)
try executableBytes.write(to: executable)
try manager.setAttributes([.posixPermissions: 0o700], ofItemAtPath: executable.path)
try manager.setAttributes([.posixPermissions: 0o644], ofItemAtPath: configFile.path)
expectFailure("public configuration") { _ = try SaveRepair.review(original, buildID: build, configurationFile: configFile) }
try manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: configFile.path)

for mode in ["transport-error", "wrong-hash", "bad-base64", "empty", "unchanged", "oversized", "extra-path", "collision"] {
    let item = try notice()
    let itemReview = try SaveRepair.review(item, buildID: build, configurationFile: configFile)
    let mock = MockTransport()
    mock.reply = { input, directory in
        if mode == "transport-error" { throw SaveRepairError("Explicit mock failure") }
        if mode == "oversized" { return Data(repeating: 0, count: SaveRepair.maximumResponseBytes + 1) }
        if mode == "collision" {
            let target = directory.appendingPathComponent("candidate.mm8.unvalidated")
            try Data("existing sentinel".utf8).write(to: target, options: .withoutOverwriting)
        }
        var response: [String: Any] = ["sourceSHA256": input["sha256"]!, "candidateBase64": Data("candidate".utf8).base64EncodedString()]
        if mode == "wrong-hash" { response["sourceSHA256"] = String(repeating: "0", count: 64) }
        if mode == "bad-base64" { response["candidateBase64"] = "%%%" }
        if mode == "empty" { response["candidateBase64"] = "" }
        if mode == "unchanged" { response["candidateBase64"] = input["saveBase64"] }
        if mode == "extra-path" { response["path"] = "../saves/save000.mm8" }
        return try JSONSerialization.data(withJSONObject: response)
    }
    expectFailure(mode) { _ = try SaveRepair.send(itemReview, consent: SaveRepairConsent.sendThisSave(itemReview), transport: mock) }
    precondition(mock.calls == 1)
    let retained = try Data(contentsOf: item.file)
    precondition(retained == Data("bad".utf8))
    if mode == "collision" {
        let folders = try manager.contentsOfDirectory(at: item.transaction, includingPropertiesForKeys: nil)
        let directory = folders.first { $0.lastPathComponent.hasPrefix("repair-") }!
        let sentinel = try Data(contentsOf: directory.appendingPathComponent("candidate.mm8.unvalidated"))
        precondition(sentinel == Data("existing sentinel".utf8))
    }
}

let arguments = ClaudeSaveRepairCLI.arguments(configuration)
precondition(arguments.contains("--bare") && arguments.contains("--restricted") && arguments.contains("--strict-mcp-config"))
precondition(arguments[arguments.firstIndex(of: "--tools")! + 1] == "")
precondition(arguments[arguments.firstIndex(of: "--model")! + 1] == configuration.modelIdentifier)
precondition(!arguments.contains("--add-dir") && !arguments.contains("--continue") && !arguments.contains("--resume"))
let environment = ClaudeSaveRepairCLI.environment(base: ["ANTHROPIC_API_KEY": "fixture-not-a-credential", "ANTHROPIC_BASE_URL": "https://invalid.example",
                                                        "HTTPS_PROXY": "https://invalid.example", "OPENENROTH_MM8_PATH": "/private-assets"], directory: profile)
precondition(Set(environment.keys) == Set(["PATH", "HOME", "TMPDIR", "CLAUDE_CONFIG_DIR", "LANG", "ANTHROPIC_API_KEY"]))
precondition(environment["HOME"] == profile.path && environment["CLAUDE_CONFIG_DIR"] == profile.path)
precondition(!FileManager.default.fileExists(atPath: profile.appendingPathComponent("saves").path))
print("Atlas per-save repair consent and candidate boundaries passed with mock transport only")
