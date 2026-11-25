// No AppKit startup, windows, game processes or private data are needed for these lifecycle checks.
let cases: [(String, Bool, Bool, Bool, Bool)] = [
    ("idle launcher", false, false, false, true),
    ("unrecorded game or pending game-exit callback", true, false, false, false),
    ("game with recorder", true, false, true, false),
    ("game exit began finalization", true, true, true, false),
    ("game callback still owns the process", true, true, false, false),
    ("recorder finalizing after game exit", false, true, true, false),
    ("recorder exited, finalization callback pending", false, true, false, false),
    ("slow recorder remains after finalization timeout", false, false, true, false),
]
for (scenario, game, finalizing, recorder, expected) in cases {
    let policy = AtlasLifecyclePolicy(hasGameProcess: game, recordingFinalizing: finalizing,
                                      recorderIsRunning: recorder)
    precondition(policy.canQuit == expected, scenario)
}

// Returning to the fully idle state releases Quit after either recorded or unrecorded play.
let returnedToAtlas = AtlasLifecyclePolicy(hasGameProcess: false, recordingFinalizing: false,
                                          recorderIsRunning: false)
precondition(returnedToAtlas.canQuit)
print("Atlas native lifecycle checks passed")
