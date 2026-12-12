#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "Engine/Graphics/Vis.h"
#include "GUI/UI/UIGame.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"

namespace chest_bulk {

inline void createCaster(EngineController &game) {
    // Ordinary native Necromancer creation, with no Fortune's Turn/debug switches or custom provider.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_NECROMANCER; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline MM8ItemRecord raw(const Item &item) {
    return captureMM8WorldItem(item, mm8::liveInventoryContext());
}

inline std::string bytes(const MM8ItemRecord &item) {
    return std::string(reinterpret_cast<const char *>(item.bytes().data()), item.bytes().size());
}

inline std::vector<std::string> pack(const Party &party, int recipient = 0) {
    std::vector<std::string> result;
    for (auto entry : party.pCharacters[recipient].inventory.entries())
        result.push_back(bytes(raw(*entry)));
    std::ranges::sort(result);
    return result;
}

inline std::map<int, std::string> inventory(const Party &party, int recipient = 0) {
    std::map<int, std::string> result;
    for (auto entry : party.pCharacters[recipient].inventory.entries()) {
        const auto rect = entry.geometry();
        result[entry.index()] = fmt::format("{}:{}:{}:{}:{}:{}:", std::to_underlying(entry.zone()),
            rect.x, rect.y, rect.w, rect.h, std::to_underlying(entry.slot())) + bytes(raw(*entry));
    }
    return result;
}

inline Chest_MM7 wire(int id) {
    Chest_MM7 result;
    captureMM8Chest(vChests[id], mm8::liveInventoryContext(), &result);
    return result;
}

inline std::string bytes(const Chest_MM7 &chest) {
    return std::string(reinterpret_cast<const char *>(&chest), sizeof(chest));
}

inline void erase(Chest_MM7 *chest, int record) {
    // Independent native removal receipt: erase precisely this anchor/footprint, and use native reset's two
    // retained bytes. Every other item, unused slot, dormant tail word and chest flag must remain unchanged.
    const int width = mm8::nativeChestSizes().at(chest->chestTypeId).w;
    const int count = width * mm8::nativeChestSizes().at(chest->chestTypeId).h;
    int anchor = -1;
    for (int cell = 0; cell < count; ++cell)
        if (chest->inventoryMatrix[cell] == record + 1)
            anchor = cell;
    for (int cell = 0; cell < count; ++cell)
        if (chest->inventoryMatrix[cell] == record + 1 || (anchor >= 0 && chest->inventoryMatrix[cell] == -(anchor + 1)))
            chest->inventoryMatrix[cell] = 0;
    auto item = std::bit_cast<MM8ItemRecord>(chest->items[record]);
    item.reset();
    chest->items[record] = std::bit_cast<Item_MM7>(item);
}

inline void takeAll(EngineController &game) {
    // OpenEnroth's existing Ctrl+Space convenience input, operating on native MM8 chest/items/gold.
    // This does not claim that the original executable had this hotkey.
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    game.pressKey(PlatformKey::KEY_CONTROL);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.releaseKey(PlatformKey::KEY_CONTROL);
    game.tick();
}

inline void close(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void openIsland(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    game.teleportTo(engine->_currentLoadedMapId, {-19512 + 300, 4872, 640}, 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 0);
}

inline void waitForActor(EngineController &game) {
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    const auto &hero = pParty->pCharacters[0];
    ASSERT_TRUE(hero.CanAct()) << fmt::format("HP={} unconscious={} asleep={} paralyzed={} petrified={} dead={} eradicated={}",
        hero.health, hero.conditions.has(CONDITION_UNCONSCIOUS), hero.conditions.has(CONDITION_SLEEP),
        hero.conditions.has(CONDITION_PARALYZED), hero.conditions.has(CONDITION_PETRIFIED),
        hero.conditions.has(CONDITION_DEAD), hero.conditions.has(CONDITION_ERADICATED));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick(2);
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
}

inline void travel(EngineController &game, std::string_view destination) {
    ASSERT_NO_FATAL_FAILURE(waitForActor(game));
    standAtEventFace(game, 501);
    pressSpace(game);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    const MapId target = pMapTable->GetMapInfo(destination);
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("Chest trip did not reach settled {}", destination);
}

inline void prepareTelekinesis() {
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.classType, CLASS_MM8_NECROMANCER);
    // Explicit level/learned-spell prerequisites, not a claim of earning experience or learning at a trainer.
    // Native Necromancers support Master Earth. Do not override selected-character trap handling.
    engine->config->debug.NoDamage.setValue(false);
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue()); // No random perception dodge in this trap fixture.
    hero.uLevel = 20;
    hero.experience = 200000;
    hero.setSkillValue(SKILL_EARTH, CombinedSkillValue(7, MASTERY_MASTER));
    hero.setSpellKnown(SPELL_EARTH_TELEKINESIS);
    hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.mana = hero.GetMaxMana();
    hero.health = hero.GetMaxHealth();
    ASSERT_GE(hero.mana, 40);
    // Declared healthy native recipient. Target confirmation starts caster recovery and selects the next ready
    // member before the native chest event. Solo inactive chest access is not established by this two-body native fixture.
    auto &recipient = pParty->pCharacters.rosterAt(7);
    recipient.conditions.resetAll();
    recipient.uLevel = 20;
    recipient.health = recipient.GetMaxHealth();
    recipient.timeToRecovery = 0_ticks;
    recipient.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE));
    recipient.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue());
    ASSERT_TRUE(recipient.CanAct());
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 7});
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
}

inline void castAtTempleChest(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(waitForActor(game));
    standAtEventFace(game, 85);
    game.castSpell(0, SPELL_EARTH_TELEKINESIS); // Actual book school/icon/confirmation, then native target picker.
    game.tick(); // Confirmation queues the targeted window for the next frame.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    bool picked = false;
    for (size_t index = 0; index < pIndoor->faces.size(); ++index) {
        if (pIndoor->faces[index].eventId != 85 || !pIndoor->faces[index].Clickable())
            continue;
        try {
            game.pointMouseAtFace(index);
            ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::face(index));
            picked = true;
            break;
        } catch (const Exception &) {
            // Another original face of the same chest may be occluded from the declared standing position.
        }
    }
    ASSERT_TRUE(picked);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), 7); // Native post-recovery disarm recipient.
}

inline void takeAllIntoPack(EngineController &game, int id) {
    ASSERT_EQ(chestWindow(), id);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    const int recipient = pParty->activeCharacterIndex();
    std::vector<std::vector<std::string>> before;
    for (int slot = 0; slot < pParty->pCharacters.size(); ++slot)
        before.push_back(pack(*pParty, slot));
    auto expectedPack = before.at(recipient);
    auto expectedChest = wire(id);
    uint32_t expectedGold = static_cast<uint32_t>(pParty->GetGold());
    auto capacity = pParty->pCharacters[recipient].inventory;
    int count = 0;
    for (auto entry : vChests[id].inventory.entries()) {
        ++count;
        if (entry->isGold()) {
            expectedGold += static_cast<uint32_t>(entry->goldAmount);
        } else {
            const auto position = capacity.findSpace(*entry);
            ASSERT_TRUE(position); // Explicit capacity preflight; the asserted transaction must fit entirely.
            capacity.add(*position, *entry);
            expectedPack.push_back(bytes(raw(*entry)));
        }
        erase(&expectedChest, entry.index());
    }
    ASSERT_GT(count, 0);
    std::ranges::sort(expectedPack);
    ASSERT_NO_FATAL_FAILURE(takeAll(game));
    EXPECT_EQ(pack(*pParty, recipient), expectedPack);
    EXPECT_EQ(static_cast<uint32_t>(pParty->GetGold()), expectedGold);
    EXPECT_EQ(bytes(wire(id)), bytes(expectedChest));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto after = bytes(wire(id));
    ASSERT_NO_FATAL_FAILURE(takeAll(game));
    EXPECT_EQ(bytes(wire(id)), after);
    EXPECT_EQ(pack(*pParty, recipient), expectedPack);
    EXPECT_EQ(static_cast<uint32_t>(pParty->GetGold()), expectedGold);
    for (int slot = 0; slot < pParty->pCharacters.size(); ++slot)
        if (slot != recipient)
            EXPECT_EQ(pack(*pParty, slot), before.at(slot));
}

inline std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    auto result = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name,
        engine->_mm8SessionResources->view());
    if (!result || result->fromBackup)
        throw Exception("Chest/training proof requires valid primary {} without backup fallback", name);
    return std::move(result->session);
}

inline void expectLoadedParty(const Party &expected) {
    ASSERT_EQ(pParty->pCharacters.size(), expected.pCharacters.size());
    for (int slot = 0; slot < expected.pCharacters.size(); ++slot) {
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), expected.pCharacters.rosterIdAt(slot));
        EXPECT_EQ(inventory(*pParty, slot), inventory(expected, slot));
    }
    EXPECT_EQ(pParty->GetGold(), expected.GetGold());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto &live = pParty->pCharacters[0];
    const auto &old = expected.pCharacters[0];
    EXPECT_EQ(live.classType, old.classType);
    EXPECT_EQ(live.uLevel, old.uLevel);
    EXPECT_EQ(live.experience, old.experience);
    EXPECT_EQ(live.uSkillPoints, old.uSkillPoints);
    EXPECT_EQ(live.health, old.health);
    EXPECT_EQ(live.mana, old.mana);
    for (Skill skill : allSkills())
        EXPECT_EQ(live.getSkillValue(skill), old.getSkillValue(skill));
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native))
            EXPECT_EQ(live.knowsSpell(*spell), old.knowsSpell(*spell));
}

inline void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

using Files = std::map<std::string, std::optional<std::string>>;
inline Files files() {
    Files result;
    for (const char *name : {"save000.mm8", "save000.mm8.bak", "quicksave0.mm8", "quicksave0.mm8.bak"}) {
        const auto path = fmt::format("saves/{}", name);
        result[path] = ufs->exists(path) ? std::optional<std::string>(ufs->read(path).str()) : std::nullopt;
    }
    return result;
}

inline void expectFiles(const Files &before) {
    EXPECT_EQ(files(), before);
}

} // namespace chest_bulk
