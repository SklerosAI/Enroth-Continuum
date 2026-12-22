#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "MM8ClassPackTestHelpers.h"
#include "MM8DragoonTestHelpers.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"

namespace dragoon_profile {
inline constexpr std::string_view definitionId = "test.dragoon:generic";
inline constexpr std::string_view instanceId = "test.dragoon:instance";
inline constexpr std::string_view recruitName = "Profile Dragoon";

/** External disposable profile only. Call before startup with its actual native Knight face and native voice.
 * No new story NPC, hiring cost or quest policy is proposed by this explicitly generic test definition. */
inline std::string recruitManifest(int face, int voice) {
    return fmt::format(R"({{"version":1,"game":"mm8","definitions":[{{
        "id":"test.dragoon:generic","version":1,"name":"Profile Dragoon","nativeClass":4,
        "classForm":{{"id":"enroth:dragoon","version":1}},"portrait":{},"voice":{},"equipment":"none",
        "stats":[13,2,13,13,13,13,13],
        "skills":[{{"skill":4,"level":1,"mastery":1}},{{"skill":13,"level":1,"mastery":1}},{{"skill":14,"level":1,"mastery":1}}]
        }}],"instances":[{{"id":"test.dragoon:instance","definition":"test.dragoon:generic","version":1}}]}})", face, voice);
}

inline std::unique_ptr<MM8StagedSession> saved(std::string_view slot) {
    return std::make_unique<MM8StagedSession>(ufs->read(fmt::format("saves/{}", slot)), engine->_mm8SessionResources->view());
}

inline void expectProvider() {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_TRUE(ufs->exists(mm8::customRecruitManifestPath));
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_NE(resources.classForms, nullptr);
    EXPECT_EQ(resources.classForms->resolve(4, mm8::dragoonClass(false).form).identity, mm8::dragoonClass(false));
    EXPECT_EQ(resources.classForms->resolve(5, mm8::dragoonClass(true).form).identity, mm8::dragoonClass(true));
    ASSERT_NE(resources.customRecruits, nullptr);
    const auto definition = resources.customRecruits->findDefinition(definitionId);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->classForm, mm8::dragoonClass(false).form);
    EXPECT_EQ(definition->identity.definitionVersion, 1u);
    EXPECT_EQ(definition->name, recruitName);
    EXPECT_EQ(definition->hireCost, 0); // Omitted default; no named recruitment economy is invented by this fixture.
    EXPECT_FALSE(definition->requiredQuestBit);
    EXPECT_EQ(resources.customRecruits->instances().size(), 2u); // The fixture and the built-in Valkyrie.
    EXPECT_EQ(resources.portraits.nativeClasses.at(definition->portrait) / 2, 2); // Native Knight appearance.
    ASSERT_NE(engine->_mm8SessionResources->promotionQuestBindings(), nullptr);
}

inline MM8ItemRecord itemBytes(const Item &item) {
    auto result = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
    // The saved native body-slot byte represents the independently checked inventory slot below, not opaque data.
    result.setRawByte(MM8ItemByte::BODY_SLOT, 0);
    return result;
}

inline void expectBinding(const MM8ForkCharacterBinding &actual, const MM8ForkCharacterBinding &expected) {
    EXPECT_EQ(actual.instanceId, expected.instanceId);
    EXPECT_EQ(actual.definitionId, expected.definitionId);
    EXPECT_EQ(actual.definitionVersion, expected.definitionVersion);
    EXPECT_EQ(actual.rosterIndex, expected.rosterIndex);
}

inline void expectBody(const Character &actual, const Character &expected) {
    EXPECT_EQ(mm8::characterClassIdentity(actual), mm8::characterClassIdentity(expected));
    EXPECT_EQ(actual.name, expected.name);
    EXPECT_EQ(actual.uCurrentFace, expected.uCurrentFace);
    EXPECT_EQ(actual.uVoiceID, expected.uVoiceID);
    EXPECT_EQ(actual.uLevel, expected.uLevel);
    EXPECT_EQ(actual.health, expected.health);
    EXPECT_EQ(actual.mana, expected.mana);
    EXPECT_EQ(actual.experience, expected.experience);
    EXPECT_EQ(actual.uSkillPoints, expected.uSkillPoints);
    for (AwardId award : {static_cast<AwardId>(23), static_cast<AwardId>(24)})
        EXPECT_EQ(actual._achievedAwardsBits[award], expected._achievedAwardsBits[award]);
    for (Attribute stat : allStatAttributes()) {
        EXPECT_EQ(actual._stats[stat], expected._stats[stat]);
        EXPECT_EQ(actual._statBonuses[stat], expected._statBonuses[stat]);
    }
    for (int native = 0; native < mm8::kSkillCount; ++native)
        EXPECT_EQ(actual.getSkillValue(*mm8::engineSkill(native)), expected.getSkillValue(*mm8::engineSkill(native)));
    for (int native = 1; native <= 99; ++native)
        EXPECT_EQ(actual.knowsSpell(*mm8::engineSpell(native)), expected.knowsSpell(*mm8::engineSpell(native)));
    EXPECT_EQ(actual.inventory.size(), expected.inventory.size());
    for (auto entry : expected.inventory.entries()) {
        const auto current = actual.inventory.entry(entry.index());
        ASSERT_TRUE(current);
        EXPECT_EQ(current.zone(), entry.zone());
        EXPECT_EQ(current.geometry(), entry.geometry());
        EXPECT_EQ(current.slot(), entry.slot());
        EXPECT_EQ(itemBytes(*current), itemBytes(*entry));
    }
}

inline size_t recruitRoster(const Party &party) {
    const auto roster = party.pCharacters.mm8RosterForInstance(instanceId);
    if (!roster)
        throw Exception("Dragoon profile requires the exact retained generic fixture instance");
    return *roster;
}

inline void expectState(const Party &party, bool promoted) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    ASSERT_EQ(party.pCharacters.size(), 2u);
    EXPECT_EQ(party.pCharacters.rosterIdAt(0), 0u);
    const size_t roster = recruitRoster(party);
    EXPECT_EQ(roster, 51u); // Valkyrie's `enroth:` instance sorts first.
    EXPECT_EQ(party.pCharacters.rosterIdAt(1), roster);
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(roster));
    const auto &hero = party.pCharacters[0];
    const auto &recruit = party.pCharacters.rosterAt(roster);
    for (const Character *body : {&hero, &recruit}) {
        EXPECT_EQ(mm8::characterClassIdentity(*body), mm8::dragoonClass(promoted));
        EXPECT_EQ(body->_stats[ATTRIBUTE_INTELLIGENCE], 2);
        EXPECT_EQ(body->mana, 0); // Save/load and promotion must not fill a deliberately depleted pool.
        EXPECT_EQ(body->GetMaxMana(), 5); // Explicit low-Intellect level-one fixture exercises the maximum floor.
        for (Skill skill : {SKILL_SPEAR, SKILL_AIR, SKILL_WATER})
            EXPECT_EQ(body->getSkillValue(skill), CombinedSkillValue::novice());
        EXPECT_FALSE(body->getSkillValue(SKILL_FIRE));
        EXPECT_EQ(body->_achievedAwardsBits[static_cast<AwardId>(23)], promoted);
    }
    EXPECT_EQ(hero.getSkillValue(SKILL_PLATE), CombinedSkillValue::novice());
    const auto plate = hero.inventory.entry(ITEM_SLOT_ARMOUR);
    ASSERT_TRUE(plate);
    EXPECT_EQ(plate->skill(), SKILL_PLATE);
    EXPECT_TRUE(hero.knowsSpell(*mm8::engineSpell(dragoon_test::airSpellNumber)));
    EXPECT_TRUE(hero.knowsSpell(*mm8::engineSpell(dragoon_test::waterSpellNumber)));
    const auto spear = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(spear);
    EXPECT_EQ(spear->skill(), SKILL_SPEAR);
    ASSERT_TRUE(spear->mm8RawRecord);
    EXPECT_EQ(spear->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA6);
    EXPECT_EQ(recruit.name, recruitName);
}

inline void selectRecruit(EngineController &game) {
    pack_test::selectRetained(game, recruitName);
}

inline void enterInn(EngineController &game) {
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)); // Declared door placement; actual Inn input.
}

inline void firstHire(EngineController &game) {
    const size_t roster = recruitRoster(*pParty);
    auto &body = pParty->pCharacters.rosterAt(roster);
    EXPECT_EQ(mm8::characterClassIdentity(body), mm8::dragoonClass(false));
    EXPECT_EQ(body.GetMaxMana(), 5);
    EXPECT_EQ(body.mana, 5); // Omitted mana override must use the fresh-body maximum floor.
    const auto original = body;
    const auto binding = pParty->pCharacters.mm8BindingForRoster(roster);
    enterInn(game);
    selectRecruit(game);
    const int gold = pParty->GetGold();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), roster);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(roster));
    expectBinding(pParty->pCharacters.mm8BindingForRoster(roster), binding);
    expectBody(pParty->pCharacters[1], original);
    body.mana = 0; // Explicit depletion after the real hire; it must remain depleted through every later transition.
    game.goToGame();
}

inline void dismissRehire(EngineController &game) {
    const size_t roster = recruitRoster(*pParty);
    const auto original = pParty->pCharacters.rosterAt(roster);
    const auto binding = pParty->pCharacters.mm8BindingForRoster(roster);
    const int gold = pParty->GetGold();
    enterInn(game);
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
    expectBinding(pParty->pCharacters.mm8BindingForRoster(roster), binding);
    expectBody(pParty->pCharacters.rosterAt(roster), original);
    selectRecruit(game);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), roster);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(roster));
    expectBinding(pParty->pCharacters.mm8BindingForRoster(roster), binding);
    expectBody(pParty->pCharacters.rosterAt(roster), original);
    game.goToGame();
    pParty->setActiveCharacterIndex(0); // Restore the protagonist after the actual second-portrait dismiss input.
}

inline void expectRetained(const Party &actual, const Party &expected) {
    EXPECT_EQ(actual.pCharacters.rosterSize(), expected.pCharacters.rosterSize());
    EXPECT_EQ(actual.pCharacters.size(), expected.pCharacters.size());
    for (size_t index = 0; index < expected.pCharacters.size(); ++index)
        EXPECT_EQ(actual.pCharacters.rosterIdAt(index), expected.pCharacters.rosterIdAt(index));
    for (size_t roster : {size_t(0), recruitRoster(expected)}) {
        expectBinding(actual.pCharacters.mm8BindingForRoster(roster), expected.pCharacters.mm8BindingForRoster(roster));
        EXPECT_EQ(actual.pCharacters.mm8FirstHirePaid(roster), expected.pCharacters.mm8FirstHirePaid(roster));
        expectBody(actual.pCharacters.rosterAt(roster), expected.pCharacters.rosterAt(roster));
    }
}

inline void refuseFiles(const MM8SessionResources &resources) {
    const auto profile = mm8::startupSessionProfile();
    ASSERT_TRUE(profile);
    const auto generation = mm8SessionBackingGeneration();
    const auto roster = pParty->pCharacters;
    const auto time = pParty->GetPlayingTime();
    const auto clock = gameTimer->time();
    const auto paused = gameTimer->isPaused();
    const auto screen = current_screen_type;
    const auto gold = pParty->GetGold();
    for (std::string_view slot : {"save000.mm8", "quicksave0.mm8"}) {
        const auto bytes = Blob::copy(ufs->read(fmt::format("saves/{}", slot)));
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *profile, slot, resources), mm8::SessionCompatibilityError);
        EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, *profile, slot,
            std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), resources), mm8::SessionCompatibilityError);
        EXPECT_EQ(ufs->read(fmt::format("saves/{}", slot)).str(), bytes.str());
    }
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), roster.rosterSize());
    EXPECT_EQ(pParty->pCharacters.size(), roster.size());
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(gameTimer->time(), clock);
    EXPECT_EQ(gameTimer->isPaused(), paused);
    EXPECT_EQ(current_screen_type, screen);
    EXPECT_EQ(pParty->GetGold(), gold);
    for (size_t index = 0; index < roster.rosterSize(); ++index) {
        expectBinding(pParty->pCharacters.mm8BindingForRoster(index), roster.mm8BindingForRoster(index));
        expectBody(pParty->pCharacters.rosterAt(index), roster.rosterAt(index));
    }
}
} // namespace dragoon_profile
