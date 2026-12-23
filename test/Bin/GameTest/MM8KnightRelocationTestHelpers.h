#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8ScopedPromotionTestHelpers.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/Resources/EngineFileSystem.h"

namespace knight_relocation_test {

enum class Site { MAIN_ROOM, RELOCATED_COUNCIL, RETURNED_ROOM, SUBSTITUTE_ROOM };
inline constexpr std::array sites = {Site::MAIN_ROOM, Site::RELOCATED_COUNCIL, Site::RETURNED_ROOM};
inline constexpr std::array followupSites = {Site::MAIN_ROOM, Site::RELOCATED_COUNCIL, Site::RETURNED_ROOM, Site::SUBSTITUTE_ROOM};
inline constexpr int mainNpc = 19;
inline constexpr int relocatedNpc = 65;
inline constexpr int initialEvent = 58;
inline constexpr int followupEvent = 735;
inline constexpr QuestBit activeQuest = static_cast<QuestBit>(70);
inline constexpr QuestBit visibleQuest = static_cast<QuestBit>(73);
inline constexpr ItemId questItem = static_cast<ItemId>(539);
inline constexpr AwardId promotedAward = static_cast<AwardId>(23);
inline constexpr AwardId knightHonoraryAward = static_cast<AwardId>(24);
inline constexpr auto order = promotionRosterOrder; // Same five rows initialized by the shared native-subject helper.

struct SiteSpec {
    int npc;
    HouseId house;
    int map;
    std::string_view filename;
    int door;
    Vec3f incoming;
    int yaw;
};

inline SiteSpec siteSpec(Site site) {
    if (site == Site::RELOCATED_COUNCIL)
        return {relocatedNpc, static_cast<HouseId>(175), 20, "d09.blv", 171, Vec3f(-1752, 1402, 449), 0};
    return {site == Site::MAIN_ROOM ? mainNpc : site == Site::SUBSTITUTE_ROOM ? 64 : relocatedNpc,
        static_cast<HouseId>(179), 27, "d16.blv", 201, Vec3f(-1216, 1888, 1), 270};
}

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.knight:base", 3}}; }
inline mm8::ClassFormIdentity promoted() { return {5, mm8::ClassFormRef{"test.knight:promoted", 3}}; }
inline mm8::ClassFormIdentity honorary() { return {4, mm8::ClassFormRef{"test.knight:honorary", 3}}; }
inline mm8::ClassFormIdentity unbound() { return {4, mm8::ClassFormRef{"test.knight:unbound", 3}}; }

inline mm8::PromotionQuestScope scope(int event, Site site) {
    const auto selected = siteSpec(site);
    mm8::PromotionQuestScope result;
    result.eventId = event;
    result.nativeNpcId = selected.npc;
    result.surfaceHouseId = result.npcHouseId = std::to_underlying(selected.house);
    result.loadedMapId = selected.map;
    result.topicSlot = site == Site::SUBSTITUTE_ROOM ? 0 : 2;
    result.mapFilename = selected.filename;
    return result;
}

inline std::unique_ptr<MM8SessionResourceBundle> provider(bool originalOnly = false) {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Knight fixture requires selected immutable class resources");
    mm8::ClassFormDefinition source{base(), native.classForms->resolve(4).rules};
    source.rules.name = "Knight-route source";
    source.promotions.push_back({promoted()});
    mm8::ClassFormDefinition target{promoted(), native.classForms->resolve(5).rules};
    target.rules.name = "Knight-route promoted";
    target.rules.hpBase = target.rules.hpPerLevel = 1;
    target.rules.spBase = target.rules.spPerLevel = 0;
    target.rules.manaAttribute = mm8::ManaAttribute::None;
    mm8::ClassFormDefinition other{honorary(), native.classForms->resolve(4).rules};
    mm8::ClassFormDefinition unknown{unbound(), native.classForms->resolve(4).rules};
    const std::array forms = {source, target, other, unknown};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copyProfileNativeClasses(*native.classForms), forms);
    std::array<mm8::PromotionQuestBindingDefinition, 7> bindings;
    for (size_t index = 0; index < bindings.size(); ++index) {
        bindings[index].scope = index < sites.size() ? scope(initialEvent, sites[index]) :
            scope(followupEvent, followupSites[index - sites.size()]);
        bindings[index].participants = {
            {base(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE, promoted()},
            {promoted(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
            {honorary(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
        };
    }
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = native.customRecruits;
    inputs.classForms = &catalog;
    const std::array original = {bindings[0], bindings[3]};
    inputs.promotionQuestBindings = originalOnly ? std::span<const mm8::PromotionQuestBindingDefinition>(original) :
        std::span<const mm8::PromotionQuestBindingDefinition>(bindings);
    inputs.promotionQuestProgram = &engine->_globalEventMap;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

inline void setIdentity(size_t roster, const mm8::ClassFormIdentity &identity) {
    auto &body = pParty->pCharacters.rosterAt(roster);
    body.classType = *mm8::engineClass(identity.nativeShadow);
    body.mm8ClassForm = identity.form;
}

inline void loadSiteMap(EngineController &game, Site site) {
    const auto selected = siteSpec(site);
    game.goToGame();
    // Selected Out05.501 entrance for D16 and Out02.505 entrance for D09.
    game.teleportTo(static_cast<MapId>(selected.map), selected.incoming, selected.yaw);
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(selected.filename));
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_NE(pIndoor->GetSector(pParty->pos), 0);
}

inline void moveToCouncil(EngineController &game) {
    loadSiteMap(game, Site::MAIN_ROOM);
    pParty->_questBits.set(static_cast<QuestBit>(21)); // Explicit native alliance prerequisite, not acquired-story proof.
    pParty->_questBits.reset(static_cast<QuestBit>(57)); // Original D09door171 access requirement.
    loadSiteMap(game, Site::RELOCATED_COUNCIL); // Actual D16departure invokes original OnMapLeave10.
    EXPECT_EQ(pNPCStats->pNPCData[mainNpc].house, static_cast<HouseId>(0));
    ASSERT_EQ(pNPCStats->pNPCData[relocatedNpc].house, static_cast<HouseId>(175));
    ASSERT_EQ(pNPCStats->pNPCData[64].house, static_cast<HouseId>(179));
}

inline void moveToOriginalRoom(EngineController &game, const std::function<void()> &certificateReady = {}) {
    game.goToGame();
    ASSERT_NE(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    pParty->_questBits.set(static_cast<QuestBit>(21));
    pParty->_questBits.reset(static_cast<QuestBit>(22));
    pParty->_questBits.set(static_cast<QuestBit>(56));
    pParty->_questBits.reset(static_cast<QuestBit>(228)); // Explicit story prerequisites; no NPC/source edits.
    std::vector<std::pair<size_t, uint64_t>> experience;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        experience.emplace_back(pParty->pCharacters.rosterIdAt(slot), pParty->pCharacters[slot].experience);
    // Selected D09exit501 placement. Actual Out02OnMapReload3 owns the complete story and its cinematic.
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(12894, -12153, 257), 270);
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
    for (int frame = 0; frame < 10 && !ufs->exists("MM8_Win.Pcx"); ++frame)
        game.tick(); // The ending movie plays first, then the certificate is drawn and saved.
    ASSERT_TRUE(ufs->exists("MM8_Win.Pcx"));
    ASSERT_FALSE(ufs->exists("MM7_Win.Pcx"));
    if (certificateReady)
        certificateReady();
    // Native certificate blocks for five seconds, then returns to the interrupted EVT before its farewell.
    for (const auto &[roster, before] : experience)
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, before);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
    for (const auto &[roster, before] : experience)
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, before);
    game.tick(50);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW); // Separate farewell after the story tail.
    for (const auto &[roster, before] : experience)
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, before + 100000);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(228)]);
    EXPECT_EQ(pNPCStats->pNPCData[mainNpc].house, static_cast<HouseId>(0));
    ASSERT_EQ(pNPCStats->pNPCData[relocatedNpc].house, static_cast<HouseId>(179));
    for (const auto &[roster, before] : experience)
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, before + 100000); // Story reward, not Knight promotion XP.
}

inline void prepareSite(EngineController &game, Site site) {
    if (site == Site::MAIN_ROOM) {
        loadSiteMap(game, site);
        ASSERT_EQ(pNPCStats->pNPCData[mainNpc].house, static_cast<HouseId>(179));
        return;
    }
    moveToCouncil(game);
    if (site == Site::RETURNED_ROOM)
        moveToOriginalRoom(game);
    if (site == Site::SUBSTITUTE_ROOM)
        loadSiteMap(game, site);
}

inline void enterHouse(EngineController &game, Site site) {
    const auto selected = siteSpec(site);
    loadSiteMap(game, site);
    ASSERT_EQ(pNPCStats->pNPCData[selected.npc].house, selected.house);
    if (site == Site::RELOCATED_COUNCIL) {
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(57)]);
        ASSERT_EQ(engine->_localEventMap.instruction(selected.door, 28).opcode, EVENT_SpeakInHouse);
        ASSERT_EQ(engine->_localEventMap.instruction(selected.door, 28).data.house_id, selected.house);
    } else {
        ASSERT_EQ(engine->_localEventMap.instruction(selected.door, 0).opcode, EVENT_SpeakInHouse);
        ASSERT_EQ(engine->_localEventMap.instruction(selected.door, 0).data.house_id, selected.house);
    }
    bool entered = false;
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == selected.house;
    };
    for (size_t faceId = 0; faceId < pIndoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pIndoor->faces[faceId];
        if (face.eventId != selected.door || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 1);
            if (!pIndoor->GetSector(stand))
                continue;
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aimedPitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aimedPitch, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
                try {
                    game.pointMouseAtFace(faceId);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // A face can be occluded from one side. Try the next bounded real-input approach.
                }
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
            }
            if (entered)
                break;
        }
    }
    ASSERT_TRUE(entered) << "No clickable authored indoor face opened the native promotion house";
    ASSERT_EQ(pNPCStats->pNPCData[selected.npc].house, selected.house);
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[selected.npc], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[selected.npc]);
    ASSERT_EQ(window_SpeakInHouse->houseId(), selected.house);
}

inline std::string topicButton(Site site) {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [&](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(site == Site::SUBSTITUTE_ROOM ? DIALOGUE_SCRIPTED_LINE_1 : DIALOGUE_SCRIPTED_LINE_3);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

inline void choose(EngineController &game, Site site, int expectedEvent) {
    const auto selected = siteSpec(site);
    ASSERT_EQ(site == Site::SUBSTITUTE_ROOM ? pNPCStats->pNPCData[selected.npc].dialogue_1_evt_id :
        pNPCStats->pNPCData[selected.npc].dialogue_3_evt_id, expectedEvent);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[selected.npc], site == Site::SUBSTITUTE_ROOM ? 0 : 2);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, selected.npc);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, std::to_underlying(selected.house));
    EXPECT_EQ(context->mm8NpcTopic->npcHouseId, std::to_underlying(selected.house));
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, selected.map);
    EXPECT_EQ(context->mm8NpcTopic->topicSlot, site == Site::SUBSTITUTE_ROOM ? 0 : 2);
    EXPECT_EQ(context->mm8NpcTopic->expectedEventId, expectedEvent);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    const auto id = topicButton(site);
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[selected.npc]);
}

inline void initializeNative(std::span<const size_t> occupied = order) {
    initializePromotionSubjects(occupied); // Explicit native progression/occupancy fixtures, not quest acquisition.
    for (size_t slot = 0; slot < order.size(); ++slot) {
        auto &body = pParty->pCharacters.rosterAt(order[slot]);
        body.classType = slot % 2 == 0 ? CLASS_MM8_KNIGHT : CLASS_MM8_NECROMANCER;
        body._achievedAwardsBits.reset(promotedAward);
        body._achievedAwardsBits.reset(knightHonoraryAward);
    }
    pParty->_questBits.set(activeQuest);
    pParty->_questBits.set(visibleQuest);
}

inline void giveItem(size_t roster, ItemId id = questItem) {
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(roster).inventory, id));
}

inline int countItems(ItemId id = questItem) {
    int count = pParty->pPickedItem.itemId == id;
    for (const auto &body : pParty->pCharacters)
        for (const auto item : body.inventory.entries())
            count += item->itemId == id;
    return count;
}

struct Subject {
    Character body;
    mm8::ClassFormIdentity identity;
};

inline std::vector<Subject> subjects() {
    std::vector<Subject> result;
    for (const auto &body : pParty->pCharacters.roster())
        result.push_back({body, mm8::characterClassIdentity(body)});
    return result;
}

inline void expectSubject(size_t roster, const Subject &before, const mm8::ClassFormIdentity &identity,
                          uint64_t xp, bool promotion, bool honoraryResult) {
    SCOPED_TRACE(roster);
    const auto &body = pParty->pCharacters.rosterAt(roster);
    EXPECT_EQ(mm8::characterClassIdentity(body), identity);
    EXPECT_EQ(body.experience, before.body.experience + xp);
    EXPECT_EQ(body._achievedAwardsBits[promotedAward], promotion);
    EXPECT_EQ(body._achievedAwardsBits[knightHonoraryAward], honoraryResult);
    EXPECT_EQ(body.health, before.body.health);
    EXPECT_EQ(body.mana, before.body.mana);
    EXPECT_EQ(body.uBirthYear, before.body.uBirthYear);
    EXPECT_EQ(body.uSkillPoints, before.body.uSkillPoints);
    EXPECT_EQ(body.uCurrentFace, before.body.uCurrentFace);
    EXPECT_EQ(body.uVoiceID, before.body.uVoiceID);
    EXPECT_EQ(body.uPrevFace, before.body.uPrevFace);
    EXPECT_EQ(body.uPrevVoiceID, before.body.uPrevVoiceID);
    EXPECT_EQ(body._stats, before.body._stats);
    EXPECT_EQ(body._statBonuses, before.body._statBonuses);
    for (Condition condition : allConditions())
        EXPECT_EQ(body.conditions.get(condition), before.body.conditions.get(condition));
    for (const auto &binding : mm8::resistanceStorageBindings()) {
        EXPECT_EQ(body.*binding.base, before.body.*binding.base);
        EXPECT_EQ(body.*binding.bonus, before.body.*binding.bonus);
    }
    EXPECT_EQ(body.pActiveSkills, before.body.pActiveSkills);
    EXPECT_EQ(body.mm8ActiveSkills, before.body.mm8ActiveSkills);
    EXPECT_EQ(body.mm8KnownSpells, before.body.mm8KnownSpells);
}

} // namespace knight_relocation_test
