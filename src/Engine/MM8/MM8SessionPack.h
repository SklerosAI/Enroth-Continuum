#pragma once

#include <memory>
#include <span>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8AppearanceManifest.h"

class EvtProgram;
class FileSystem;
class MM8SessionResourceBundle;
struct MM8SessionResourceInputs;
struct NPCTopic;
namespace mm8 { struct ClassFormNativeContext; }

namespace mm8 {

/** Whether a session pack carries the Dragoon class provider. */
enum class DragoonProvider {
    DRAGOON_PROVIDER_FROM_OPTION, // Only while the Dragoon option is on.
    DRAGOON_PROVIDER_INCLUDED, // Whatever the option says.
};
using enum DragoonProvider;

/**
 * Ordinary selected-profile pack admission. Loads one immutable class source, explicit promotion bindings and
 * recruits and appearance files into a detached candidate. Appearance requirements come from the selected renderer.
 * No references to caller inputs escape. Caller publishes only the returned bundle. Supplied class/recruit/fork/
 * binding/appearance owners are forbidden on this path.
 * Active bindings additionally require the authored first-family NPC/topic/map/program and selected reply text.
 * Missing bindings remain inactive, not a persisted required capability. No live-engine access, callbacks, RNG or Party writes.
 * `dragoon` decides whether the Dragoon forms, promotions and Valkyrie are part of the pack.
 */
std::unique_ptr<MM8SessionResourceBundle> loadMM8SessionPack(GameTitle title, const MM8SessionResourceInputs &base,
    const FileSystem &files, const ClassFormNativeContext &nativeClasses, const EvtProgram &globalProgram,
    std::span<const NPCTopic> authoredTopics, const AppearanceRequirementsProvider &appearanceRequirements = {},
    DragoonProvider dragoon = DRAGOON_PROVIDER_FROM_OPTION);

} // namespace mm8
