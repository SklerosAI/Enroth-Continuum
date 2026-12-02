#pragma once

#include <array>
#include <memory>
#include <vector>

#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"
#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Utility/Memory/Blob.h"

// Explicit copied-provider fixtures, not production classes or quest acquisition. All positive journeys use the
// complete selected native global program and actual D16 door/NPC19/house179/topic-button input without rewriting it.
inline mm8::ClassFormIdentity scopedBase() { return {4, mm8::ClassFormRef{"test.quest:base", 3}}; }
inline mm8::ClassFormIdentity scopedPromoted() { return {5, mm8::ClassFormRef{"test.quest:promoted", 3}}; }
inline mm8::ClassFormIdentity scopedHonorary() { return {4, mm8::ClassFormRef{"test.quest:honorary", 3}}; }
inline mm8::ClassFormIdentity scopedUnbound() { return {4, mm8::ClassFormRef{"test.quest:unbound", 3}}; }

inline mm8::PromotionQuestScope nativePromotionScope(int event) {
    mm8::PromotionQuestScope scope;
    scope.eventId = event;
    scope.nativeNpcId = promotionNpc;
    scope.surfaceHouseId = std::to_underlying(promotionHouse);
    scope.npcHouseId = scope.surfaceHouseId;
    scope.loadedMapId = 27;
    scope.topicSlot = 2;
    scope.mapFilename = "d16.blv";
    return scope;
}

inline std::vector<mm8::ClassFormDefinition> scopedPromotionForms(const mm8::ClassFormCatalog &native) {
    mm8::ClassFormDefinition base{scopedBase(), native.resolve(4).rules};
    base.rules.name = "Synthetic quest source";
    base.promotions.push_back({scopedPromoted()});
    mm8::ClassFormDefinition promoted{scopedPromoted(), native.resolve(5).rules};
    promoted.rules.name = "Synthetic quest target";
    // Make an accidental class-change heal/default grant obvious while retaining the original wounded resources.
    promoted.rules.hpBase = 1;
    promoted.rules.hpPerLevel = 1;
    promoted.rules.spBase = 0;
    promoted.rules.spPerLevel = 0;
    promoted.rules.manaAttribute = mm8::ManaAttribute::None;
    mm8::ClassFormDefinition honorary{scopedHonorary(), native.resolve(4).rules};
    honorary.rules.name = "Synthetic explicit honorary";
    mm8::ClassFormDefinition unbound{scopedUnbound(), native.resolve(4).rules};
    unbound.rules.name = "Synthetic unbound source";
    return {base, promoted, honorary, unbound};
}

inline std::array<mm8::PromotionQuestBindingDefinition, 2> scopedPromotionBindings() {
    std::array<mm8::PromotionQuestBindingDefinition, 2> definitions;
    for (size_t index = 0; index < definitions.size(); ++index) {
        definitions[index].scope = nativePromotionScope(index == 0 ? initialPromotionTopic : recurringPromotionTopic);
        definitions[index].participants = {
            {scopedBase(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE, scopedPromoted()},
            {scopedPromoted(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
            {scopedHonorary(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
        };
    }
    return definitions;
}

// Copies the explicit test definitions into the bundle; never borrows a prepared catalog or enables a loader.
inline std::unique_ptr<MM8SessionResourceBundle> scopedPromotionProviderFromCatalog(
        const mm8::ClassFormCatalog *catalog, bool bindings) {
    const auto &native = engine->_mm8SessionResources->view();
    const auto definitions = scopedPromotionBindings();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = native.customRecruits;
    inputs.classForms = catalog;
    if (bindings) {
        inputs.promotionQuestBindings = definitions;
        inputs.promotionQuestProgram = &engine->_globalEventMap;
    }
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

inline std::unique_ptr<MM8SessionResourceBundle> scopedPromotionProvider(bool bindings = true) {
    const auto *native = engine->_mm8SessionResources->view().classForms;
    if (!native)
        throw Exception("Scoped promotion fixture requires selected native class rules");
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copyProfileNativeClasses(*native), scopedPromotionForms(*native));
    return scopedPromotionProviderFromCatalog(&catalog, bindings);
}
