#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8MapFixes.h"
#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/Snapshots/MM8NpcState.h"

class Blob;
class FileSystem;
class EvtProgram;
struct ItemTable;
struct MapTable;
struct PortraitFrameTable;
struct OverlayTable;
struct MonsterStats;
struct MonsterList;
struct ObjectTable;
struct SpriteFrameTable;
struct SpellStats;
struct HostilityTable;
struct MM8SessionResources;
class MM8ForkContext;
namespace mm8 {
struct PortraitRules;
struct CustomRecruitRules;
struct CustomRecruitBuiltins;
class CustomRecruitCatalog;
class ClassFormCatalog;
class AppearanceCatalog;
enum class EnhancedMinotaurPath;
}

/** Matching selected MM8 resources, supplied after table initialization and before any session mutations. */
struct MM8SessionResourceInputs {
    const Blob &originalGames;
    const mm8::PortraitRules &portraits;
    const ItemTable &items;
    const MapTable &maps;
    const PortraitFrameTable &portraitFrames;
    const NPCStats &npcs;
    const OverlayTable &overlays;
    const MonsterStats &monsterStats;
    const MonsterList &monsters;
    const ObjectTable &objects;
    const SpriteFrameTable &spriteFrames;
    const SpellStats &spells;
    const HostilityTable &hostility;
    MM8NpcDomains additionalNpcDomains = {}; // Independently validated definitions, never inferred from live edits.
    const MM8ForkContext *forkContext = nullptr; // Copied explicit live-instance bindings, otherwise native defaults.
    const mm8::CustomRecruitCatalog *customRecruits = nullptr; // Definition provider copied by the owning bundle.
    const mm8::ClassFormCatalog *classForms = nullptr; // Selected rules copied without global lookup or default synthesis.
    std::span<const mm8::PromotionQuestBindingDefinition> promotionQuestBindings = {}; // Explicit copied opt-in, never inferred from NPC edits.
    const EvtProgram *promotionQuestProgram = nullptr; // Selected global program; required exactly when bindings are nonempty.
    const mm8::AppearanceCatalog *appearances = nullptr; // Immutable copied appearance/model definitions and pixels.
    std::optional<mm8::EnhancedMinotaurPath> enhancedMinotaurDefaultPath; // Frozen opt-in/default for native-family adoption.
    mm8::MapFixes mapFixes = {}; // Applied to the copied archive, as to the live one.
    std::optional<std::string> enhancedMinotaurRefusalReason = std::nullopt;
};

/**
 * Owns copied archive bytes and resource meanings for one MM8 resource generation. Construction performs no global
 * lookup, asset loading, RNG, session staging or live publication. Production freezes selected definitions for the
 * process and rebuilds on relaunch, not at capture/menu refresh. Test replacement must construct a new generation.
 * Current/custom NPC values never expand its frozen authored domains.
 */
class MM8SessionResourceBundle {
 public:
    MM8SessionResourceBundle(GameTitle title, const MM8SessionResourceInputs &inputs);
    ~MM8SessionResourceBundle();
    MM8SessionResourceBundle(const MM8SessionResourceBundle &) = delete;
    MM8SessionResourceBundle &operator=(const MM8SessionResourceBundle &) = delete;
    MM8SessionResourceBundle(MM8SessionResourceBundle &&) = delete;
    MM8SessionResourceBundle &operator=(MM8SessionResourceBundle &&) = delete;

    /** Borrow only while this immovable bundle lives. The view contains no references to the original inputs. */
    const MM8SessionResources &view() const &;
    const MM8SessionResources &view() const && = delete;

    /** Borrowed immutable live-quest definitions only; null when inactive. Not part of the session persistence view. */
    const mm8::PromotionQuestBindingCatalog *promotionQuestBindings() const &;
    const mm8::PromotionQuestBindingCatalog *promotionQuestBindings() const && = delete;

    const std::optional<std::string> &enhancedMinotaurRefusalReason() const &;
    const std::optional<std::string> &enhancedMinotaurRefusalReason() const && = delete;

    /** Immutable process-local generation, distinct even when an allocator reuses a previous bundle address. */
    uint64_t generation() const noexcept;

 private:
    friend std::unique_ptr<MM8SessionResourceBundle> loadMM8SessionResourceBundle(GameTitle,
        const MM8SessionResourceInputs &, const FileSystem &, const mm8::CustomRecruitRules &, const mm8::CustomRecruitBuiltins &);
    struct State;
    std::unique_ptr<State> _state;
    uint64_t _generation = 0;
};

/** Reads the optional local manifest and the enabled builtins against copied selected resources before publishing a complete provider. */
std::unique_ptr<MM8SessionResourceBundle> loadMM8SessionResourceBundle(GameTitle title,
    const MM8SessionResourceInputs &inputs, const FileSystem &files, const mm8::CustomRecruitRules &rules,
    const mm8::CustomRecruitBuiltins &builtins);
