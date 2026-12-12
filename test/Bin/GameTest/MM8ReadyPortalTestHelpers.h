#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>

#include "MM8FortuneTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace ready_portal_test {
inline void create(EngineController &game, Class cls = CLASS_MM8_KNIGHT) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, cls));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    for (Actor &actor : pActors) actor.aiState = Removed; // Explicit isolated input scene, not natural encounter clearance.
}
inline void wait(EngineController &game, size_t roster = 0) {
    game.goToGame();
    auto &body = pParty->pCharacters.rosterAt(roster);
    for (int frame = 0; frame < 2000 && body.timeToRecovery > 0_ticks; ++frame) game.tick();
    ASSERT_EQ(body.timeToRecovery, 0_ticks);
}
inline void caster(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(create(game, CLASS_MM8_NECROMANCER));
    game.runGameRoutine([] {
        const auto source = mm8::characterClassIdentity(pParty->pCharacters[0]);
        ASSERT_EQ(source, (mm8::ClassFormIdentity{0, std::nullopt}));
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(0).instanceId, source, {1, std::nullopt}}};
        auto transaction = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(transaction.commit()); // Declared legal Lich prerequisite, not a native promotion quest witness.
    });
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.maxSkillMastery(SKILL_WATER), MASTERY_GRANDMASTER);
    hero.uLevel = 50; // Declared legal mana reserve, not training/acquisition.
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL);
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    ASSERT_TRUE(hero.knowsSpell(SPELL_WATER_TOWN_PORTAL));
    ASSERT_GE(hero.GetMaxMana(), 100);
    hero.mana = 100;
    hero.health = hero.GetMaxHealth();
    for (const auto &town : mm8::travelRules().townPortal)
        pParty->_questBits.set(static_cast<QuestBit>(town.questBit)); // Explicit permissions, not visitation acquisition.
    game.tick();
    ASSERT_FALSE(pParty->GetRedOrYellowAlert());
}
inline MM8ItemRecord heldPortal() {
    Item scroll;
    mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(330)); // Explicit native scroll source; no natural acquisition claim.
    scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xD5);
    pParty->setHoldingItem(scroll);
    return ore_test::nativeItem(pParty->pPickedItem);
}
inline void open(EngineController &game, bool held) {
    ASSERT_NO_FATAL_FAILURE(wait(game));
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    ASSERT_TRUE(pParty->pCharacters[0].CanAct());
    ASSERT_FALSE(pParty->GetRedOrYellowAlert());
    if (held) {
        ASSERT_EQ(mm8::spellForScroll(static_cast<ItemId>(330)), SPELL_WATER_TOWN_PORTAL);
        const auto source = heldPortal();
        auto *random = application->component<EngineRandomComponent>();
        const auto state = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(state.type); random->restoreGameplayState(state));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 0u}); // Declared successful native Master scroll roll.
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
        // Portrait use queues ScrollUse next-frame, which consumes the physical source and queues its cast.
        // That cast queues OnCastTownPortal for the following frame. Match the native held-Lloyd input cadence.
        game.tick(3);
        auto consumed = source;
        consumed.reset();
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), consumed);
    } else {
        game.castSpell(0, SPELL_WATER_TOWN_PORTAL);
        game.tick(2);
    }
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
}
inline void commit(EngineController &game, int map = 2) {
    const auto &towns = mm8::travelRules().townPortal;
    const auto destination = std::ranges::find(towns, map, &mm8::TownPortalTown::map);
    ASSERT_NE(destination, towns.end());
    game.pressGuiButton(fmt::format("TownPortalBook_Marker{}", destination - towns.begin()));
    game.tick();
    for (int frame = 0; frame < 600; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive()) game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == static_cast<MapId>(map) && current_screen_type == SCREEN_GAME) break;
        game.tick();
    }
    ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(map));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    for (Actor &actor : pActors) actor.aiState = Removed; // Explicit continuation placement protection.
}
inline void selected(size_t roster) {
    ASSERT_TRUE(pParty->hasActiveCharacter());
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
}
} // namespace ready_portal_test
