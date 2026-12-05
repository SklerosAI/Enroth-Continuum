import Foundation

/** Shared policy for passive recordings of the three bundled engines. */
enum DiagnosticRecording {
    static let markerName = ".enroth-recording-session"
    static let marker = Data("Enroth Continuum rolling diagnostics v1\n".utf8)

    static func isEnabled(_ preferences: [String: Any]) -> Bool {
        if let enabled = preferences["recording.diagnostics.enabled"] as? Bool { return enabled }
        if let enabled = preferences["recording.mm7.diagnostics"] as? Bool { return enabled }
        return preferences["recording.mm7.enabled"] as? Bool ?? false
    }

    static func baseDirectory(for build: GameBuild, support: URL, preferences: [String: Any]) -> URL {
        if let path = preferences["recording.\(build.dataTitle).path"] as? String {
            return URL(fileURLWithPath: path, isDirectory: true)
        }
        let root = (preferences["recording.path"] as? String).map { URL(fileURLWithPath: $0, isDirectory: true) }
            ?? support.appendingPathComponent("Recordings", isDirectory: true)
        return root.appendingPathComponent(build.dataTitle.uppercased(), isDirectory: true)
    }

    static func arguments(script: URL, session: URL, build: GameBuild, profile: URL, app: URL,
                          helper: URL, volumeID: String, gameArguments: [String]) -> [String] {
        [script.path, "run", "--session", session.path, "--build", build.rawValue,
         "--profile", profile.path, "--app", app.path, "--helper", helper.path,
         "--expected-volume-id", volumeID, "--"] + gameArguments
    }
}
