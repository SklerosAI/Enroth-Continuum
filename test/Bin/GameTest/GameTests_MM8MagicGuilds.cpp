#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"

static constexpr HouseId vexationsHexes = static_cast<HouseId>(140);

static void createNecromancer(EngineController &game) {
    // Creates a one-member MM8 party with a Necromancer, who has no guild membership, and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 24 && pParty->pCharacters[0].classType != CLASS_MM8_NECROMANCER; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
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
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void enterGuild(EngineController &game, std::string_view map, HouseId house) {
    // Walks up to the guild's authored door on an outdoor map, presses Space and talks to the proprietor.
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    const auto entered = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t faceId = 0; faceId < pOutdoor->faces.size() && !entered(); ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.isInteractive(face.eventId) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (entered())
                    break;
                game.goToGame();
                try {
                    game.pointMouseAtFace(static_cast<int>(faceId));
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // The door can be hidden from this side, the next side or pitch is tried.
                }
                if (entered())
                    break;
                game.goToGame();
            }
            if (entered())
                break;
        }
    }
    if (!entered())
        throw Exception("No authored {} door entered house {}", map, std::to_underlying(house));
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        if (owner == houseNpcs.end())
            throw Exception("House {} has no proprietor", std::to_underlying(house));
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
}

static void pressGuildOption(EngineController &game, DialogueId option) {
    if (!pDialogueWindow)
        throw Exception("No proprietor dialogue for option {}", std::to_underlying(option));
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [option](const GUIButton *candidate) {
        return candidate->id.starts_with("HouseDialogue_Option") && static_cast<int>(candidate->msg_param) == std::to_underlying(option);
    });
    if (button == pDialogueWindow->vButtons.end())
        throw Exception("No displayed option {}", std::to_underlying(option));
    game.pressGuiButton((*button)->id);
    game.tick();
}

static std::vector<int> mainMenu() {
    // The house and the options its main menu offers, empty outside a main menu.
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse || window_SpeakInHouse->currentDialogue() != DIALOGUE_MAIN || !pDialogueWindow)
        return {};
    std::vector<int> result = {std::to_underlying(window_SpeakInHouse->houseId())};
    for (GUIButton *button : pDialogueWindow->vButtons)
        if (button->id.starts_with("HouseDialogue_Option"))
            result.push_back(static_cast<int>(button->msg_param));
    return result;
}

static std::vector<int> displayedShelf() {
    // The house, the shelf dialogue and the twelve book numbers on it, empty outside a shelf.
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse || !isGuildBuyBooksDialogue(window_SpeakInHouse->currentDialogue()))
        return {};
    const HouseId house = window_SpeakInHouse->houseId();
    const DialogueId shelf = window_SpeakInHouse->currentDialogue();
    const int school = std::to_underlying(shelf) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    std::vector<int> result = {std::to_underlying(house), std::to_underlying(shelf)};
    for (const Item &item : pParty->mm8SpellBooksInGuilds.at(std::to_underlying(house) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(school))
        result.push_back(std::to_underlying(item.itemId));
    return result;
}

static void clickFirstBook(EngineController &game, const Item &book) {
    // Clicks the book in the first slot, standing on the top shelf.
    GraphicsImage *icon = assets->getIcon(book.GetIconName());
    game.pressAndReleaseButton(BUTTON_LEFT, 32 + icon->width() / 2, 206 - icon->height() / 2);
    game.tick();
}

GAME_TEST(MM8MagicGuilds, AuthoredDoorsOfferEachGuildsSchoolShelves) {
    // Every outdoor MM8 guild door opens for a party without membership, and each school shelf the guild lists holds
    // twelve books of that school, drawn from the guild's first spells of the school.
    struct Guild {
        std::string_view map;
        int house;
        std::vector<DialogueId> shelves;
        int spells; // Books come from this many first spells of each school.
    };
    const std::vector<DialogueId> elemental = {DIALOGUE_GUILD_BUY_FIRE_BOOKS, DIALOGUE_GUILD_BUY_AIR_BOOKS,
                                               DIALOGUE_GUILD_BUY_EARTH_BOOKS, DIALOGUE_GUILD_BUY_WATER_BOOKS};
    const std::vector<DialogueId> self = {DIALOGUE_GUILD_BUY_BODY_BOOKS, DIALOGUE_GUILD_BUY_MIND_BOOKS, DIALOGUE_GUILD_BUY_SPIRIT_BOOKS};
    const std::vector<Guild> guilds = {
        {"out01.odm", 139, elemental, 4}, // Cures and Curses.
        {"out02.odm", 140, elemental, 7}, // Vexation's Hexes.
        {"out02.odm", 148, self, 11}, // Ravenshore's Self Guild.
        {"out03.odm", 141, self, 4}, // Self Study.
        {"out03.odm", 147, elemental, 11}, // Alvar's Elemental Guild.
        {"out06.odm", 143, {DIALOGUE_GUILD_BUY_DARK_BOOKS}, 11}, // Guild of Dark.
        {"out07.odm", 142, {DIALOGUE_GUILD_BUY_LIGHT_BOOKS}, 11}, // Guild of Light.
    };
    auto menuTape = tapes.custom(mainMenu);
    auto shelfTape = tapes.custom(displayedShelf);
    createNecromancer(game);
    test.startTaping();
    for (const Guild &guild : guilds) {
        enterGuild(game, guild.map, static_cast<HouseId>(guild.house));
        for (DialogueId shelf : guild.shelves) {
            pressGuildOption(game, shelf);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Back to the main menu.
            game.tick();
        }
    }
    game.goToGame();

    for (const Guild &guild : guilds) {
        SCOPED_TRACE(guild.house);
        std::vector<int> menu = {guild.house};
        for (DialogueId shelf : guild.shelves)
            menu.push_back(std::to_underlying(shelf));
        menu.push_back(std::to_underlying(DIALOGUE_LEARN_SKILLS));
        EXPECT_CONTAINS(menuTape, menu);
        for (DialogueId shelf : guild.shelves) {
            SCOPED_TRACE(std::to_underlying(shelf));
            const auto shown = shelfTape.filter([&](const std::vector<int> &frame) {
                return frame.size() == 14 && frame[0] == guild.house && frame[1] == std::to_underlying(shelf);
            });
            EXPECT_EQ(shown.size(), 1);
            if (shown.empty())
                continue;
            const int first = std::to_underlying(ITEM_FIRST_SPELLBOOK) + 11 * (std::to_underlying(shelf) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS));
            for (size_t slot = 2; slot < shown.front().size(); ++slot) {
                EXPECT_GE(shown.front()[slot], first) << slot;
                EXPECT_LT(shown.front()[slot], first + guild.spells) << slot;
            }
        }
    }
}

GAME_TEST(MM8MagicGuilds, BookPaymentRefusesOneGoldShortAndTakesTheExactPrice) {
    // A guild refuses a spellbook to a party one gold short of its price and leaves gold, pack and shelf as they were.
    // With the exact price the book moves to the pack and the party is left with no gold.
    createNecromancer(game);
    enterGuild(game, "out02.odm", vexationsHexes);
    pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    const auto &shelf = pParty->mm8SpellBooksInGuilds.at(std::to_underlying(vexationsHexes) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(std::to_underlying(MAGIC_SCHOOL_FIRE));
    const Item book = shelf[0];
    const std::map<ItemId, int> prices = { // Three times the value at Vexation's Hexes.
        {ITEM_SPELLBOOK_TORCH_LIGHT, 300}, {ITEM_SPELLBOOK_FIRE_BOLT, 600}, {ITEM_SPELLBOOK_FIRE_RESISTANCE, 900},
        {ITEM_SPELLBOOK_FIRE_AURA, 1200}, {ITEM_SPELLBOOK_HASTE, 1500}, {ITEM_SPELLBOOK_FIREBALL, 2250}, {ITEM_SPELLBOOK_FIRE_SPIKE, 3000}
    };
    ASSERT_TRUE(prices.contains(book.itemId)) << std::to_underlying(book.itemId);
    const int price = prices.at(book.itemId);
    game.goToGame();

    auto goldTape = tapes.gold();
    auto statusTape = tapes.statusBar();
    auto bookTape = tapes.totalItemCount(book.itemId);
    auto packTape = tapes.totalItemCount();
    auto slotTape = tapes.custom([&] { return shelf[0].itemId; });
    pParty->SetGold(price - 1);
    test.startTaping();
    for (bool exact : {false, true}) {
        if (exact)
            pParty->SetGold(price);
        enterGuild(game, "out02.odm", vexationsHexes);
        pressGuildOption(game, DIALOGUE_GUILD_BUY_FIRE_BOOKS);
        clickFirstBook(game, book);
    }
    game.goToGame();

    EXPECT_EQ(goldTape, tape(price - 1, price, 0));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
    EXPECT_EQ(bookTape.size(), 2);
    EXPECT_EQ(bookTape.delta(), 1);
    EXPECT_EQ(packTape.delta(), 1);
    EXPECT_EQ(slotTape, tape(book.itemId, ITEM_NULL));
}

GAME_TEST(MM8MagicGuilds, SkillPaymentRefusesOneGoldShortAndTakesTheExactPrice) {
    // A guild refuses to teach a party one gold short of its skill price and leaves gold and skills as they were.
    // With the exact price the skill is learned and the party is left with no gold.
    auto goldTape = tapes.gold();
    auto statusTape = tapes.statusBar();
    auto earthTape = charTapes.skillLevel(0, SKILL_EARTH);
    auto airTape = charTapes.skillLevel(0, SKILL_AIR);
    createNecromancer(game);
    pParty->SetGold(749);
    test.startTaping();
    for (bool exact : {false, true}) {
        if (exact)
            pParty->SetGold(750); // Vexation's Hexes' skill column holds 1.5.
        enterGuild(game, "out02.odm", vexationsHexes);
        pressGuildOption(game, DIALOGUE_LEARN_SKILLS);
        pressGuildOption(game, DIALOGUE_LEARN_EARTH);
    }
    game.goToGame();

    EXPECT_EQ(goldTape, tape(749, 750, 0));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
    EXPECT_EQ(earthTape, tape(0, 1));
    EXPECT_EQ(airTape.size(), 1);
}
