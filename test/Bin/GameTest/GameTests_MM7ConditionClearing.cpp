#include <array>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Scripting/GameBindings.h"

namespace {

struct Appearance {
    int face;
    int voice;
    std::string portrait;
};

Appearance appearance(int index) {
    const Character &character = pParty->pCharacters[index];
    return {character.uCurrentFace, character.uVoiceID, game_ui_player_faces[index][0]->name()};
}

Appearance zombify(int index) {
    Appearance original = appearance(index);
    Character &character = pParty->pCharacters[index];
    character.SetCondition(CONDITION_ZOMBIE, false);
    EXPECT_TRUE(character.IsZombie());
    EXPECT_NE(character.uCurrentFace, original.face);
    EXPECT_EQ(character.uPrevFace, original.face);
    EXPECT_EQ(character.uPrevVoiceID, original.voice);
    return original;
}

void expectRestored(int index, const Appearance &original) {
    const Character &character = pParty->pCharacters[index];
    EXPECT_FALSE(character.IsZombie());
    EXPECT_EQ(character.uCurrentFace, original.face);
    EXPECT_EQ(character.uVoiceID, original.voice);
    EXPECT_EQ(game_ui_player_faces[index][0]->name(), original.portrait);
}

sol::protected_function clearConditionBinding() {
    // GameBindings shares a process-global query cache with the engine. Retain this fixture until process teardown,
    // so destroying a temporary binding cannot invalidate the engine's cache during later tests.
    struct BindingFixture {
        sol::state lua;
        sol::state_view view{lua};
        GameBindings bindings;
        sol::table table = bindings.createBindingTable(view);
    };
    static BindingFixture fixture;
    return fixture.table["party"]["clearCondition"];
}

}  // namespace

GAME_TEST(MM7ConditionClearing, DivineRestorationRestoresZombieAppearance) {
    for (int index = 0; index < 4; ++index) {
        SCOPED_TRACE(index);
        test.prepareForNextTest();
        game.startNewGame();
        Appearance original = zombify(index);
        Character &target = pParty->pCharacters[index];
        target.conditions.set(CONDITION_CURSED, pParty->GetPlayingTime());
        pParty->setActiveCharacterIndex((index + 1) % 4);
        pParty->setHoldingItem(Item(ITEM_POTION_DIVINE_RESTORATION));
        pParty->activeCharacter().useItem(index, true);
        EXPECT_FALSE(target.conditions.has(CONDITION_CURSED));
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        expectRestored(index, original);
    }
}

GAME_TEST(MM7ConditionClearing, DivineRestorationPreservesTerminalConditions) {
    game.startNewGame();
    engine->config->gameplay.NoPotionsForEradicated.setValue(false);
    Appearance original = zombify(0);
    Character &target = pParty->pCharacters[0];
    const Time conditionTime = pParty->GetPlayingTime();
    for (Condition condition : {CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})
        target.conditions.set(condition, conditionTime);
    pParty->setActiveCharacterIndex(1);
    pParty->setHoldingItem(Item(ITEM_POTION_DIVINE_RESTORATION));
    pParty->activeCharacter().useItem(0, true);
    for (Condition condition : {CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})
        EXPECT_EQ(target.conditions.get(condition), conditionTime);
    expectRestored(0, original);
}

GAME_TEST(MM7ConditionClearing, EventSetRestoresZombieAppearance) {
    game.startNewGame();
    Appearance original = zombify(0);
    setEvtVariable(pParty->pCharacters[0], VAR_MajorCondition, 0);
    expectRestored(0, original);
}

GAME_TEST(MM7ConditionClearing, EventAddRestoresZombieAppearance) {
    game.startNewGame();
    Appearance original = zombify(1);
    addEvtVariable(pParty->pCharacters[1], VAR_MajorCondition, 0);
    expectRestored(1, original);
}

GAME_TEST(MM7ConditionClearing, LuaSingleClearRestoresZombieAppearance) {
    game.startNewGame();
    Appearance original = zombify(0);
    Character &target = pParty->pCharacters[0];
    target.conditions.set(CONDITION_CURSED, pParty->GetPlayingTime());
    sol::protected_function_result result = clearConditionBinding()(1, CONDITION_ZOMBIE);
    ASSERT_TRUE(result.valid());
    EXPECT_TRUE(target.conditions.has(CONDITION_CURSED));
    expectRestored(0, original);
}

GAME_TEST(MM7ConditionClearing, LuaClearAllRestoresZombieAppearance) {
    game.startNewGame();
    Appearance original = zombify(1);
    Character &target = pParty->pCharacters[1];
    target.conditions.set(CONDITION_CURSED, pParty->GetPlayingTime());
    sol::protected_function_result result = clearConditionBinding()(2);
    ASSERT_TRUE(result.valid());
    EXPECT_FALSE(target.conditions.has(CONDITION_CURSED));
    expectRestored(1, original);
}

GAME_TEST(MM7ConditionClearing, DefeatRestoresZombieAppearance) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    std::array<Appearance, 4> originals;
    for (int index = 0; index < 4; ++index) {
        originals[index] = zombify(index);
        pParty->pCharacters[index].SetCondition(CONDITION_DEAD, false);
    }
    const int deaths = pParty->uNumDeaths;
    for (int frame = 0; frame < 128 && pParty->uNumDeaths == deaths; ++frame)
        game.tick();
    ASSERT_EQ(pParty->uNumDeaths, deaths + 1);
    for (int frame = 0; frame < 128 && uGameState != GAME_STATE_PLAYING; ++frame)
        game.tick();
    ASSERT_EQ(uGameState, GAME_STATE_PLAYING);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    for (int index = 0; index < 4; ++index) {
        SCOPED_TRACE(index);
        EXPECT_TRUE(pParty->pCharacters[index].CanAct());
        EXPECT_EQ(pParty->pCharacters[index].health, 1);
        expectRestored(index, originals[index]);
    }
}
