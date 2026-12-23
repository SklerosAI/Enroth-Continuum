#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Spells/Spells.h"

#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"

#include "Io/KeyboardActionMapping.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

#include "OffscreenCaptureForTest.h"

GAME_TEST(MM8NativePromotions, AuthoredInitialQuestHandlesOneThroughFiveOccupiedNativeMembers) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    for (size_t count = 1; count <= promotionRosterOrder.size(); ++count) {
        SCOPED_TRACE(count);
        createNativePromotionHero(game); // Fresh native world for each authored NPC, not a reused NPC/geometry cache.
        game.runGameRoutine([&] {
            initializePromotionSubjects(std::span(promotionRosterOrder).first(count));
            givePromotionItem();
        });
        enterAuthoredPromotionHouse(game);
        ASSERT_EQ(countPromotionItems(), 1);
        const auto before = snapshotPromotionSubjects();
        const auto time = pParty->GetPlayingTime();
        const auto gold = pParty->GetGold();
        pressPromotionChoice(game, initialPromotionTopic);
        assertInitialPromotionResult(before);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(pParty->GetGold(), gold);
        ASSERT_EQ(pParty->pCharacters.size(), count);
        for (size_t slot = 0; slot < count; ++slot)
            EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), promotionRosterOrder[slot]);
    }
}

GAME_TEST(MM8NativePromotions, AuthoredFollowupExcludesFirstSlotAndDoesNotRepeatExperienceOrConsumeAnotherItem) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    const auto initial = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    assertInitialPromotionResult(initial);
    game.goToGame();
    game.runGameRoutine([&] {
        // Later-progression fixture: two former honorary recipients now have native Knight identity. The authored
        // followup requires the new first member's award, but deliberately never promotes that first occupied slot.
        pParty->pCharacters.rosterAt(12).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{12, 28, 0, 7, 49});
        pParty->setActiveCharacterIndex(0);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    ASSERT_EQ(countPromotionItems(), 1);
    const auto before = snapshotPromotionSubjects();
    const auto time = pParty->GetPlayingTime();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool targeted = slot && *slot > 0;
        const bool knight = targeted && before[roster].classType == CLASS_MM8_KNIGHT;
        assertPromotionSubject(roster, before[roster], knight ? CLASS_MM8_CHAMPION : before[roster].classType, 0,
            before[roster].promoted || knight, before[roster].honorary || (targeted && !knight));
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(12).classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).classType, CLASS_MM8_CHAMPION);
    EXPECT_EQ(countPromotionItems(), 1);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    game.goToGame();
    enterAuthoredPromotionHouse(game);
    const auto repeated = snapshotPromotionSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < repeated.size(); ++roster)
        assertPromotionSubject(roster, repeated[roster], repeated[roster].classType, 0,
            repeated[roster].promoted, repeated[roster].honorary);
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8NativePromotions, HiddenOfferAndChangedHandInItemRefuseWithoutQuestRewards) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] {
        initializePromotionSubjects(std::span(promotionRosterOrder).first(2));
        pParty->_questBits.reset(visiblePromotionTopic);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    EXPECT_TRUE(promotionChoiceButton().empty());
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
    game.goToGame();
    pParty->_questBits.set(visiblePromotionTopic);
    enterAuthoredPromotionHouse(game);
    ASSERT_FALSE(promotionChoiceButton().empty());
    // The offer was drawn while the item existed. Remove it before the real topic input is dispatched; the native
    // item predicate must be re-read, without relying on a cached eligibility or claiming a custom quest transaction.
    game.runGameRoutine([&] {
        for (auto &character : pParty->pCharacters)
            if (auto item = character.inventory.find(promotionItem))
                character.inventory.take(item);
    });
    ASSERT_EQ(countPromotionItems(), 0);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], before[roster].classType, 0, before[roster].promoted, before[roster].honorary);
    EXPECT_TRUE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] { givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    assertInitialPromotionResult(before);
}

GAME_TEST(MM8NativePromotions, AuthoredFollowupRechecksFirstMemberAwardBeforeChangingLaterKnights) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] {
        pParty->pCharacters.rosterAt(promotionRosterOrder[0])._achievedAwardsBits.reset(promotionAward);
        pParty->pCharacters.rosterAt(promotionRosterOrder[0])._achievedAwardsBits.reset(honoraryAward);
        pParty->pCharacters.rosterAt(promotionRosterOrder[2]).classType = CLASS_MM8_KNIGHT;
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], before[roster].classType, 0, before[roster].promoted, before[roster].honorary);
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8NativePromotions, CompatibilityModeReproducesOriginalEmptySlotRosterZeroRewardsInThePort) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(false);
    createNativePromotionHero(game);
    game.runGameRoutine([&] {
        initializePromotionSubjects(std::array<size_t, 1>{0});
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    // GOG dispatcher byte research establishes this fallback. This test executes our port, not the original game.
    // The first block promotes storage0. Four absent fixed slots subsequently treat that same Champion as honorary.
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], roster == 0 ? CLASS_MM8_CHAMPION : before[roster].classType,
            roster == 0 ? 50000 + 4 * 35000 : 0, before[roster].promoted || roster == 0, before[roster].honorary || roster == 0);
    EXPECT_EQ(countPromotionItems(), 0);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}


namespace {

constexpr AwardId lichPromotionAward = static_cast<AwardId>(34);
constexpr AwardId lichHonoraryAward = static_cast<AwardId>(35);
constexpr QuestBit lichQuest = static_cast<QuestBit>(82);
constexpr ItemId lichJar = static_cast<ItemId>(628);
constexpr ItemId lichQuestItem = static_cast<ItemId>(611);

// Access/progression fixtures only. No event, NPC, map, portrait or class resource is replaced.
void initializeNativeLichSubjects() {
    initializePromotionSubjects(promotionRosterOrder);
    pParty->_questBits.set(lichQuest);
    pParty->SetGold(12345);
    for (size_t slot = 0; slot < promotionRosterOrder.size(); ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.classType = slot % 2 == 0 ? CLASS_MM8_NECROMANCER : CLASS_MM8_CLERIC;
        body.uCurrentFace = slot == 2 ? 1 : 0;
        body.uVoiceID = slot == 2 ? 0 : 1; // Gender disagreement exercises native face selection.
        body.uSex = slot == 2 ? SEX_FEMALE : SEX_MALE;
        body.uPrevFace = 4;
        body.uPrevVoiceID = 5;
        body.sResFireBase = 3;
        body.sResAirBase = 20;
        body.sResWaterBase = mm8::resistanceStorage(65535);
        body.sResEarthBase = mm8::resistanceStorage(32768);
        body.sResMindBase = 7;
        body.sResBodyBase = 8;
        body.sResFireBonus = 13;
        body.sResMindBonus = 17;
        body.sResBodyBonus = 18;
        body._achievedAwardsBits.reset(lichPromotionAward);
        body._achievedAwardsBits.reset(lichHonoraryAward);
        if (slot % 2 == 0)
            ASSERT_TRUE(mm8::addItemById(&body.inventory, lichJar));
        GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
    }
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.front().inventory, lichQuestItem));
}

void enterNativeLichHouse(EngineController &game, bool followup = false) {
    const HouseId house = static_cast<HouseId>(followup ? 360 : 355);
    const int npcId = followup ? 75 : 74;
    const int door = followup ? 23 : 13;
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(door));
    ASSERT_EQ(engine->_localEventMap.instruction(door, 0).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(door, 0).data.house_id, house);
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    bool entered = false;
    for (size_t faceId = 0; faceId < pOutdoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (face.eventId != door || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const auto center = face.boundingBox.center();
        const auto normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const auto delta = center.xy() - stand.xy();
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
                    // Bounded real-input fallback for an occluded face.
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
    ASSERT_TRUE(entered) << "No actual native outdoor face opened the Lich promotion house";
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npcId]);
}

void chooseNativeLichTopic(EngineController &game, int event, bool followup = false) {
    const int npcId = followup ? 75 : 74;
    const int slot = followup ? 2 : 0;
    auto &npc = pNPCStats->pNPCData[npcId];
    ASSERT_EQ(followup ? npc.dialogue_3_evt_id : npc.dialogue_1_evt_id, event);
    const auto context = makeMM8NpcTopicContext(npc, slot);
    ASSERT_TRUE(context);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, npcId);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, followup ? 360 : 355);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 6);
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [slot](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot;
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

int countNativeLichItem(ItemId id) {
    int count = pParty->pPickedItem.itemId == id;
    for (const auto &body : pParty->pCharacters)
        for (const auto item : body.inventory.entries())
            count += item->itemId == id;
    return count;
}

void openNativeInitialLichQuest(EngineController &game) {
    enterNativeLichHouse(game);
    // Original selected startup topic86 is the quest offer. It authors89; no direct NPC topic edit.
    chooseNativeLichTopic(game, 86);
    game.goToGame();
    enterNativeLichHouse(game);
    ASSERT_EQ(pNPCStats->pNPCData[74].dialogue_1_evt_id, 89u);
}

void expectLichAppearance(const Character &body, const Character &before, bool changed) {
    const int face = before.uCurrentFace == 1 ? 27 : 26;
    EXPECT_EQ(body.uCurrentFace, changed ? face : before.uCurrentFace);
    EXPECT_EQ(body.uVoiceID, changed ? face : before.uVoiceID);
    EXPECT_EQ(body.uPrevFace, changed ? before.uCurrentFace : before.uPrevFace);
    EXPECT_EQ(body.uPrevVoiceID, changed ? before.uVoiceID : before.uPrevVoiceID);
    EXPECT_EQ(body.sResFireBase, changed ? 20 : before.sResFireBase);
    EXPECT_EQ(body.sResAirBase, before.sResAirBase);
    EXPECT_EQ(body.sResWaterBase, before.sResWaterBase);
    EXPECT_EQ(body.sResEarthBase, before.sResEarthBase);
    EXPECT_EQ(mm8::resistanceWord(body.sResMindBase), changed ? 65000 : mm8::resistanceWord(before.sResMindBase));
    EXPECT_EQ(mm8::resistanceWord(body.sResBodyBase), changed ? 65000 : mm8::resistanceWord(before.sResBodyBase));
    EXPECT_EQ(body.sResFireBonus, before.sResFireBonus);
    EXPECT_EQ(body.sResMindBonus, before.sResMindBonus);
    EXPECT_EQ(body.sResBodyBonus, before.sResBodyBonus);
    EXPECT_EQ(body.health, before.health);
    EXPECT_EQ(body.mana, before.mana);
    EXPECT_EQ(body.uBirthYear, before.uBirthYear);
    EXPECT_EQ(body.uSkillPoints, before.uSkillPoints);
    EXPECT_EQ(body.mm8ActiveSkills, before.mm8ActiveSkills);
    EXPECT_EQ(body.mm8KnownSpells, before.mm8KnownSpells);
}

class NativeLichSoundObserver : public EngineCallObserver {
 public:
    explicit NativeLichSoundObserver(std::function<void()> first) : _previous(engine->callObserver), _first(std::move(first)) {
        engine->callObserver = this;
    }
    ~NativeLichSoundObserver() override { engine->callObserver = _previous; }
    int questSounds = 0;
 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PLAY_SOUND && type == typeid(SoundId) && *static_cast<const SoundId *>(data) == mm8::kEventRewardSound)
            if (++questSounds == 1)
                _first();
    }
    EngineCallObserver *_previous;
    std::function<void()> _first;
};

} // namespace

GAME_TEST(MM8NativePromotions, AuthoredLichInitialTransformsEligibleFirstThirdAndFifthWithoutHealing) {
    createNativePromotionHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    const bool fix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(noDamage);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(fix);
    });
    engine->config->debug.NoDamage.setValue(true); // Late-map access fixture, not a combat/travel claim.
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    game.runGameRoutine(initializeNativeLichSubjects);
    openNativeInitialLichQuest(game);
    const auto before = pParty->pCharacters;
    const auto time = pParty->GetPlayingTime();
    const auto gold = pParty->GetGold();
    chooseNativeLichTopic(game, 89);
    for (size_t roster = 0; roster < before.rosterSize(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool changed = slot && *slot % 2 == 0;
        const auto &body = pParty->pCharacters.rosterAt(roster);
        SCOPED_TRACE(roster);
        EXPECT_EQ(body.classType, changed ? CLASS_MM8_LICH : before.rosterAt(roster).classType);
        EXPECT_EQ(body.experience, before.rosterAt(roster).experience + (slot ? (changed ? 35000 : 25000) : 0));
        EXPECT_EQ(body._achievedAwardsBits[lichPromotionAward], before.rosterAt(roster)._achievedAwardsBits[lichPromotionAward] || changed);
        EXPECT_EQ(body._achievedAwardsBits[lichHonoraryAward], before.rosterAt(roster)._achievedAwardsBits[lichHonoraryAward] || (slot && !changed));
        expectLichAppearance(body, before.rosterAt(roster), changed);
    }
    EXPECT_EQ(countNativeLichItem(lichJar), 0);
    EXPECT_EQ(countNativeLichItem(lichQuestItem), 0);
    EXPECT_FALSE(pParty->_questBits[lichQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[74].dialogue_1_evt_id, 742u);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pParty->GetGold(), gold);
}

GAME_TEST(MM8NativePromotions, AuthoredLichFollowupRequiresJarsAndExcludesFirstSlotWithoutExperience) {
    createNativePromotionHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true);
    game.runGameRoutine(initializeNativeLichSubjects);
    openNativeInitialLichQuest(game);
    chooseNativeLichTopic(game, 89);
    game.goToGame();
    game.runGameRoutine([&] {
        // Later-party progression fixture. Slot0 has the real initial award but followup deliberately excludes it.
        for (size_t slot = 0; slot < 5; ++slot) {
            auto &body = pParty->pCharacters[slot];
            body.classType = CLASS_MM8_NECROMANCER;
            body.uCurrentFace = slot % 2;
            body.uVoiceID = slot % 2 == 0 ? 1 : 0;
            body.uSex = slot % 2 == 0 ? SEX_MALE : SEX_FEMALE;
            GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
        }
    });
    enterNativeLichHouse(game, true);
    const auto blocked = pParty->pCharacters;
    chooseNativeLichTopic(game, 738, true); // No jars: original preflight must not write later recipients.
    for (size_t roster = 0; roster < blocked.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        EXPECT_EQ(body.classType, blocked.rosterAt(roster).classType);
        EXPECT_EQ(body.experience, blocked.rosterAt(roster).experience);
        expectLichAppearance(body, blocked.rosterAt(roster), false);
    }
    game.goToGame();
    game.runGameRoutine([&] {
        for (size_t slot = 1; slot < 5; ++slot)
            ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[slot].inventory, lichJar));
    });
    enterNativeLichHouse(game, true);
    const auto before = pParty->pCharacters;
    chooseNativeLichTopic(game, 738, true);
    for (size_t roster = 0; roster < before.rosterSize(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool changed = slot && *slot > 0;
        const auto &body = pParty->pCharacters.rosterAt(roster);
        EXPECT_EQ(body.classType, changed ? CLASS_MM8_LICH : before.rosterAt(roster).classType);
        EXPECT_EQ(body.experience, before.rosterAt(roster).experience);
        expectLichAppearance(body, before.rosterAt(roster), changed);
        if (changed)
            EXPECT_TRUE(body._achievedAwardsBits[lichPromotionAward]);
    }
    EXPECT_EQ(countNativeLichItem(lichJar), 0);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
}

GAME_TEST(MM8NativePromotions, SameOwnerNoEffectReentryAtLichClassFeedbackStopsRemainingOriginalQuestWrites) {
    createNativePromotionHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true);
    game.runGameRoutine(initializeNativeLichSubjects);
    openNativeInitialLichQuest(game);
    const auto before = pParty->pCharacters;
    // Synthetic observer callback only: dispatch an Exit-only LOCAL event and restore its program immediately.
    // The actual HOUSE/NPC/global89 program, party and selected resources are unchanged across this reentry.
    NativeLichSoundObserver observer([&] {
        EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_LICH);
        expectLichAppearance(pParty->pCharacters[0], before[0], true);
        const auto original = engine->_localEventMap;
        ScopeGuard restoreProgram([&] { engine->_localEventMap = original; });
        const std::string exitRecord = {char(5), char(0x09), char(0x07), char(0), char(std::to_underlying(EVENT_Exit)), char(0)};
        engine->_localEventMap = EvtProgram::load(Blob::fromString(exitRecord), GameTitle::MM8);
        runEvent(EvtContext(EVT_SOURCE_MAP, 1801));
    });
    chooseNativeLichTopic(game, 89);
    EXPECT_EQ(observer.questSounds, 1);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_LICH);
    EXPECT_EQ(pParty->pCharacters[0].experience, before[0].experience);
    EXPECT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[lichPromotionAward]);
    for (size_t slot = 1; slot < 5; ++slot) {
        EXPECT_EQ(pParty->pCharacters[slot].classType, before[slot].classType);
        EXPECT_EQ(pParty->pCharacters[slot].experience, before[slot].experience);
        expectLichAppearance(pParty->pCharacters[slot], before[slot], false);
    }
    EXPECT_EQ(countNativeLichItem(lichJar), 3);
    EXPECT_EQ(countNativeLichItem(lichQuestItem), 1);
    EXPECT_TRUE(pParty->_questBits[lichQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[74].dialogue_1_evt_id, 89u);
}

GAME_TEST(MM8NativePromotions, DISABLED_NativeLichPromotionCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createNativePromotionHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true);
    game.runGameRoutine(initializeNativeLichSubjects);
    openNativeInitialLichQuest(game);
    chooseNativeLichTopic(game, 89);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    ASSERT_EQ(pParty->pCharacters[2].classType, CLASS_MM8_LICH);
    ASSERT_EQ(pParty->pCharacters[2].uCurrentFace, 27);
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    auto quads = tapes.hudQuads();
    auto text = tapes.drawnTexts();
    test.startTaping();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.tick();
    test.stopTaping();
    const auto drawnQuads = quads.flatten();
    const std::string stem = ascii::toLower(mm8::portraitRules().stems.at(27));
    EXPECT_TRUE(std::ranges::any_of(drawnQuads, [&](const DrawnQuad &quad) {
        return quad.position == mm8HudPortraitPosition(2) && quad.texture.starts_with(stem);
    }));
    const auto drawnText = text.flatten();
    EXPECT_TRUE(std::ranges::any_of(drawnText, [&](const DrawnText &line) {
        return line.position == Pointi(16, 33) && line.text.find(localization->className(CLASS_MM8_LICH)) != std::string::npos;
    }));
    EXPECT_EQ(pParty->pCharacters[2].health, 19); // Actual Set did not refill the wounded fixture.
    EXPECT_EQ(pParty->pCharacters[2].uPrevFace, 1);
    EXPECT_EQ(pParty->pCharacters[2].uPrevVoiceID, 0);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}

static void expectNativeLichProfile() {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    for (size_t slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), promotionRosterOrder[slot]);
        const auto &body = pParty->pCharacters[slot];
        const bool lich = slot % 2 == 0;
        EXPECT_FALSE(body.mm8ClassForm);
        EXPECT_EQ(body.classType, lich ? CLASS_MM8_LICH : CLASS_MM8_CLERIC);
        EXPECT_EQ(body.uCurrentFace, lich ? (slot == 2 ? 27 : 26) : 0);
        EXPECT_EQ(body.uVoiceID, lich ? (slot == 2 ? 27 : 26) : 1);
        EXPECT_EQ(body.uPrevFace, lich ? (slot == 2 ? 1 : 0) : 4);
        EXPECT_EQ(body.uPrevVoiceID, lich ? (slot == 2 ? 0 : 1) : 5);
        EXPECT_EQ(body.health, 17 + slot);
        EXPECT_EQ(body.mana, lich ? 0 : 7);
        EXPECT_EQ(body.experience, 1000 + 100 * slot + (lich ? 35000 : 25000));
        EXPECT_EQ(body.sResFireBase, lich ? 20 : 3);
        EXPECT_EQ(body.sResAirBase, 20);
        EXPECT_EQ(mm8::resistanceWord(body.sResWaterBase), 65535);
        EXPECT_EQ(mm8::resistanceWord(body.sResEarthBase), 32768);
        EXPECT_EQ(mm8::resistanceWord(body.sResMindBase), lich ? 65000 : 7);
        EXPECT_EQ(mm8::resistanceWord(body.sResBodyBase), lich ? 65000 : 8);
        EXPECT_EQ(body.sResMindBonus, 17);
        EXPECT_EQ(body.sResBodyBonus, 18);
        EXPECT_EQ(body.uBirthYear, 1150);
        EXPECT_EQ(body.uSkillPoints, 37 + slot);
        EXPECT_EQ(body.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        EXPECT_TRUE(body.knowsSpell(*mm8::engineSpell(2)));
        EXPECT_EQ(body._achievedAwardsBits[lichPromotionAward], lich);
        EXPECT_EQ(body._achievedAwardsBits[lichHonoraryAward], !lich);
    }
    const auto &inactive = pParty->pCharacters.rosterAt(23);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(23));
    EXPECT_EQ(inactive.classType, CLASS_MM8_NECROMANCER);
    EXPECT_EQ(inactive.uCurrentFace, 1);
    EXPECT_EQ(inactive.uVoiceID, 0);
    EXPECT_EQ(inactive.uPrevFace, 6);
    EXPECT_EQ(inactive.uPrevVoiceID, 7);
    EXPECT_EQ(inactive.sResFireBase, 9);
    EXPECT_EQ(inactive.sResMindBase, 10);
    EXPECT_EQ(inactive.sResBodyBase, 11);
    EXPECT_EQ(countNativeLichItem(lichJar), 0);
    EXPECT_EQ(countNativeLichItem(lichQuestItem), 0);
    EXPECT_FALSE(pParty->_questBits[lichQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[74].dialogue_1_evt_id, 742u);
}

GAME_TEST(MM8NativePromotions, DISABLED_WriteLichProfile) {
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createNativePromotionHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true);
    game.runGameRoutine([&] {
        initializeNativeLichSubjects();
        auto &inactive = pParty->pCharacters.rosterAt(23); // Explicit inactive native witness; never an event recipient.
        inactive.classType = CLASS_MM8_NECROMANCER;
        inactive.uCurrentFace = 1;
        inactive.uVoiceID = 0;
        inactive.uSex = SEX_FEMALE;
        inactive.uPrevFace = 6;
        inactive.uPrevVoiceID = 7;
        inactive.sResFireBase = 9;
        inactive.sResMindBase = 10;
        inactive.sResBodyBase = 11;
    });
    openNativeInitialLichQuest(game);
    game.goToGame();
    saveClassProfile(game, true); // Real pretransformation Save0 becomes the overwrite's meaningful native backup.
    const std::string baseline(ufs->read("saves/save000.mm8").str());
    enterNativeLichHouse(game);
    chooseNativeLichTopic(game, 89);
    expectNativeLichProfile();
    game.goToGame();
    saveClassProfile(game, false); // This exact phase alone owns disposable-profile writes.
    expectNativeLichProfile();
    ASSERT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    EXPECT_EQ(std::string(ufs->read("saves/save000.mm8.bak").str()), baseline);
    EXPECT_NE(std::string(ufs->read("saves/save000.mm8").str()), baseline);
}

GAME_TEST(MM8NativePromotions, DISABLED_ReadLichProfile) {
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    ASSERT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Isolate fresh-load storage proof from late-map combat ticks.
    const std::string primary(ufs->read("saves/save000.mm8").str());
    const std::string backup(ufs->read("saves/save000.mm8.bak").str());
    loadClassProfile(game, "save000.mm8"); // Fresh process: no creation, identity setters, provider swaps or field repair.
    expectNativeLichProfile();
    const auto retained = retainMM8ImportedSessionBacking(*pParty);
    for (size_t slot : {size_t{0}, size_t{2}, size_t{4}}) {
        const auto record = retained.character(promotionRosterOrder[slot]);
        EXPECT_EQ(record.classType(), CLASS_MM8_LICH);
        EXPECT_EQ(record.face(), slot == 2 ? 27 : 26);
        EXPECT_EQ(record.voice(), slot == 2 ? 27 : 26);
        EXPECT_EQ(record.previousFace(), slot == 2 ? 1 : 0);
        EXPECT_EQ(record.previousVoice(), slot == 2 ? 0 : 1);
        const auto words = readMM8CharacterResistances(record);
        EXPECT_EQ(words.base[0], 20);
        EXPECT_EQ(words.base[2], 65535);
        EXPECT_EQ(words.base[3], 32768);
        EXPECT_EQ(words.base[7], 65000);
        EXPECT_EQ(words.base[8], 65000);
        EXPECT_EQ(words.bonus[7], 17);
        EXPECT_EQ(words.bonus[8], 18);
    }
    EXPECT_EQ(std::string(ufs->read("saves/save000.mm8").str()), primary);
    EXPECT_EQ(std::string(ufs->read("saves/save000.mm8.bak").str()), backup);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}
