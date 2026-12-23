#pragma once

#include <memory>
#include <functional>
#include <string_view>

class Blob;
struct MM8SessionResources;

namespace mm8 {
/** Paused publication transaction used by the title-owned profile bridge and internal controls. */
class SessionRestore {
 public:
    SessionRestore(const Blob &bytes, const MM8SessionResources &resources, std::string_view slotName = {});
    ~SessionRestore();
    void publishParty();
    void buildWorld();
    void restoreBeforeEvents();
    void complete();

    /**
     * @param rollback                  Called once if the restore is abandoned instead of completed, after the restore
     *                                  and its session backing are released.
     */
    void setAbandonRollback(std::function<void()> rollback);

 private:
    friend bool abandonSessionRestore(bool allowUnpublished);

    struct State;
    std::unique_ptr<State> _state;
    std::function<void()> _abandonRollback;
};

/**
 * Validates detached owners and resources before replacing live state. Caller must quarantine the engine until
 * DoPrepareWorld(true, ...) succeeds. There is no rollback of an already published world; failures abandon to
 * Main Menu. This route does not read a profile. Native import compatibility remains a separate owner-coverage gate.
 */
void beginSessionRestore(const Blob &bytes, const MM8SessionResources &resources, std::string_view slotName = {});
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
