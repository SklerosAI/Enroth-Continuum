#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <string>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8VendorTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/Spells.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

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

static void checkNativeSpellbookDescriptions(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                             const std::function<void(int)> &capture = {}) {
    // These native book numbers differ from MM7. Books in the first shelf slot are declared fixtures; the authored
    // guild door, displayed school option and held right mouse button exercise the real popup route.
    struct Case { int book; SpellId spell; std::string_view map; int house; DialogueId shelf; };
    const std::array cases = {
        Case{455, SPELL_MIND_TELEPATHY, "out02.odm", 148, DIALOGUE_GUILD_BUY_MIND_BOOKS},
        Case{456, SPELL_MIND_REMOVE_FEAR, "out02.odm", 148, DIALOGUE_GUILD_BUY_MIND_BOOKS},
        Case{458, SPELL_MIND_MIND_BLAST, "out02.odm", 148, DIALOGUE_GUILD_BUY_MIND_BOOKS},
        Case{481, SPELL_LIGHT_SUMMON_WISP, "out07.odm", 142, DIALOGUE_GUILD_BUY_LIGHT_BOOKS},
        Case{495, SPELL_DARK_DARK_GRASP, "out06.odm", 143, DIALOGUE_GUILD_BUY_DARK_BOOKS},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(c.book);
        test.prepareForNextTest();
        createNecromancer(game);
        enterGuild(game, c.map, static_cast<HouseId>(c.house));
        pressGuildOption(game, c.shelf); // Natural stock generation establishes the row and refresh deadline.
        const int school = std::to_underlying(c.shelf) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS);
        auto &shelf = pParty->mm8SpellBooksInGuilds.at(c.house - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(school);
        const ItemId bookId = static_cast<ItemId>(c.book);
        shelf[0].Reset();
        mm8::setItemIdIntoNull(&shelf[0], bookId, std::to_underlying(ITEM_IDENTIFIED));
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        pressGuildOption(game, c.shelf); // Refresh the displayed icon from the declared book fixture.
        GraphicsImage *icon = assets->getIcon(shelf[0].GetIconName());
        const Pointi point(32 + icon->width() / 2, 206 - icon->height() / 2);
        auto text = tapes.allGUIWindowsText();
        auto titles = tapes.titleLines();
        auto gold = tapes.gold();
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto item = tapes.custom([&shelf] { return shelf[0].itemId; });
        test.startTaping();
        game.tick();
        game.pressButton(BUTTON_RIGHT, point);
        game.tick();
        const std::string &description = pSpellStats->pInfos[c.spell].pDescription;
        ASSERT_FALSE(description.empty());
        EXPECT_TRUE(titles.back().contains([&](const DrawnLine &line) { return line.text == pSpellStats->pInfos[c.spell].name; }));
        EXPECT_TRUE(text.back().contains([&](const std::string &drawn) { return drawn.find(description) != std::string::npos; }));
        if (capture)
            capture(c.book); // The same title/description oracles have run; the real right mouse button remains held.
        game.releaseButton(BUTTON_RIGHT, point);
        game.tick();
        EXPECT_EQ(gold.size(), 1);
        EXPECT_EQ(held, tape(ITEM_NULL));
        EXPECT_EQ(item, tape(bookId));
    }
}

GAME_TEST(MM8MagicGuilds, NativeSpellbookDescriptionsFollowTheFiveChangedSpells) {
    checkNativeSpellbookDescriptions(game, test, tapes);
}

GAME_TEST(MM8MagicGuilds, DISABLED_NativeGuildTooltipCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_GUILD_TOOLTIP_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkNativeSpellbookDescriptions(game, test, tapes, [&](int book) {
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        const std::string path = fmt::format("{}-book-{}.png", stem, book);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        const RgbaImage frame = drawOffscreenGameFrame(game, true);
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        writeOffscreenCapture(path.c_str(), frame);
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
    });
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8MagicGuilds, VendorRefreshRegeneratesAllPhysicalGroupsOncePerNativeGuildVisitWithoutAddingMembership) {
    MM8VendorRefreshFlags flags;
    createNecromancer(game);
    struct Guild {
        std::string_view map;
        int house;
        std::vector<DialogueId> shelves;
    };
    const std::vector<DialogueId> elemental = {DIALOGUE_GUILD_BUY_FIRE_BOOKS, DIALOGUE_GUILD_BUY_AIR_BOOKS,
        DIALOGUE_GUILD_BUY_EARTH_BOOKS, DIALOGUE_GUILD_BUY_WATER_BOOKS};
    const std::vector<DialogueId> self = {DIALOGUE_GUILD_BUY_BODY_BOOKS, DIALOGUE_GUILD_BUY_MIND_BOOKS, DIALOGUE_GUILD_BUY_SPIRIT_BOOKS};
    const std::vector<Guild> guilds = {
        {"out01.odm", 139, elemental}, {"out02.odm", 140, elemental}, {"out02.odm", 148, self},
        {"out03.odm", 141, self}, {"out03.odm", 147, elemental},
        {"out06.odm", 143, {DIALOGUE_GUILD_BUY_DARK_BOOKS}}, {"out07.odm", 142, {DIALOGUE_GUILD_BUY_LIGHT_BOOKS}}
    };
    const auto signature = [](const auto &stock) {
        std::vector<std::string> result;
        for (const auto &group : stock)
            for (const Item &item : group)
                result.push_back(fmt::format("{}:{}:{}", std::to_underlying(item.itemId), item.numCharges, std::to_underlying(item.flags)));
        return result;
    };
    for (const Guild &guild : guilds) {
        SCOPED_TRACE(guild.house);
        flags.setEnabled(false);
        const HouseId house = static_cast<HouseId>(guild.house);
        enterGuild(game, guild.map, house);
        pressGuildOption(game, guild.shelves.front()); // Native initial generation, without membership grants.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        auto &stock = pParty->mm8SpellBooksInGuilds.at(guild.house - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD));
        constexpr int marker = 1234567;
        for (auto &group : stock)
            for (Item &item : group)
                item.numCharges = marker;
        const auto before = signature(stock);
        const Time oldDeadline = pParty->GetPlayingTime() + Duration::fromDays(365);
        pParty->mm8GuildNextRefreshTime[house] = oldDeadline;
        enterGuild(game, guild.map, house); // MM8 off, foreign MM7 on must leave all groups untouched.
        EXPECT_EQ(signature(stock), before);
        EXPECT_EQ(pParty->mm8GuildNextRefreshTime[house], oldDeadline);
        flags.setEnabled(true);
        enterGuild(game, guild.map, house);
        for (const auto &group : stock) {
            for (const Item &item : group) {
                EXPECT_NE(item.itemId, ITEM_NULL);
                EXPECT_NE(item.numCharges, marker);
            }
        }
        const auto refreshed = signature(stock);
        const Time deadline = pParty->GetPlayingTime() + Duration::fromDays(houseTable[house].generation_interval_days);
        EXPECT_EQ(pParty->mm8GuildNextRefreshTime[house], deadline);
        for (DialogueId shelf : guild.shelves) {
            pressGuildOption(game, shelf);
            EXPECT_EQ(signature(stock), refreshed);
            EXPECT_EQ(pParty->mm8GuildNextRefreshTime[house], deadline);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        stock[0][0].numCharges = marker;
        enterGuild(game, guild.map, house);
        EXPECT_NE(stock[0][0].numCharges, marker);
    }
}
