import CryptoKit
import Darwin
import Foundation

// Each local executable ignores the model arguments and runs only its explicit fixture behavior.
precondition(CommandLine.arguments.count == 2)
let root = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true).standardizedFileURL.resolvingSymlinksInPath()
precondition(root.path.hasPrefix("/Volumes/EnrothDev/Enroth-Continuum/artifacts/"))
let manager = FileManager.default
let initial = try manager.contentsOfDirectory(atPath: root.path)
precondition(initial.isEmpty)
let request = Data("{\"fixture\":true}".utf8)
let candidateJSON = "{\"sourceSHA256\":\"fixture\",\"candidateBase64\":\"Y2FuZGlkYXRl\"}"
let successfulOutput = try JSONSerialization.data(withJSONObject: ["type": "result", "is_error": false, "result": candidateJSON])
let successText = String(data: successfulOutput, encoding: .utf8)!
let cases: [(String, String, Bool)] = [
    ("success", "printf '%s' '" + successText + "'\nexit 0\n", true),
    ("malformed", "printf 'not-json'\nexit 0\n", false),
    ("nonzero", "printf '%s' '" + successText + "'\nexit 7\n", false),
    ("huge", "exec /usr/bin/yes X\n", false),
    ("deadline-with-child", "trap '' TERM\n/bin/sleep 30 &\nprintf '%s' \"$!\" > child.pid\nwait\n", false),
    ("success-with-child", "/bin/sleep 30 >/dev/null 2>&1 &\nprintf '%s' \"$!\" > child.pid\nprintf '%s' '" + successText + "'\nexit 0\n", true)
]

func absent(_ pid: pid_t) -> Bool { kill(pid, 0) != 0 && errno == ESRCH }
for (name, body, succeeds) in cases {
    let folder = root.appendingPathComponent(name, isDirectory: true)
    try manager.createDirectory(at: folder, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    let executable = folder.appendingPathComponent("fake-claude")
    let script = Data(("#!/bin/sh\nprintf '%s' \"$$\" > leader.pid\ncat >/dev/null\n" + body).utf8)
    try script.write(to: executable, options: .withoutOverwriting)
    try manager.setAttributes([.posixPermissions: 0o700], ofItemAtPath: executable.path)
    let sha = SHA256.hash(data: script).map { String(format: "%02x", $0) }.joined()
    let configuration = SaveRepairConfiguration(formatVersion: 1, enabled: true, provider: "Anthropic", modelDisplayName: "Claude Opus 5.5",
                                                modelIdentifier: "fixture-never-a-model-call", executable: executable.path,
                                                executableSHA256: sha, maximumBudgetUSD: 0.25)
    let start = ProcessInfo.processInfo.systemUptime
    var success = false
    do {
        let reply = try ClaudeSaveRepairCLI(timeout: name == "deadline-with-child" ? 0.15 : 2, terminationGrace: 0.03, reapingGrace: 1,
                                           baseEnvironment: ["ANTHROPIC_API_KEY": "fixture-not-a-credential"])
            .exchange(request, configuration: configuration, directory: folder)
        precondition(reply == Data(candidateJSON.utf8))
        success = true
    } catch {
        precondition(!succeeds, "Unexpected failure in " + name + ": " + error.localizedDescription)
    }
    precondition(success == succeeds, "Outcome " + name)
    precondition(ProcessInfo.processInfo.systemUptime - start < 5, "Bounded process cleanup " + name)
    let leaderText = try String(contentsOf: folder.appendingPathComponent("leader.pid"), encoding: .utf8)
    let leader = pid_t(leaderText)!
    var status: Int32 = 0
    precondition(waitpid(leader, &status, WNOHANG) == -1 && errno == ECHILD, "Leader was not already reaped " + name)
    precondition(absent(leader), "Leader remains " + name)
    let childFile = folder.appendingPathComponent("child.pid")
    if manager.fileExists(atPath: childFile.path) {
        let child = pid_t(try String(contentsOf: childFile, encoding: .utf8))!
        let deadline = ProcessInfo.processInfo.systemUptime + 2
        while !absent(child) && ProcessInfo.processInfo.systemUptime < deadline { Thread.sleep(forTimeInterval: 0.01) }
        precondition(absent(child), "Owned-group child remains " + name)
    }
    let response = folder.appendingPathComponent("response.json")
    if manager.fileExists(atPath: response.path) {
        let attributes = try manager.attributesOfItem(atPath: response.path)
        precondition((attributes[.size] as! NSNumber).intValue <= SaveRepair.maximumResponseBytes)
    }
    if name == "huge" || name == "deadline-with-child" {
        precondition(!manager.fileExists(atPath: response.path), "A failed stream was written to disk " + name)
    }
}
print("Atlas production CLI transport passed local fake executable success/failure/output/deadline/group/reaping checks")
