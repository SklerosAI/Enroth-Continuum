#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ChestBulkTestHelpers.h"
#include "MM8ClericPromotionTestHelpers.h"
#include "MM8DarkElfPromotionTestHelpers.h"
#include "MM8LichPromotionTestHelpers.h"
#include "MM8MinotaurPromotionTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"
#include "MM8TrollPromotionTestHelpers.h"
#include "MM8VampirePromotionTestHelpers.h"

#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "Io/KeyboardInputHandler.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

// CLASS-15: one created protagonist per legal starting family through paid training, its own authored native
// promotion route and a fresh-process Main Menu reload. Creation/voice expectations remain source-derived
// pending the independent native creation audit.
// Dragon (native14) has no player-creation form, so it belongs to neither matrix.

namespace family_progression {

enum class Route { NECROMANCER, CLERIC, KNIGHT, TROLL, MINOTAUR, DARK_ELF, VAMPIRE };

struct FamilyRoute {
    Route route;
    std::string_view name; // Exact MM8_FAMILY_PROGRESSION_FAMILY value.
    int created;           // Native starting class.
    int promoted;          // Native class after the initial authored route.
    AwardId award;
    AwardId honorary;
    uint64_t reward;       // Initial promotion XP, as asserted by each family's existing native controls.
};

// Native class, award and reward identities come from the existing family helpers and their native expectations.
inline constexpr std::array<FamilyRoute, 7> kRoutes = {{
    {Route::NECROMANCER, "necromancer", 0, 1, lich_test::promotedAward, lich_test::lichHonoraryAward, 35000},
    {Route::CLERIC, "cleric", 2, 3, cleric_test::promotedAward, cleric_test::clericHonoraryAward, 35000},
    {Route::KNIGHT, "knight", 4, 5, promotionAward, honoraryAward, 50000},
    {Route::TROLL, "troll", 6, 7, troll_test::promotedAward, troll_test::trollHonoraryAward, 35000},
    {Route::MINOTAUR, "minotaur", 8, 9, minotaur_test::promotedAward, minotaur_test::minotaurHonoraryAward, 35000},
    {Route::DARK_ELF, "darkelf", 10, 11, dark_elf_test::promotedAward, dark_elf_test::darkElfHonoraryAward, 35000},
    {Route::VAMPIRE, "vampire", 12, 13, vampire_test::promotedAward, vampire_test::vampireHonoraryAward, 35000},
}};

inline constexpr uint64_t kTrainingExperience = 1000; // GetExperienceRequiredForLevel(1), UIPopup.cpp.
inline constexpr int kPurse = 20000;
inline constexpr std::string_view kName = "ari";

const FamilyRoute &selectedRoute() {
    const char *value = std::getenv("MM8_FAMILY_PROGRESSION_FAMILY"); // The private runner pins one family per profile.
    const std::string_view name = value ? value : "";
    for (const auto &route : kRoutes)
        if (route.name == name)
            return route;
    throw Exception("MM8_FAMILY_PROGRESSION_FAMILY must name one legal starting family, got '{}'", name);
}

class Environment {
 public:
    explicit Environment(EngineController &game) : _game(game),
        _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()), _damage(engine->config->debug.NoDamage.value()) {
        game.goToMainMenu();
        if (!mm8::startupSessionProfile())
            throw Exception("Family progression requires a fresh disposable native profile");
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true); // Default-on correction for absent slots1..4.
        engine->config->debug.NoDamage.setValue(true); // Placement protection only, not travel/combat acceptance.
    }
    ~Environment() {
        _game.goToMainMenu();
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_fix);
        engine->config->debug.NoDamage.setValue(_damage);
    }

 private:
    EngineController &_game;
    bool _fix;
    bool _damage;
};

int firstFace(int nativeClass) {
    for (int face = 0; face < mm8::kStartingFaceCount; ++face)
        if (mm8::portraitRules().nativeClasses.at(face) == nativeClass)
            return face;
    return -1;
}

int nextSameSexVoice(int voice) {
    // Independent expectation of the current VoiceNext contract (MM8PartyCreation.cpp): wrap through the 24
    // starting voices, skipping the other sex. Native-reference confirmation remains a parent step.
    const auto &sexes = mm8::portraitRules().sexes;
    const Sex sex = sexes.at(voice);
    do {
        voice = (voice + 1) % mm8::kStartingFaceCount;
    } while (sexes.at(voice) != sex);
    return voice;
}

std::string heroState(const Character &hero, std::string_view instance, std::span<const ItemId> omitted = {}) {
    std::string value = fmt::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|", instance, hero.name,
        std::to_underlying(hero.classType), hero.mm8ClassForm.has_value(), hero.mm8Appearance.has_value(),
        std::to_underlying(hero.uSex), hero.uCurrentFace,
        hero.uVoiceID, hero.uPrevFace, hero.uPrevVoiceID, hero.uLevel, hero.experience, hero.uSkillPoints, hero.uBirthYear,
        hero.sAgeModifier, hero.health, hero.mana, hero.mm8SpellbookPage);
    for (Attribute stat : allStatAttributes())
        value += fmt::format("{}:{}:", hero._stats[stat], hero._statBonuses[stat]);
    for (Condition condition : allConditions())
        value += fmt::format("c{}:", hero.conditions.get(condition).ticks());
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        value += fmt::format("k{}:", hero.getSkillValue(*mm8::engineSkill(skill)).joined());
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native); spell && hero.knowsSpell(*spell))
            value += fmt::format("s{}:", native);
    for (const auto &route : kRoutes)
        value += fmt::format("a{}:{}:{}:", std::to_underlying(route.award), static_cast<bool>(hero._achievedAwardsBits[route.award]),
            static_cast<bool>(hero._achievedAwardsBits[route.honorary]));
    for (const auto &binding : mm8::resistanceStorageBindings())
        value += fmt::format("r{}:{}:", hero.*binding.base, hero.*binding.bonus);
    for (auto entry : hero.inventory.entries())
        if (std::ranges::find(omitted, entry->itemId) == omitted.end())
            value += chest_bulk::bytes(chest_bulk::raw(*entry));
    return value;
}

std::string partyHeroState(const Party &party) {
    return heroState(party.pCharacters.rosterAt(0), party.pCharacters.mm8BindingForRoster(0).instanceId);
}

int countCarried(ItemId id) {
    int count = pParty->pPickedItem.itemId == id;
    for (auto item : pParty->pCharacters.rosterAt(0).inventory.entries())
        count += item->itemId == id;
    return count;
}

void enterCreation(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(0).mm8ClassForm);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(0).mm8Appearance);
}

void chooseFaceAndVoice(EngineController &game, int face) {
    const auto &rules = mm8::portraitRules();
    const auto &hero = pParty->pCharacters.rosterAt(0);
    // Always press at least once so the native face change also resets the voice to that face.
    int presses = 0;
    do {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    } while (hero.uCurrentFace != face && ++presses < mm8::kStartingFaceCount);
    ASSERT_EQ(hero.uCurrentFace, face);
    ASSERT_EQ(hero.uVoiceID, face);
    ASSERT_EQ(hero.uSex, rules.sexes.at(face));
    ASSERT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{rules.nativeClasses.at(face), std::nullopt}));
    ASSERT_FALSE(hero.mm8Appearance);
    const auto stats = hero._stats;
    game.pressGuiButton("PartyCreation_VoiceNext");
    game.tick();
    ASSERT_EQ(hero.uVoiceID, nextSameSexVoice(face));
    ASSERT_EQ(hero.uCurrentFace, face);
    ASSERT_EQ(hero.uSex, rules.sexes.at(face));
    ASSERT_EQ(hero._stats, stats);
    ASSERT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{rules.nativeClasses.at(face), std::nullopt}));
}

void nameHero(EngineController &game) {
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    const size_t prefilled = keyboardInputHandler->GetTextInput().size();
    ASSERT_LE(prefilled, 31u);
    for (size_t index = 0; index < prefilled; ++index) {
        game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
        game.tick();
    }
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, kName);
}

void completeChoices(EngineController &game) {
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 40 && CharacterCreation_GetUnspentAttributePointCount(); ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    ASSERT_NE(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(3), SKILL_INVALID);
}

void finishCreation(EngineController &game) {
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen(); // Bounded: a refused OK fails here rather than waiting.
    game.tick(11); // Finish the authored starting-guard arrival, as the existing promotion fixtures do.
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");
}

void expectBareBody(const Character &hero, int face) {
    size_t worn = 0;
    for (auto entry : hero.inventory.equipment()) {
        (void) entry;
        ++worn;
    }
    EXPECT_EQ(worn, 0u); // Native completion places starting grants in the bag.
    const auto bare = makeMM8BarePaperdollLayers(face);
    ASSERT_EQ(bare.size(), 3u);
    const auto layers = makeMM8PaperdollLayers(hero, false);
    for (const auto &part : bare) {
        SCOPED_TRACE(part.appearancePose);
        const auto found = std::ranges::find(layers, part.appearancePose, &MM8PaperdollLayer::appearancePose);
        ASSERT_NE(found, layers.end());
        EXPECT_EQ(found->image, part.image);
        EXPECT_EQ(found->position, part.position);
    }
}

void createFamilyHero(EngineController &game, const FamilyRoute &route) {
    const int face = firstFace(route.created);
    ASSERT_GE(face, 0);
    ASSERT_NO_FATAL_FAILURE(enterCreation(game));
    ASSERT_NO_FATAL_FAILURE(chooseFaceAndVoice(game, face));
    ASSERT_NO_FATAL_FAILURE(nameHero(game));
    ASSERT_NO_FATAL_FAILURE(completeChoices(game));
    ASSERT_NO_FATAL_FAILURE(finishCreation(game));
    const auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{route.created, std::nullopt}));
    ASSERT_EQ(hero.uCurrentFace, face);
    ASSERT_EQ(hero.uVoiceID, nextSameSexVoice(face));
    ASSERT_EQ(hero.name, kName);
    ASSERT_EQ(hero.uLevel, 1);
    ASSERT_LT(hero.experience, kTrainingExperience);
    ASSERT_FALSE(hero._achievedAwardsBits[route.award]);
    ASSERT_FALSE(hero._achievedAwardsBits[route.honorary]);
}

int trainingQuote() {
    // Pay the displayed offer, rather than recomputing the implementation's price (training_profile::quote).
    const auto found = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    if (found == pDialogueWindow->vButtons.end())
        throw Exception("Family training has no visible offer");
    const std::string offer = (*found)->label;
    const auto end = offer.find_last_of("0123456789");
    const auto begin = end == std::string::npos ? std::string::npos : offer.find_last_not_of("0123456789", end);
    if (begin == std::string::npos)
        throw Exception("Family training offer has no delimited price");
    int result = 0;
    const auto parsed = std::from_chars(offer.data() + begin + 1, offer.data() + end + 1, result);
    if (parsed.ec != std::errc() || result <= 0)
        throw Exception("Family training has an invalid price");
    EXPECT_EQ(offer, localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD, pParty->pCharacters[0].uLevel + 1, result));
    return result;
}

void train(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    enterVenue(game, "out02.odm", static_cast<HouseId>(90)); // Accepted authored hall; placement fixture only.
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_MAIN);
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    const Character before = hero;
    const std::string instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
    const int price = trainingQuote();
    const auto gold = pParty->GetGold();
    ASSERT_GT(gold, price);
    const Time time = pParty->GetPlayingTime();
    const CivilTime civil = time.toCivilTime();
    // Existing native 05:00 dawn boundary plus one paid week, retaining sub-minute ticks (MM8TrainingProfile).
    const int minutes = (civil.hour < 5 ? 5 - civil.hour : 29 - civil.hour) * 60 - civil.minute;
    const Time expectedTime = time + Duration::fromMinutes(minutes + 4 * 60 + 7 * 24 * 60);
    auto state = tapes.custom([] { return partyHeroState(*pParty); });
    auto paidGold = tapes.gold();
    auto clock = tapes.time();
    test.startTaping();
    ScopeGuard stop([&] { if (test.isTaping()) test.stopTaping(); });
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2); // Consume the native queued Escape before another option can be sent.
    test.stopTaping();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(hero.uLevel, before.uLevel + 1);
    EXPECT_EQ(hero.uSkillPoints, before.uSkillPoints + (before.uLevel + 1) / 10 + 5);
    EXPECT_EQ(hero.experience, before.experience);
    EXPECT_EQ(pParty->GetGold(), gold - price);
    EXPECT_EQ(pParty->GetPlayingTime(), expectedTime);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(hero.mana, hero.GetMaxMana());
    Character expected = before;
    expected.uLevel = before.uLevel + 1;
    expected.uSkillPoints = before.uSkillPoints + (before.uLevel + 1) / 10 + 5;
    expected.health = expected.GetMaxHealth(); // Native refill to the new maximum, asserted above.
    expected.mana = expected.GetMaxMana();
    EXPECT_EQ(heroState(hero, instance), heroState(expected, instance));
    EXPECT_EQ(state, tape(heroState(before, instance), heroState(expected, instance)));
    EXPECT_EQ(paidGold, tape(gold, gold - price));
    EXPECT_EQ(clock, tape(time, expectedTime));
    game.goToGame();
}

// Declared route prerequisites mirror each family's existing native initial control for a party of one.
// The actual door/street/topic input, authored bootstrap topics and native event programs are never replaced.
void prepareRoute(EngineController &game, const FamilyRoute &route, std::vector<ItemId> *handedIn) {
    switch (route.route) {
    case Route::NECROMANCER:
        game.runGameRoutine([] {
            lich_test::giveItem(0);
            lich_test::giveItem(0, lich_test::jar);
        });
        ASSERT_NO_FATAL_FAILURE(lich_test::openInitial(game));
        *handedIn = {lich_test::questItem, lich_test::jar};
        return;
    case Route::CLERIC:
        game.runGameRoutine([] { cleric_test::giveItem(0); });
        ASSERT_NO_FATAL_FAILURE(cleric_test::openInitial(game));
        *handedIn = {cleric_test::questItem};
        return;
    case Route::KNIGHT:
        game.runGameRoutine([] {
            pParty->_questBits.set(activePromotionQuest);
            pParty->_questBits.set(visiblePromotionTopic);
            pParty->_questBits.reset(static_cast<QuestBit>(21)); // Keep the initial authored promoter placement.
            pParty->_questBits.reset(static_cast<QuestBit>(22));
            givePromotionItem();
        });
        ASSERT_NO_FATAL_FAILURE(enterAuthoredPromotionHouse(game));
        *handedIn = {promotionItem};
        return;
    case Route::TROLL:
        game.runGameRoutine([] { pParty->_questBits.set(troll_test::visibleQuest); }); // Q68 is not a native gate.
        ASSERT_NO_FATAL_FAILURE(troll_test::enterHouse(game));
        handedIn->clear();
        return;
    case Route::MINOTAUR:
        game.runGameRoutine([] {
            minotaur_test::giveItem(0);
            minotaur_test::giveItem(0, minotaur_test::secondQuestItem);
        });
        ASSERT_NO_FATAL_FAILURE(minotaur_test::openInitial(game)); // Includes its declared Q23 door-access fixture.
        *handedIn = {minotaur_test::questItem, minotaur_test::secondQuestItem};
        return;
    case Route::DARK_ELF:
        game.runGameRoutine([] {
            pParty->_questBits.set(dark_elf_test::activeQuest);
            pParty->_questBits.reset(dark_elf_test::completionQuest);
            pParty->_questBits.reset(dark_elf_test::rescueQuest);
        });
        ASSERT_NO_FATAL_FAILURE(dark_elf_test::rescue(game)); // Supplies the rescue item, then actual decoration input.
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_EQ(dark_elf_test::countItems(), 0);
        handedIn->clear();
        return;
    case Route::VAMPIRE:
        game.runGameRoutine([] { vampire_test::giveItem(0, vampire_test::secondQuestItem); });
        ASSERT_NO_FATAL_FAILURE(vampire_test::openInitial(game));
        game.runGameRoutine([] {
            // Declared held-source prerequisite after door input, which would otherwise stow the held item.
            // Retain every creation grant; the existing native Vampire profile uses this exact source boundary.
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            mm8::setItemIdIntoNull(&pParty->pPickedItem, vampire_test::questItem);
        });
        *handedIn = {vampire_test::questItem, vampire_test::secondQuestItem};
        return;
    }
    FAIL() << "Unknown family route";
}

void chooseRoute(EngineController &game, const FamilyRoute &route) {
    switch (route.route) {
    case Route::NECROMANCER: return lich_test::choose(game, lich_test::initialEvent);
    case Route::CLERIC: return cleric_test::choose(game, cleric_test::initialEvent);
    case Route::KNIGHT: return pressPromotionChoice(game, initialPromotionTopic);
    case Route::TROLL: return troll_test::choose(game, troll_test::initialEvent);
    case Route::MINOTAUR: return minotaur_test::choose(game, minotaur_test::initialEvent);
    case Route::DARK_ELF: return dark_elf_test::choose(game, dark_elf_test::initialEvent);
    case Route::VAMPIRE: return vampire_test::choose(game, vampire_test::initialEvent);
    }
    FAIL() << "Unknown family route";
}

void expectRouteState(const FamilyRoute &route) {
    const auto &npcs = pNPCStats->pNPCData;
    switch (route.route) {
    case Route::NECROMANCER:
        EXPECT_FALSE(pParty->_questBits[lich_test::activeQuest]);
        EXPECT_EQ(npcs[lich_test::initialNpc].dialogue_1_evt_id, 742u);
        return;
    case Route::CLERIC:
        EXPECT_FALSE(pParty->_questBits[cleric_test::activeQuest]);
        EXPECT_EQ(npcs[cleric_test::npcId].dialogue_3_evt_id, cleric_test::followupEvent);
        return;
    case Route::KNIGHT:
        EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
        EXPECT_EQ(npcs[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
        return;
    case Route::TROLL:
        EXPECT_FALSE(pParty->_questBits[troll_test::activeQuest]);
        EXPECT_TRUE(pParty->_questBits[troll_test::visibleQuest]);
        EXPECT_FALSE(pParty->_questBits[troll_test::recruitQuest]);
        EXPECT_EQ(npcs[troll_test::initialNpc].dialogue_2_evt_id, troll_test::postEvent);
        EXPECT_EQ(npcs[troll_test::followupNpc].dialogue_1_evt_id, troll_test::followupEvent);
        return;
    case Route::MINOTAUR:
        EXPECT_TRUE(pParty->_questBits[minotaur_test::completedQuest]);
        EXPECT_FALSE(pParty->_questBits[minotaur_test::activeQuest]);
        EXPECT_EQ(npcs[minotaur_test::npcId].dialogue_1_evt_id, minotaur_test::followupEvent);
        return;
    case Route::DARK_ELF:
        EXPECT_FALSE(pParty->_questBits[dark_elf_test::activeQuest]);
        EXPECT_TRUE(pParty->_questBits[dark_elf_test::completionQuest]);
        EXPECT_TRUE(pParty->_questBits[dark_elf_test::rescueQuest]);
        EXPECT_EQ(npcs[dark_elf_test::initialNpc].dialogue_2_evt_id, dark_elf_test::postEvent);
        EXPECT_EQ(npcs[dark_elf_test::followupNpc].dialogue_3_evt_id, dark_elf_test::followupEvent);
        return;
    case Route::VAMPIRE:
        EXPECT_FALSE(pParty->_questBits[vampire_test::activeQuest]);
        EXPECT_EQ(npcs[vampire_test::npcId].dialogue_2_evt_id, vampire_test::followupEvent);
        return;
    }
    FAIL() << "Unknown family route";
}

void applyNativeLich(Character *expected, const Character &before) {
    // Accepted CLASS-17 transformation contract, as expected by lich_test::expectSubject.
    const Sex sex = engine->_mm8SessionResources->view().portraits.sexes[before.uCurrentFace];
    expected->uSex = sex;
    expected->uPrevFace = before.uCurrentFace;
    expected->uPrevVoiceID = before.uVoiceID;
    expected->uCurrentFace = sex == SEX_FEMALE ? 27 : 26;
    expected->uVoiceID = expected->uCurrentFace;
    for (auto field : {&Character::sResFireBase, &Character::sResAirBase, &Character::sResWaterBase, &Character::sResEarthBase})
        expected->*field = std::bit_cast<int16_t>(std::max<uint16_t>(20, std::bit_cast<uint16_t>(before.*field)));
    expected->sResMindBase = expected->sResBodyBase = mm8::resistanceStorage(65000);
}

void promote(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const FamilyRoute &route) {
    std::vector<ItemId> handedIn;
    ASSERT_NO_FATAL_FAILURE(prepareRoute(game, route, &handedIn));
    for (ItemId id : handedIn)
        ASSERT_EQ(countCarried(id), 1);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    const Character before = hero;
    const std::string instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
    const auto gold = pParty->GetGold();
    const Time time = pParty->GetPlayingTime();
    auto state = tapes.custom([handedIn] {
        return heroState(pParty->pCharacters.rosterAt(0), pParty->pCharacters.mm8BindingForRoster(0).instanceId, handedIn);
    });
    auto carried = tapes.custom([handedIn] {
        std::vector<int> result;
        for (ItemId id : handedIn)
            result.push_back(countCarried(id));
        return result;
    });
    auto conservedGold = tapes.gold();
    auto clock = tapes.time();
    test.startTaping();
    ScopeGuard stop([&] { if (test.isTaping()) test.stopTaping(); });
    game.tick();
    ASSERT_NO_FATAL_FAILURE(chooseRoute(game, route));
    test.stopTaping();
    for (ItemId id : handedIn)
        EXPECT_EQ(countCarried(id), 0);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pParty->pCharacters.size(), 1u);
    Character expected = before;
    expected.classType = *mm8::engineClass(route.promoted);
    expected.experience += route.reward;
    expected._achievedAwardsBits.set(route.award);
    if (route.route == Route::NECROMANCER)
        applyNativeLich(&expected, before);
    EXPECT_EQ(heroState(hero, instance, handedIn), heroState(expected, instance, handedIn));
    EXPECT_EQ(state, tape(heroState(before, instance, handedIn), heroState(expected, instance, handedIn)));
    if (handedIn.empty())
        EXPECT_EQ(carried, tape(std::vector<int>()));
    else
        EXPECT_EQ(carried, tape(std::vector<int>(handedIn.size(), 1), std::vector<int>(handedIn.size(), 0)));
    EXPECT_EQ(conservedGold, tape(gold));
    EXPECT_EQ(clock, tape(time));
    ASSERT_NO_FATAL_FAILURE(expectRouteState(route));
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void expectRetained(const Party &party, const FamilyRoute &route, int level) {
    ASSERT_EQ(party.pCharacters.size(), 1u);
    ASSERT_EQ(party.pCharacters.rosterIdAt(0), 0u);
    EXPECT_EQ(party.pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");
    const auto &hero = party.pCharacters.rosterAt(0);
    EXPECT_EQ(hero.name, kName);
    EXPECT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{route.promoted, std::nullopt}));
    EXPECT_FALSE(hero.mm8Appearance);
    EXPECT_EQ(hero.uLevel, level);
    EXPECT_EQ(hero.experience, kTrainingExperience + route.reward);
    EXPECT_TRUE(hero._achievedAwardsBits[route.award]);
    EXPECT_FALSE(hero._achievedAwardsBits[route.honorary]);
    const int created = firstFace(route.created);
    const int voice = nextSameSexVoice(created);
    if (route.route == Route::NECROMANCER) {
        const Sex sex = engine->_mm8SessionResources->view().portraits.sexes[created];
        const int lich = sex == SEX_FEMALE ? 27 : 26;
        EXPECT_EQ(hero.uCurrentFace, lich);
        EXPECT_EQ(hero.uVoiceID, lich);
        EXPECT_EQ(hero.uPrevFace, created);
        EXPECT_EQ(hero.uPrevVoiceID, voice);
    } else {
        EXPECT_EQ(hero.uCurrentFace, created);
        EXPECT_EQ(hero.uVoiceID, voice);
    }
}

} // namespace family_progression

GAME_TEST(MM8FamilyProgressionProfile, DISABLED_WriteProfile) {
    // Created -> paid training -> authored native promotion -> ordinary save, for one family per profile.
    const auto &route = family_progression::selectedRoute(); // Refuse an unknown family before any game work.
    family_progression::Environment environment(game);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("family", std::string(route.name));
    ASSERT_NO_FATAL_FAILURE(family_progression::createFamilyHero(game, route));
    game.runGameRoutine([] {
        // Declared progression/purse fixture: the minimum level-2 experience and a training purse. No class,
        // level, skill, award or promotion state is supplied.
        pParty->pCharacters.rosterAt(0).experience = family_progression::kTrainingExperience;
        pParty->SetGold(family_progression::kPurse, true);
    });
    ASSERT_NO_FATAL_FAILURE(family_progression::train(game, test, tapes));
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).uLevel, 2);
    ASSERT_NO_FATAL_FAILURE(family_progression::promote(game, test, tapes, route));
    ASSERT_NO_FATAL_FAILURE(family_progression::expectRetained(*pParty, route, 2));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = chest_bulk::saved("save000.mm8");
    ASSERT_TRUE(saved);
    EXPECT_EQ(family_progression::partyHeroState(saved->party()), family_progression::partyHeroState(*pParty));
    ASSERT_NO_FATAL_FAILURE(family_progression::expectRetained(saved->party(), route, 2));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FamilyProgressionProfile, DISABLED_VerifyRetainedProfile) {
    // Fresh process: ordinary Main Menu load, exact retained owner, then live training from earned quest XP only.
    const auto &route = family_progression::selectedRoute();
    family_progression::Environment environment(game);
    const auto saved = chest_bulk::saved("save000.mm8");
    ASSERT_TRUE(saved);
    ASSERT_NO_FATAL_FAILURE(family_progression::expectRetained(saved->party(), route, 2));
    const auto files = chest_bulk::files();
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(family_progression::partyHeroState(*pParty), family_progression::partyHeroState(saved->party()));
    ASSERT_NO_FATAL_FAILURE(family_progression::expectRetained(*pParty, route, 2));
    ASSERT_NO_FATAL_FAILURE(family_progression::train(game, test, tapes)); // No XP or gold fixture after load.
    ASSERT_NO_FATAL_FAILURE(family_progression::expectRetained(*pParty, route, 3));
    game.goToGame();
    chest_bulk::expectFiles(files); // Read-only continuation: retained files are unchanged.
}
