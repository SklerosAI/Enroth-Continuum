#pragma once

#include <memory>
#include <functional>

class Blob;
struct MM8SessionResources;

namespace mm8 {
/** Internal publication transaction. Ordinary preview save/load admission remains closed. */
class SessionRestore {
 public:
    SessionRestore(const Blob &bytes, const MM8SessionResources &resources);
    ~SessionRestore();
    void publishParty();
    void buildWorld();
    void restoreBeforeEvents();
    void complete();

 private:
    struct State;
    std::unique_ptr<State> _state;
};

/**
 * Validates detached owners and resources before replacing live state. Caller must quarantine the engine until
 * DoPrepareWorld(true, ...) succeeds. There is no rollback of an already published world; failures abandon to
 * Main Menu. This internal route neither reads a profile nor authorizes an in-game replacement or native import.
 */
void beginSessionRestore(const Blob &bytes, const MM8SessionResources &resources);
/**
 * Quarantines a partial restore, or an explicit Main Menu refusal before publication.
 * Preserves old backing in the latter case.
 */
bool abandonSessionRestore(bool allowUnpublished = false);
/** Arms imported backing after all world preparation/callbacks finish, while the clock remains paused. */
void completeSessionRestore();
namespace testing {
/** Internal headless fence, after world construction/RNG restore and before map callbacks. */
void setRestorePreEventCheckpoint(std::function<void()> callback);
/** Internal headless fence, after callbacks and before capture authority is armed. */
void setRestoreCompletionCheckpoint(std::function<void()> callback);
} // namespace testing
} // namespace mm8
