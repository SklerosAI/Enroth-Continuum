#include "MM8PromotionQuest.h"

#include <algorithm>
#include <array>
#include <climits>
#include <exception>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8PromotionQuestStage.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/Mouse.h"

#include "Library/Logger/Logger.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

namespace mm8 {
namespace {

template<class Npc>
auto &promotionTopic(Npc &npc, int slot) noexcept {
    static constexpr std::array<unsigned int NPCData::*, 6> fields = {
        &NPCData::dialogue_1_evt_id, &NPCData::dialogue_2_evt_id, &NPCData::dialogue_3_evt_id,
        &NPCData::dialogue_4_evt_id, &NPCData::dialogue_5_evt_id, &NPCData::dialogue_6_evt_id};
    return npc.*fields[slot]; // Addresses come only from the immutable, admitted family profile.
}

bool promotionInProgress = false; // Private synchronous guard; no queued/reusable publication ticket exists.

void requireQuest(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 scoped promotion quest has an invalid {}", field);
}

bool knownRoute(const EvtContext &context) {
    return engine && engine->gameTitle() == GameTitle::MM8 && context.source == EVT_SOURCE_GLOBAL &&
        promotionQuestFamilyForEvent(context.eventId).has_value();
}

bool reachedRegisteredBody() {
    if (!pParty || pParty->pCharacters.gameTitle() != GameTitle::MM8)
        return true; // An invalid title/owner cannot safely enter this MM8 route's native reward prefix either.
    const auto &characters = pParty->pCharacters;
    for (size_t slot = 0; slot < 5; ++slot) {
        if (slot >= characters.size() && engine->config->gameplay.FixMM8EmptyEventTargets.value())
            continue;
        const size_t roster = slot < characters.size() ? characters.rosterIdAt(slot) : 0;
        if (roster >= characters.rosterSize() || characters.roster()[roster].mm8ClassForm)
            return true; // An invalid retained selection also cannot safely fall through to native rewards.
    }
    return false;
}

MM8NpcTopicEventResult refuseQuest() {
    engine->_statusBar->setEvent("This promotion quest is unavailable for the current party.");
    return {true, std::nullopt};
}

void validateInventory(const CharacterInventory &inventory, const MM8InventoryContext &definitions) {
    // Discarded representability target only. This is neither retained saved backing nor a publication fallback.
    MM8CharacterRecord seed;
    MM8CharacterRecord encoded;
    captureMM8Inventory(inventory, seed, definitions, &encoded);
}

void validateHeldItem(const Item &item, const MM8InventoryContext &definitions) {
    if (item.mm8RawRecord)
        (void)captureMM8WorldItem(item, definitions);
    else
        (void)captureMM8DefaultNullItem(item);
}

PromotionQuestSnapshot captureQuestSource(const MM8SessionResources &resources, PromotionQuestFamily family) {
    requireQuest(pParty && pParty->pCharacters.gameTitle() == GameTitle::MM8 && !pParty->pCharacters.empty() &&
                 pParty->pCharacters.size() <= 5 && pParty->pCharacters.rosterSize() >= 50 && pNPCStats &&
                 pNPCStats->pNPCData.size() == MM8NpcBacking::npcCount, "live party/native NPC owners");
    PromotionQuestSnapshot result;
    result.family = family;
    result.activeIndex = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
    const auto &profile = promotionQuestFamilyProfile(family, &engine->_globalEventMap);
    const auto promotionAward = static_cast<AwardId>(profile.promotionAward);
    const auto honoraryAward = static_cast<AwardId>(profile.honoraryAward);
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.occupiedRosterIds.push_back(pParty->pCharacters.rosterIdAt(slot));
    auto roster = result.occupiedRosterIds;
    if (std::ranges::find(roster, 0) == roster.end())
        roster.push_back(0);
    for (size_t index : roster) {
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(index);
        const auto &character = pParty->pCharacters.rosterAt(index);
        validateInventory(character.inventory, resources.inventory);
        result.recipients.push_back({index, binding.instanceId, characterClassIdentity(character), character.experience,
            {character._achievedAwardsBits[promotionAward], character._achievedAwardsBits[honoraryAward]}, character.inventory});
    }
    validateHeldItem(pParty->pPickedItem, resources.inventory);
    result.heldItem = pParty->pPickedItem;
    result.fixEmptyTargets = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    result.quest21 = profile.initialStoryPolicy == PromotionQuestInitialStoryPolicy::DRAGON_Q22_OVERRIDES_Q21 &&
        pParty->_questBits[static_cast<QuestBit>(21)];
    result.quest22 = profile.initialStoryPolicy != PromotionQuestInitialStoryPolicy::NONE && pParty->_questBits[static_cast<QuestBit>(22)];
    result.activeQuest = pParty->_questBits[static_cast<QuestBit>(profile.activeQuest)];
    result.visibleQuest = profile.visibleQuest && pParty->_questBits[static_cast<QuestBit>(profile.visibleQuest)];
    result.completionQuest = profile.completionQuest && pParty->_questBits[static_cast<QuestBit>(profile.completionQuest)];
    result.completionQuestHasText = profile.completionQuest && !pQuestTable[static_cast<QuestBit>(profile.completionQuest)].empty();
    result.secondaryCompletionQuest = profile.secondaryCompletionQuest && pParty->_questBits[static_cast<QuestBit>(profile.secondaryCompletionQuest)];
    result.secondaryCompletionQuestHasText = profile.secondaryCompletionQuest && !pQuestTable[static_cast<QuestBit>(profile.secondaryCompletionQuest)].empty();
    result.questBookFlashing = (profile.completionQuest || profile.secondaryCompletionQuest) && bFlashQuestBook;
    for (size_t index = 0; index < profile.observedTopicCount; ++index) {
        const auto &address = profile.observedTopics[index];
        const auto topic = promotionTopic(pNPCStats->pNPCData[address.nativeNpcId], address.topicSlot);
        requireQuest(topic <= INT_MAX, "native promoter topic word");
        result.npcTopics[index] = static_cast<int>(topic);
    }
    result.cauriRescueOrder = profile.cauriRescueOrder;
    result.cauriHouse = profile.cauriRescueOrder ? std::to_underlying(pNPCStats->pNPCData[55].house) : 0;
    result.promotionAwardHasText = !pAwards[promotionAward].pText.empty();
    result.honoraryAwardHasText = !pAwards[honoraryAward].pText.empty();
    return result;
}

bool sameBindings(const std::vector<MM8ForkCharacterBinding> &before) {
    const auto &live = pParty->pCharacters.mm8Bindings();
    if (live.size() != before.size() || pParty->pCharacters.rosterSize() != before.size())
        return false;
    for (size_t index = 0; index < before.size(); ++index)
        if (live[index].instanceId != before[index].instanceId || live[index].definitionId != before[index].definitionId ||
            live[index].definitionVersion != before[index].definitionVersion || live[index].rosterIndex != before[index].rosterIndex)
            return false;
    return true;
}

bool sameQuestSource(const PromotionQuestSnapshot &before) {
    if (!pNPCStats || pNPCStats->pNPCData.size() != MM8NpcBacking::npcCount)
        return false;
    const auto &profile = promotionQuestFamilyProfile(before.family, &engine->_globalEventMap);
    const auto promotionAward = static_cast<AwardId>(profile.promotionAward);
    const auto honoraryAward = static_cast<AwardId>(profile.honoraryAward);
    const auto &characters = pParty->pCharacters;
    if (before.activeIndex != (pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1) || characters.size() != before.occupiedRosterIds.size())
        return false;
    for (size_t slot = 0; slot < characters.size(); ++slot)
        if (characters.rosterIdAt(slot) != before.occupiedRosterIds[slot])
            return false;
    for (const auto &row : before.recipients) {
        if (row.rosterIndex >= characters.rosterSize())
            return false;
        const auto &live = characters.roster()[row.rosterIndex];
        if (characters.mm8BindingForRoster(row.rosterIndex).instanceId != row.instanceId ||
            characterClassIdentity(live) != row.identity || live.experience != row.experience ||
            live._achievedAwardsBits[promotionAward] != row.awards.promotion ||
            live._achievedAwardsBits[honoraryAward] != row.awards.honorary || !sameQuestInventorySource(live.inventory, row.inventory))
            return false;
    }
    for (size_t index = 0; index < profile.observedTopicCount; ++index) {
        const auto &address = profile.observedTopics[index];
        if (promotionTopic(pNPCStats->pNPCData[address.nativeNpcId], address.topicSlot) != before.npcTopics[index])
            return false;
    }
    return before.cauriRescueOrder == profile.cauriRescueOrder &&
        (!profile.cauriRescueOrder || std::to_underlying(pNPCStats->pNPCData[55].house) == before.cauriHouse) &&
        sameQuestItemSource(pParty->pPickedItem, before.heldItem) &&
        engine->config->gameplay.FixMM8EmptyEventTargets.value() == before.fixEmptyTargets &&
        (profile.initialStoryPolicy != PromotionQuestInitialStoryPolicy::DRAGON_Q22_OVERRIDES_Q21 ||
            pParty->_questBits[static_cast<QuestBit>(21)] == before.quest21) &&
        (profile.initialStoryPolicy == PromotionQuestInitialStoryPolicy::NONE ||
            pParty->_questBits[static_cast<QuestBit>(22)] == before.quest22) &&
        pParty->_questBits[static_cast<QuestBit>(profile.activeQuest)] == before.activeQuest &&
        (!profile.visibleQuest || pParty->_questBits[static_cast<QuestBit>(profile.visibleQuest)] == before.visibleQuest) &&
        (!profile.completionQuest ||
            (pParty->_questBits[static_cast<QuestBit>(profile.completionQuest)] == before.completionQuest &&
             (!pQuestTable[static_cast<QuestBit>(profile.completionQuest)].empty()) == before.completionQuestHasText &&
             bFlashQuestBook == before.questBookFlashing)) &&
        (!profile.secondaryCompletionQuest ||
            (pParty->_questBits[static_cast<QuestBit>(profile.secondaryCompletionQuest)] == before.secondaryCompletionQuest &&
             (!pQuestTable[static_cast<QuestBit>(profile.secondaryCompletionQuest)].empty()) == before.secondaryCompletionQuestHasText &&
             bFlashQuestBook == before.questBookFlashing)) &&
        pNPCStats->pNPCData.size() == MM8NpcBacking::npcCount &&
        (!pAwards[promotionAward].pText.empty()) == before.promotionAwardHasText &&
        (!pAwards[honoraryAward].pText.empty()) == before.honoraryAwardHasText;
}

PromotionQuestSnapshot terminalSource(const PromotionQuestStage &stage) {
    auto result = stage.before;
    const auto &profile = promotionQuestFamilyProfile(result.family, &engine->_globalEventMap);
    const auto applyQuestBit = [&](int bit, bool value) {
        requireQuest(bit > 0, "terminal quest bit identity");
        // Several projected roles can describe the same Party-owned bit. Keep every alias consistent.
        if (profile.activeQuest == bit)
            result.activeQuest = value;
        if (profile.visibleQuest == bit)
            result.visibleQuest = value;
        if (profile.completionQuest == bit)
            result.completionQuest = value;
        if (profile.secondaryCompletionQuest == bit)
            result.secondaryCompletionQuest = value;
        if (bit == 21 && profile.initialStoryPolicy == PromotionQuestInitialStoryPolicy::DRAGON_Q22_OVERRIDES_Q21)
            result.quest21 = value;
        if (bit == 22 && profile.initialStoryPolicy != PromotionQuestInitialStoryPolicy::NONE)
            result.quest22 = value;
    };
    requireQuest(!stage.activeQuest || !stage.completionQuest || profile.activeQuest != profile.completionQuest ||
                 *stage.activeQuest == *stage.completionQuest, "consistent terminal quest bit aliases");
    for (const auto &patch : stage.recipients) {
        auto row = std::ranges::find(result.recipients, patch.rosterIndex, &PromotionQuestRecipient::rosterIndex);
        requireQuest(row != result.recipients.end() && row->instanceId == patch.instanceId, "terminal recipient patch");
        if (patch.identity)
            row->identity = *patch.identity;
        if (patch.experience)
            row->experience = *patch.experience;
        if (patch.awards)
            row->awards = *patch.awards;
        if (patch.inventory)
            row->inventory = *patch.inventory;
    }
    if (stage.heldItem)
        result.heldItem = *stage.heldItem;
    if (stage.activeQuest)
        applyQuestBit(profile.activeQuest, *stage.activeQuest);
    if (stage.completionQuest)
        applyQuestBit(profile.completionQuest, *stage.completionQuest);
    if (stage.secondaryCompletionQuest)
        applyQuestBit(profile.secondaryCompletionQuest, *stage.secondaryCompletionQuest);
    if (stage.questBookFlashing)
        result.questBookFlashing = *stage.questBookFlashing;
    if (stage.npcTopics)
        result.npcTopics = *stage.npcTopics;
    if (stage.cauriHouse)
        result.cauriHouse = *stage.cauriHouse;
    return result;
}

struct PreparedIdentity {
    size_t roster;
    Class nativeShadow;
    std::optional<ClassFormRef> form;
};

struct PreparedTopicWrite {
    PromotionQuestTopicAddress address;
    unsigned int eventId;
};

std::vector<PreparedTopicWrite> prepareTopicWrites(const PromotionQuestStage &stage, const PromotionQuestFamilyProfile &profile) {
    std::vector<PreparedTopicWrite> result;
    if (!stage.npcTopics)
        return result;
    requireQuest(stage.scope.eventId == profile.initial.eventId, "initial-only topic publication");
    for (size_t index = 0; index < profile.initialTopicWriteCount; ++index) {
        const auto &write = profile.initialTopicWrites[index];
        const auto observed = std::span(profile.observedTopics).first(profile.observedTopicCount);
        const auto found = std::ranges::find(observed, write.address);
        requireQuest(found != observed.end(), "observed topic destination");
        const size_t position = found - observed.begin();
        requireQuest((*stage.npcTopics)[position] == write.eventId, "sealed terminal topic value");
        result.push_back({write.address, static_cast<unsigned int>(write.eventId)});
    }
    for (size_t index = 0; index < profile.observedTopicCount; ++index)
        requireQuest((*stage.npcTopics)[index] == stage.before.npcTopics[index] ||
            std::ranges::any_of(result, [&](const auto &write) { return write.address == profile.observedTopics[index]; }),
            "declared changed topic address");
    return result;
}

// Every throwing lookup, reset, allocation and source check is outside this write-only region.
void publishQuest(PromotionQuestStage &stage, const PromotionQuestFamilyProfile &profile, std::vector<PreparedIdentity> &identities,
                  std::span<const PreparedTopicWrite> topics, std::string &reply, std::string &emptyBranchless) noexcept {
    static_assert(std::is_nothrow_swappable_v<std::optional<ClassFormRef>>);
    static_assert(std::is_nothrow_swappable_v<CharacterInventory>);
    static_assert(std::is_nothrow_swappable_v<Item>);
    static_assert(std::is_nothrow_swappable_v<std::string>);
    const auto promotionAward = static_cast<AwardId>(profile.promotionAward);
    const auto honoraryAward = static_cast<AwardId>(profile.honoraryAward);
    static_assert(std::to_underlying(AWARD_FIRST) <= 19 && std::to_underlying(AWARD_LAST) >= 35);
    static_assert(std::to_underlying(QBIT_FIRST) <= 39 && std::to_underlying(QBIT_LAST) >= 430);
    for (auto &identity : identities) {
        auto &character = pParty->pCharacters.roster()[identity.roster];
        character.mm8ClassForm.swap(identity.form);
        character.classType = identity.nativeShadow;
    }
    for (auto &patch : stage.recipients) {
        auto &character = pParty->pCharacters.roster()[patch.rosterIndex];
        if (patch.experience)
            character.experience = *patch.experience;
        if (patch.awards) {
            character._achievedAwardsBits[promotionAward] = patch.awards->promotion;
            character._achievedAwardsBits[honoraryAward] = patch.awards->honorary;
        }
        if (patch.inventory)
            std::swap(character.inventory, *patch.inventory);
    }
    if (stage.cauriHouse)
        pNPCStats->pNPCData[55].house = static_cast<HouseId>(*stage.cauriHouse);
    if (stage.heldItem)
        std::swap(pParty->pPickedItem, *stage.heldItem);
    if (stage.activeQuest)
        pParty->_questBits[static_cast<QuestBit>(profile.activeQuest)] = *stage.activeQuest;
    if (stage.completionQuest)
        pParty->_questBits[static_cast<QuestBit>(profile.completionQuest)] = *stage.completionQuest;
    if (stage.secondaryCompletionQuest)
        pParty->_questBits[static_cast<QuestBit>(profile.secondaryCompletionQuest)] = *stage.secondaryCompletionQuest;
    if (stage.questBookFlashing)
        bFlashQuestBook = *stage.questBookFlashing;
    for (const auto &write : topics)
        promotionTopic(pNPCStats->pNPCData[write.address.nativeNpcId], write.address.topicSlot) = write.eventId;
    current_npc_text.swap(reply);
    branchless_dialogue_str.swap(emptyBranchless);
}

} // namespace

MM8NpcTopicEventResult tryPromotionQuest(const EvtContext &context, int startStep) {
    if (!knownRoute(context))
        return {};
    if (promotionInProgress)
        return refuseQuest();
    if (!reachedRegisteredBody())
        return {};
    promotionInProgress = true;
    ScopeGuard release([] { promotionInProgress = false; });
    try {
        requireQuest(startStep == 0 && isActiveMM8NpcTopicDispatch(context), "actual active initial NPC dispatch");
        requireQuest(pParty && pParty->pCharacters.gameTitle() == GameTitle::MM8 &&
                     engine->_mm8SessionResources && pMapTable && pNPCStats && pDialogueWindow &&
                     pDialogueWindow->eWindowType == WINDOW_DIALOGUE && !engine->_pendingTransition && !pGUIWindow_BranchlessDialogue,
                     "settled selected NPC conversation");
        const auto *party = pParty;
        const auto *selectedEngine = engine;
        const auto *selectedNpcs = pNPCStats;
        const auto *bundle = engine->_mm8SessionResources.get();
        const uint64_t resources = bundle->generation();
        const uint64_t session = mm8SessionBackingGeneration();
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        const auto bindingSource = pParty->pCharacters.mm8Bindings();
        const auto *catalog = bundle->promotionQuestBindings();
        const auto &view = bundle->view();
        requireQuest(catalog && view.classForms, "explicit selected quest and class definitions");
        const auto &provided = *context.mm8NpcTopic;
        const auto map = engine->_currentLoadedMapId;
        requireQuest(pMapTable->pInfos.indices().contains(map), "selected map index");
        const std::string rawMapName = pMapTable->pInfos[map].fileName;
        PromotionQuestScope scope{GameTitle::MM8, context.source, context.eventId, provided.nativeNpcId, provided.surface,
            provided.surfaceHouseId, provided.npcHouseId, provided.loadedMapId, provided.topicSlot, ascii::toLower(rawMapName)};
        const auto family = *promotionQuestFamilyForEvent(context.eventId);
        const auto &profile = promotionQuestFamilyProfile(family, &engine->_globalEventMap);
        const auto execution = mm8EventExecutionRevision();
        const auto source = captureQuestSource(view, family);
        auto stage = stagePromotionQuest(scope, *catalog, *view.classForms, engine->_globalEventMap, source);
        const auto terminal = terminalSource(stage);
        const auto topicWrites = prepareTopicWrites(stage, profile);
        requireQuest(!stage.cauriHouse || (profile.cauriRescueOrder && context.eventId == 25 &&
                     source.cauriHouse == 304 && *stage.cauriHouse == 0), "sealed Cauri relocation publication");
        for (const auto &row : terminal.recipients)
            validateInventory(row.inventory, view.inventory);
        validateHeldItem(terminal.heldItem, view.inventory);
        requireQuest(stage.replyTextId > 0 && std::cmp_less_equal(stage.replyTextId, pNPCTopics.size()), "selected reply text index");
        const auto replyIndex = static_cast<size_t>(stage.replyTextId - 1);
        const std::string selectedReply = pNPCTopics[replyIndex].pText;
        requireQuest(!selectedReply.empty(), "selected reply text resource");
        std::string reply = selectedReply;
        std::string emptyBranchless;
        const std::string originalReply = current_npc_text;
        const std::string originalBranchless = branchless_dialogue_str;
        std::vector<PreparedIdentity> identities;
        for (const auto &patch : stage.recipients)
            if (patch.identity) {
                const auto native = engineClass(patch.identity->nativeShadow);
                requireQuest(native.has_value(), "prepared target shadow");
                identities.push_back({patch.rosterIndex, *native, patch.identity->form});
            }
        std::vector<CharacterClassTransitionRequest> nativeLichRequests;
        for (const auto &patch : stage.recipients) {
            const auto before = std::ranges::find(stage.before.recipients, patch.rosterIndex, &PromotionQuestRecipient::rosterIndex);
            if (patch.identity && !before->identity.form && patch.identity->nativeShadow == 1) {
                requireQuest(family == PromotionQuestFamily::LICH && !patch.identity->form, "native Lich route target");
                nativeLichRequests.push_back({patch.instanceId, before->identity, *patch.identity});
            }
        }
        std::optional<CharacterClassTransaction> nativeLich;
        if (!nativeLichRequests.empty())
            nativeLich.emplace(prepareNativeCharacterClassSetAssignments(nativeLichRequests));
        int postEvent = context.eventId;
        for (const auto &write : topicWrites)
            if (write.address == PromotionQuestTopicAddress{provided.nativeNpcId, provided.topicSlot})
                postEvent = static_cast<int>(write.eventId);
        EvtContext post(EVT_SOURCE_GLOBAL, postEvent);
        post.mm8NpcTopic = provided;
        post.mm8NpcTopic->expectedEventId = post.eventId;
        if (stage.cauriHouse && provided.nativeNpcId == 55)
            post.mm8NpcTopic->npcHouseId = *stage.cauriHouse;
        MM8NpcTopicEventResult result{true, post}; // Value proof only: no private dispatch/continuation receipt is copied.

        auto sameOwner = [&] {
            return mm8EventExecutionRevision() == execution && engine == selectedEngine && engine && engine->gameTitle() == GameTitle::MM8 && pParty == party && pParty &&
                pNPCStats == selectedNpcs && pNPCStats && engine->_mm8SessionResources.get() == bundle &&
                engine->_mm8SessionResources->generation() == resources && mm8SessionBackingGeneration() == session &&
                engine->_currentLoadedMapId == map && pMapTable && pMapTable->pInfos[map].fileName == rawMapName &&
                pParty->pCharacters.gameTitle() == GameTitle::MM8 && sameBindings(bindingSource) &&
                active == (pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1) &&
                !engine->_pendingTransition && !pGUIWindow_BranchlessDialogue && pDialogueWindow &&
                pDialogueWindow->eWindowType == WINDOW_DIALOGUE;
        };
        // Signature comparison may allocate. Finish it before the final source checks and write-only commit.
        bool sealed = false;
        for (size_t slot = 0; slot < 5 && !sealed; ++slot) {
            if (slot >= source.occupiedRosterIds.size() && source.fixEmptyTargets)
                continue;
            const size_t roster = slot < source.occupiedRosterIds.size() ? source.occupiedRosterIds[slot] : 0;
            const auto row = std::ranges::find(source.recipients, roster, &PromotionQuestRecipient::rosterIndex);
            if (row != source.recipients.end() && row->identity.form) {
                (void)catalog->resolve(scope, engine->_globalEventMap, row->identity);
                sealed = true;
            }
        }
        requireQuest(sealed && sameOwner() && isActiveMM8NpcTopicDispatch(context) && sameQuestSource(stage.before) &&
                     current_npc_text == originalReply && branchless_dialogue_str == originalBranchless &&
                     pNPCTopics[replyIndex].pText == selectedReply, "unchanged complete quest source");
        // Native Set owns every Lich scalar. Its complete batch can refuse before any quest field changes.
        // On success the immediately following publication is callback-free, allocation-free and cannot fail.
        if (nativeLich && !nativeLich->commit())
            return refuseQuest();
        publishQuest(stage, profile, identities, topicWrites, reply, emptyBranchless);
        const auto sameNativeLich = [&] { return !nativeLich || nativeLich->committedStillCurrent(); };

        // Gameplay is complete. Existing compound helpers support observational/non-destructive observers only.
        // Window/epoch replacement stops the next entry; no saved Character pointer survives a callback.
        for (const auto &effect : stage.feedback) {
            try {
                if (!sameOwner() || !isCurrentMM8NpcTopicContext(post) || !sameQuestSource(terminal) || !sameNativeLich() ||
                    current_npc_text != selectedReply || !branchless_dialogue_str.empty())
                    break;
                if (effect.kind == PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR) {
                    if (mouse) {
                        mouse->SetCursorImage("MICON1");
                        mouse->pickedItemOffset = {};
                    }
                    continue; // Presentation only: never reset/take the held gameplay item again.
                }
                const auto roster = pParty->pCharacters.mm8RosterForInstance(effect.instanceId);
                if (!roster)
                    break;
                auto &character = pParty->pCharacters.rosterAt(*roster);
                switch (effect.kind) {
                case PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLASS_SET:
                    if (std::ranges::find(nativeLichRequests, effect.instanceId, &CharacterClassTransitionRequest::instanceId) != nativeLichRequests.end()) {
                        if (const auto slot = pParty->pCharacters.activeIndexForRoster(*roster)) {
                            GameUI_ReloadPlayerPortraits(*slot, character.uCurrentFace);
                            if (!sameOwner() || !isCurrentMM8NpcTopicContext(post) || !sameQuestSource(terminal) || !sameNativeLich() ||
                                current_npc_text != selectedReply || !branchless_dialogue_str.empty())
                                break;
                        }
                    }
                    pParty->pCharacters.rosterAt(*roster).PlayAwardSound_Anim();
                    break;
                case PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_EXPERIENCE:
                    character.PlayAwardSound_Anim97();
                    break;
                case PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD:
                    character.PlayAwardSound_Anim97_Face(SPEECH_AWARD_GOT);
                    break;
                case PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT:
                    character.playReaction(SPEECH_AWARD_GOT);
                    break;
                case PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD:
                    character.PlayAwardSound_Anim97_Face(SPEECH_QUEST_GOT);
                    break;
                default:
                    break;
                }
            } catch (...) {
                break; // Feedback failure cannot retry or partially apply already committed gameplay rewards.
            }
        }
        if (!sameOwner() || !isCurrentMM8NpcTopicContext(post) || !sameQuestSource(terminal) || !sameNativeLich() ||
            current_npc_text != selectedReply || !branchless_dialogue_str.empty())
            result.postContext.reset(); // A handled quest must not refresh an obsolete UI tail after its last effect.
        return result;
    } catch (const std::exception &error) {
        MM_WARNING("MM8 scoped promotion refused before publication: {}", error.what());
        return refuseQuest();
    } catch (...) {
        return refuseQuest();
    }
}

} // namespace mm8
