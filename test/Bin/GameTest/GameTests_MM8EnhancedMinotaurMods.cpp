#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8EnhancedMinotaurTestHelpers.h"
#include "MM8JourneyTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIDialogue.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace {
constexpr std::array liveFlags = {
    "ENROTH_MM8_MONSTER_LOOT_REROLL", "ENROTH_MM8_CHEST_REROLL", "ENROTH_MM8_ALL_ARTIFACTS", "ENROTH_MM8_STORAGE",
    "ENROTH_MM8_DRAGOON_CLASS", "ENROTH_MM8_ENHANCED_MINOTAUR", "ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY",
    "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE", "ENROTH_MM8_PRIVATE_PORTRAITS", "ENROTH_MM8_MOD_DIR",
};

ItemId equipped(const Character &member, ItemSlot slot) {
    const auto entry = member.inventory.entry(slot);
    return entry ? entry->itemId : ITEM_NULL;
}

void offerOnPaperdoll(EngineController &game, ItemId id) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    pParty->setHoldingItem(item);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(550, 200));
    game.tick();
}
} // namespace

GAME_TEST(MM8ModCombination, EnhancedMinotaurWearsNativeGearAndEarnsTheLetterAward) {
    // MOD-12: An enhanced Minotaur can wear an axe and plate, keep its native appearance and earn a quest award.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8))
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    for (const char *flag : liveFlags) {
        const std::string_view name(flag);
        if (name == "ENROTH_MM8_ENHANCED_MINOTAUR")
            continue;
        const char *value = std::getenv(flag);
        ASSERT_FALSE(value && (name == "ENROTH_MM8_MOD_DIR" || std::string_view(value) == "1")) << name;
    }
    ASSERT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    ASSERT_FALSE(mm8::mods::armorOverridesEnabled(GameTitle::MM8));

    constexpr auto path = mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT;
    ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::begin(game, path));
    ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::finish(game));
    engine->config->debug.NoDamage.setValue(true); // Outdoor quest placements can be within monster range.
    pParty->pCharacters[0].setSkillValue(SKILL_AXE, CombinedSkillValue::novice());
    pParty->pCharacters[0].setSkillValue(SKILL_PLATE, CombinedSkillValue::novice());

    constexpr auto axe = static_cast<ItemId>(31);
    constexpr auto plate = static_cast<ItemId>(94);
    constexpr auto helmet = static_cast<ItemId>(109);
    constexpr auto letter = static_cast<ItemId>(741);
    constexpr auto award = static_cast<AwardId>(4);
    const auto &awardText = pAwards[award].pText;
    ASSERT_FALSE(awardText.empty());

    auto form = charTapes.custom(0, [](const Character &member) { return mm8::characterClassIdentity(member); });
    auto face = charTapes.face(0);
    auto gear = charTapes.custom(0, [](const Character &member) {
        return std::array{equipped(member, ITEM_SLOT_MAIN_HAND), equipped(member, ITEM_SLOT_ARMOUR), equipped(member, ITEM_SLOT_HELMET)};
    });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto speech = tapes.speeches();
    auto quads = tapes.hudQuads();
    auto text = tapes.allGUIWindowsText();
    auto letterCount = tapes.totalItemCount(letter);
    auto journal = tapes.questBit(static_cast<QuestBit>(221));
    auto awarded = charTapes.custom(0, [](const Character &member) { return member._achievedAwardsBits.test(award); });
    auto gold = tapes.gold();
    auto experience = charTapes.experience(0);
    test.startTaping();
    game.tick();

    EXPECT_TRUE(std::ranges::any_of(quads.back(), [](const DrawnQuad &quad) {
        return quad.position == mm8HudPortraitPosition(0) && quad.texture.starts_with("pc21-");
    }));
    game.goToInventory(0);
    offerOnPaperdoll(game, axe);
    ASSERT_EQ(held.back(), ITEM_NULL);
    offerOnPaperdoll(game, plate);
    ASSERT_EQ(held.back(), ITEM_NULL);
    offerOnPaperdoll(game, helmet);
    EXPECT_EQ(held, tape(ITEM_NULL, axe, ITEM_NULL, plate, ITEM_NULL, helmet));
    EXPECT_TRUE(speech.flatten().contains(SPEECH_CANT_EQUIP));
    pParty->takeHoldingItem();

    const auto showsDollPart = [&](std::string_view part) {
        return std::ranges::any_of(quads.back(), [part](const DrawnQuad &quad) {
            constexpr std::string_view prefix = "mm8-paperdoll/false/false/";
            return quad.texture.starts_with(prefix) && std::string_view(quad.texture).substr(prefix.size()) == part;
        });
    };
    EXPECT_TRUE(showsDollPart("pc21bod"));
    EXPECT_TRUE(showsDollPart("item031"));
    EXPECT_TRUE(showsDollPart("item094v3"));

    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_AWARDS);
    EXPECT_FALSE(text.back().contains(awardText));
    game.goToGame();

    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(173)));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 2));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));

    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), {0, 0, 1000}, 0);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 503));
    pressSpace(game);
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 3);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));

    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_AWARDS);
    EXPECT_TRUE(quads.back().contains(DrawnQuad{"fr_award", {0, 23}}));
    EXPECT_TRUE(text.back().contains(awardText));
    EXPECT_TRUE(showsDollPart("pc21bod"));
    EXPECT_TRUE(showsDollPart("item031"));
    EXPECT_TRUE(showsDollPart("item094v3"));
    test.stopTaping();

    EXPECT_EQ(form, tape(mm8::enhancedMinotaurClass(path, false)));
    EXPECT_EQ(face, tape(20));
    EXPECT_EQ(gear, tape(std::array{ITEM_NULL, ITEM_NULL, ITEM_NULL}, std::array{axe, ITEM_NULL, ITEM_NULL},
        std::array{axe, plate, ITEM_NULL}));
    EXPECT_EQ(letterCount, tape(0, 1, 0));
    EXPECT_EQ(journal, tape(false, true, false));
    EXPECT_EQ(awarded, tape(false, true));
    EXPECT_EQ(gold.adjacentDeltas(), tape(2500));
    EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{7500}));
}
