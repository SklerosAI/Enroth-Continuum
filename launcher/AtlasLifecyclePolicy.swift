/// The launcher must remain alive until its child and recording exit callbacks have finished.
struct AtlasLifecyclePolicy {
    let hasGameProcess: Bool
    let recordingFinalizing: Bool
    let recorderIsRunning: Bool

    var canQuit: Bool {
        !hasGameProcess && !recordingFinalizing && !recorderIsRunning
    }
}
