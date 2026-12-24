#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/Houses/Shops.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/Mouse.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "OffscreenCaptureForTest.h"

static void createHero(EngineController &game, Class classType) {
    // Creates a one-member MM8 party of the given starting class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 24 && pParty->pCharacters[0].classType != classType; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, classType);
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


static std::array<unsigned int, 6> events(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static int teacher(int event) {
    for (size_t i = 1; i < pNPCStats->pNPCData.size(); ++i)
        if (std::ranges::contains(events(pNPCStats->pNPCData[i]), event))
            return static_cast<int>(i);
    throw Exception("The owned NPC table has no teacher for native topic {}", event);
}

static void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string id;
    for (const GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            id = button->id;
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick();
}

static void openTopic(EngineController &game, int npcId, int event) {
    const auto fields = events(pNPCStats->pNPCData[npcId]);
    const auto found = std::ranges::find(fields, event);
    ASSERT_NE(found, fields.end());
    pressTopic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + (found - fields.begin())));
    ASSERT_NE(pDialogueWindow, nullptr);
}

static void authoredFireTeacher(EngineController &game) {
    // This is the actual placed NPC, house, map EVT and door, with no NPC/geometry or route substitution.
    const int npcId = teacher(336);
    const HouseId house = pNPCStats->pNPCData[npcId].house;
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(0, 0, 1000), 0);
    game.tick();
    game.goToGame();
    int event = -1;
    // Hint-only entries can contain an unreachable SpeakInHouse after Exit. Use a real interactive entry.
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse))
        if (engine->_localEventMap.isInteractive(trigger.eventId) &&
            engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id == house)
            event = trigger.eventId;
    ASSERT_GE(event, 0);
    bool entered = false;
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t faceId = 0; faceId < pOutdoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (face.eventId != event || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aimedPitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) * 180 / std::numbers::pi), -40, 40);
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
                    // A face center can be occluded from one side. Try another bounded real-input approach.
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
    ASSERT_TRUE(entered) << "No clickable authored teacher face opened native house " << std::to_underlying(house);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
    if (currentHouseNpc < 0) {
        auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
        ASSERT_NE(npc, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", npc - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npcId]);
    openTopic(game, npcId, 336);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_OTHER);
}

static void finishLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            observed = true;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        }
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("Currency profile did not reach settled input");
}

static void loadManual(EngineController &game) {
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto row = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(row, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishLoad(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void saveManual(EngineController &game, bool first = false) {
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    if (first) {
        game.pressAndReleaseKey(PlatformKey::KEY_C);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(5);
    }
}

static void enterBank(EngineController &game) {
    // The bank is selected from the original EVT and house providers; the actual door receives Space.
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(0, 0, 1000), 0);
    game.tick();
    game.goToGame();
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        const HouseId house = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        if (houseTable[house].uType != HOUSE_TYPE_BANK)
            continue;
        for (const BLVFace &face : pOutdoor->faces) {
            if (face.eventId != trigger.eventId || face.facePlane.normal.xy().length() < 0.5f)
                continue;
            const Vec3f center = face.boundingBox.center();
            const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
            const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
            const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            ASSERT_NE(window_SpeakInHouse, nullptr);
            ASSERT_EQ(window_SpeakInHouse->houseId(), house);
            return;
        }
    }
    throw Exception("Original Ravenshore EVT has no reachable bank door");
}

static void transferAtBank(EngineController &game, bool deposit, std::string_view digits) {
    game.pressGuiButton(deposit ? "HouseDialogue_Option0" : "HouseDialogue_Option1");
    game.tick();
    for (char digit : digits) {
        ASSERT_GE(digit, '0');
        ASSERT_LE(digit, '9');
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_0) + digit - '0'));
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(3);
}

static void verifyFundsHover(EngineController &game, uint32_t carried, uint32_t bank) {
    game.goToGame();
    pParty->SetGold(carried, true);
    pParty->SetBankGold(bank);
    engine->_statusBar->clearAll();
    game.hoverGuiButton("Game_Gold");
    game.tick();
    // Independent English-provider oracle: do not repeat the localized printf argument conversion under test.
    const std::string expected = fmt::format("You have {} total gold, {} in the Bank", mm8::totalCurrency(carried, bank), bank);
    ASSERT_EQ(engine->_statusBar->get(), expected); // Only real Game_Gold hover input may populate this cleared status.
}

GAME_TEST(MM8Currency, NativeWordsAreSpendableAtActualBankAndRenderedWithoutSignedClipping) {
    createHero(game, CLASS_MM8_KNIGHT);
    auto text = tapes.allGUIWindowsText();
    auto drawn = tapes.drawnTexts();
    test.startTaping();
    verifyFundsHover(game, UINT32_MAX, UINT32_MAX);
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const std::string &value) {
        return value.find("4294967295") != std::string::npos;
    }));
    const auto wideGold = std::ranges::find(drawn.back(), std::string("4294967295"), &DrawnText::text);
    ASSERT_NE(wideGold, drawn.back().end());
    EXPECT_GE(wideGold->position.x, mm8HudGoldHoverRect.x);
    EXPECT_LE(wideGold->position.x + assets->pFontSmallnum->GetLineWidth(wideGold->text), mm8HudCompassCover.position.x - 1);
    verifyFundsHover(game, 123, 0);
    const auto shortGold = std::ranges::find(drawn.back(), std::string("123"), &DrawnText::text);
    ASSERT_NE(shortGold, drawn.back().end());
    EXPECT_EQ(shortGold->position, mm8HudGoldTextPosition);
    enterBank(game);
    pParty->SetGold(0x80000000, true);
    pParty->SetBankGold(0x80000000);
    transferAtBank(game, true, "2147483648");
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->GetBankGold(), 0); // Destination wraps, rather than widening or saturating.
    pParty->SetGold(UINT32_MAX, true);
    pParty->SetBankGold(UINT32_MAX);
    transferAtBank(game, true, "4294967296");
    EXPECT_EQ(pParty->GetGold(), UINT32_MAX); // Ten-digit atoi overflows to zero, a native no-op.
    EXPECT_EQ(pParty->GetBankGold(), UINT32_MAX);
    transferAtBank(game, false, "2147483648");
    EXPECT_EQ(pParty->GetGold(), INT_MAX);
    EXPECT_EQ(pParty->GetBankGold(), INT_MAX);
    pParty->SetGold(5, true);
    pParty->SetBankGold(UINT32_MAX);
    transferAtBank(game, true, "2147483648");
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->GetBankGold(), 4);
}

static void buyHighBalanceReagent(EngineController &game) {
    game.goToGame();
    pParty->SetGold(0x80000000, true);
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(5688, 9168, 736), 180);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    const HouseId house = static_cast<HouseId>(42);
    const Item item = pParty->standartItemsInShops[house][6];
    ASSERT_NE(item.itemId, ITEM_NULL);
    const int price = item.GetValue() * 2;
    game.pressAndReleaseButton(BUTTON_LEFT, 40, 352 - shop_ui_items_in_store[6]->height() / 2); // The bottom shelf's first ware stands on y=352.
    game.tick();
    EXPECT_EQ(pParty->GetGold(), int64_t{0x80000000} - price);
    EXPECT_EQ(pParty->standartItemsInShops[house][6].itemId, ITEM_NULL);
    EXPECT_TRUE(static_cast<bool>(pParty->activeCharacter().inventory.find(item.itemId)));
}

GAME_TEST(MM8Currency, HighBitBalanceBuysActualAlchemistStockAtTheNormalPrice) {
    createHero(game, CLASS_MM8_KNIGHT);
    buyHighBalanceReagent(game);
}

GAME_TEST(MM8Currency, SignedEventCompareAndUnsignedFailureRetainTheirDistinctPolicies) {
    createHero(game, CLASS_MM8_KNIGHT);
    Character &hero = pParty->activeCharacter();
    pParty->SetGold(0x80000000, true);
    pParty->SetBankGold(UINT32_MAX);
    EXPECT_FALSE(compareEvtVariable(hero, VAR_FixedGold, 0));
    EXPECT_TRUE(compareEvtVariable(hero, VAR_FixedGold, INT_MIN));
    EXPECT_FALSE(compareEvtVariable(hero, VAR_GoldInBank, 1));
    EXPECT_TRUE(compareEvtVariable(hero, VAR_GoldInBank, INT_MIN));
    EXPECT_FALSE(subtractEvtVariable(hero, VAR_FixedGold, -1));
    EXPECT_EQ(pParty->GetGold(), 0x80000000);
    EXPECT_TRUE(subtractEvtVariable(hero, VAR_GoldInBank, INT_MIN));
    EXPECT_EQ(pParty->GetBankGold(), INT_MAX);
    addEvtVariable(hero, VAR_FixedGold, INT_MIN);
    EXPECT_EQ(pParty->GetGold(), 0);
    setEvtVariable(hero, VAR_GoldInBank, -1);
    addEvtVariable(hero, VAR_GoldInBank, 1);
    EXPECT_EQ(pParty->GetBankGold(), 0);
}

GAME_TEST(MM8Currency, SyntheticRandomGoldHasOneSelectedDrawAndZeroDrawOnCompareOrUnsafeRefusal) {
    createHero(game, CLASS_MM8_KNIGHT);
    // Original campaign scripts contain no RandomGold. These synthetic instructions exercise the public EVT path.
    auto *random = application->component<EngineRandomComponent>();
    const auto original = random->captureGameplayState();
    const bool tracing = random->isTracing();
    for (RandomEngineType type : {RANDOM_ENGINE_MERSENNE_TWISTER, RANDOM_ENGINE_SEQUENTIAL}) {
        random->setType(type);
        random->setTracing(true);
        random->seed(901);
        EvtInterpreter interpreter;
        for (int operand : {1, 17, -17, INT_MIN}) {
            const auto before = random->captureGameplayState();
            const uint32_t sample = grng->random(32768);
            const auto oneDraw = random->captureGameplayState();
            random->restoreGameplayState(before);
            EvtInstruction instruction(EVENT_Set);
            instruction.data.variable_descr.type = VAR_RandomGold;
            instruction.data.variable_descr.value = operand;
            EXPECT_EQ(interpreter.executeInstruction(instruction).type, EVT_FLOW_NEXT);
            EXPECT_EQ(pParty->GetGold(), *mm8::randomCurrencyResult(operand, sample, false));
            EXPECT_EQ(random->captureGameplayState(), oneDraw);
        }
        auto before = random->captureGameplayState();
        EXPECT_TRUE(compareEvtVariable(pParty->activeCharacter(), VAR_RandomGold, -1));
        EXPECT_FALSE(compareEvtVariable(pParty->activeCharacter(), VAR_RandomGold, 0));
        EXPECT_EQ(random->captureGameplayState(), before);
        EXPECT_THROW(setEvtVariable(pParty->activeCharacter(), VAR_RandomGold, 0), Exception);
        EXPECT_THROW((void)subtractEvtVariable(pParty->activeCharacter(), VAR_RandomGold, 0), Exception);
        EXPECT_EQ(random->captureGameplayState(), before);
        EvtInstruction invalid(EVENT_Set);
        invalid.data.variable_descr.type = VAR_RandomGold;
        invalid.data.variable_descr.value = 0;
        const auto goldBefore = pParty->GetGold();
        // Invalid variable values skip this instruction, rather than stopping the surrounding event.
        EXPECT_EQ(interpreter.executeInstruction(invalid).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->GetGold(), goldBefore);
        EXPECT_EQ(random->captureGameplayState(), before);
        grng->random(32768);
        const auto oneDraw = random->captureGameplayState();
        random->restoreGameplayState(before);
        pParty->SetGold(UINT32_MAX, true);
        addEvtVariable(pParty->activeCharacter(), VAR_RandomGold, 0);
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(random->captureGameplayState(), oneDraw);
        before = random->captureGameplayState();
        const uint32_t subSample = grng->random(32768);
        const auto subDraw = random->captureGameplayState();
        random->restoreGameplayState(before);
        pParty->SetGold(UINT32_MAX, true);
        EXPECT_TRUE(subtractEvtVariable(pParty->activeCharacter(), VAR_RandomGold, INT_MIN));
        EXPECT_EQ(pParty->GetGold(), uint64_t{UINT32_MAX} - subSample - 1);
        EXPECT_EQ(random->captureGameplayState(), subDraw);
    }
    random->setType(original.type);
    random->restoreGameplayState(original);
    random->setTracing(tracing);
}

GAME_TEST(MM8Currency, HighBitGoldItemPickupCreditsItsWholeWordExactlyOnce) {
    createHero(game, CLASS_MM8_KNIGHT);
    pParty->SetGold(0x80000000, true);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    // As in the recruitment ground-gold regression, look down at the nearby pile below eye height.
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0, -30);
    SpriteObject gold;
    mm8::setItemIdIntoNull(&gold.containing_item, static_cast<ItemId>(187));
    gold.containing_item.goldAmount = mm8::currencyStorage(UINT32_MAX);
    gold.spriteId = pItemTable->items[gold.containing_item.itemId].spriteId;
    gold.uObjectDescID = pObjectTable->ObjectIDByItemID(gold.spriteId);
    gold.vPosition = pParty->pos + Vec3f(120, 0, 24);
    const int sprite = gold.Create(0, 0, 0, 0);
    ASSERT_GE(sprite, 0);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_NE(pSpriteObjects[sprite].uObjectDescID, 0);
    game.pointMouseAtSprite(sprite);
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const std::string &value) {
        return value.find("4294967295") != std::string::npos;
    }));
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), INT_MAX);
    EXPECT_EQ(pSpriteObjects[sprite].uObjectDescID, 0);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), INT_MAX);
}

GAME_TEST(MM8Currency, CarriedCorpseGoldCreditsHighBitsWithoutSharingOrNegativeClipping) {
    createHero(game, CLASS_MM8_KNIGHT);
    // Synthetic carried-loot boundary on an original actor; the world click and corpse pickup are ordinary input.
    const auto source = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && actor.aiState == Standing;
    });
    ASSERT_NE(source, pActors.end());
    Actor &corpse = *source;
    for (Item &item : corpse.items)
        item.Reset();
    corpse.carriedItemId = ITEM_NULL;
    corpse.aiState = Dead;
    corpse.attributes |= ACTOR_HAS_ITEM;
    mm8::setItemIdIntoNull(&corpse.items[3], static_cast<ItemId>(187));
    corpse.items[3].goldAmount = mm8::currencyStorage(0x80000000);
    pParty->SetGold(INT_MAX, true);
    game.teleportTo(engine->_currentLoadedMapId, corpse.pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(corpse.id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), UINT32_MAX);
    EXPECT_EQ(corpse.items[3].itemId, ITEM_NULL);
    EXPECT_EQ(corpse.aiState, Removed);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), UINT32_MAX);
}

GAME_TEST(MM8Currency, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    createHero(game, CLASS_MM8_NECROMANCER);
    pParty->activeCharacter().setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(4));
    pParty->SetGold(UINT32_MAX, true);
    authoredFireTeacher(game);
    const int fee = mm8::masteryTrainingRules().fees[12][0];
    pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(pParty->GetGold(), int64_t{UINT32_MAX} - fee);
    verifyFundsHover(game, UINT32_MAX, 0x80000000);
    enterBank(game);
    pParty->SetGold(UINT32_MAX, true);
    pParty->SetBankGold(0);
    transferAtBank(game, true, "2147483648");
    EXPECT_EQ(pParty->GetGold(), INT_MAX);
    EXPECT_EQ(pParty->GetBankGold(), 0x80000000);
    buyHighBalanceReagent(game);
    game.goToGame();
    // Explicit boundary fixture: both raw DWORD owners must survive a real native profile, not only leaf codecs.
    pParty->SetGold(0x80000000, true);
    pParty->SetBankGold(UINT32_MAX);
    saveManual(game, true);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(saved);
    Blob bytes;
    serialize(saved->session->originalPacket(), &bytes);
    MM8SaveEnvelope packet;
    deserialize(bytes, &packet);
    packet.upsert("money.bin", Blob::fromString("native currency unknown owner"));
    serialize(packet, &bytes);
    mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), engine->_mm8SessionResources->view());
}

GAME_TEST(MM8Currency, DISABLED_ReloadProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    loadManual(game);
    EXPECT_EQ(pParty->GetGold(), 0x80000000);
    EXPECT_EQ(pParty->GetBankGold(), UINT32_MAX);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("money.bin").str(), "native currency unknown owner");
    verifyFundsHover(game, UINT32_MAX, 0x80000000);
    saveManual(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const Blob primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    Blob receipt;
    serialize(*retainMM8SessionPacket(*pParty), &receipt);
    const auto usage = pParty->activeCharacter().uNumDivineInterventionCastsThisDay;
    pParty->activeCharacter().uNumDivineInterventionCastsThisDay = -1; // Explicit late scalar-coverage refusal fixture.
    saveManual(game);
    EXPECT_EQ(current_screen_type, SCREEN_SAVEGAME);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    Blob unchanged;
    serialize(*retainMM8SessionPacket(*pParty), &unchanged);
    EXPECT_EQ(unchanged.str(), receipt.str());
    pParty->activeCharacter().uNumDivineInterventionCastsThisDay = usage;
    game.pressGuiButton("SaveMenu_Cancel");
    game.tick(3);
}

GAME_TEST(MM8Currency, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    loadManual(game);
    EXPECT_EQ(pParty->GetGold(), UINT32_MAX);
    EXPECT_EQ(pParty->GetBankGold(), 0x80000000);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("money.bin").str(), "native currency unknown owner");
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

GAME_TEST(MM8Currency, DISABLED_OffscreenCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(mm8::startupSessionProfile()); // This capture never receives a durable profile.
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_CURRENCY_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createHero(game, CLASS_MM8_KNIGHT);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    // Ten-digit carried, total and bank values exercise the actual top HUD and funds hover surface.
    verifyFundsHover(game, UINT32_MAX, 0x80000000u);
    ASSERT_EQ(pParty->GetGold(), int64_t{UINT32_MAX});
    ASSERT_EQ(pParty->GetBankGold(), int64_t{0x80000000u});
    // Hover was processed through real input above. Park the centered cursor only while drawing, without
    // advancing input or simulation; a cursor-safe point does not fit inside the short funds hover strip.
    const Pointi hoverPosition = mouse->position();
    const std::string hoverText = engine->_statusBar->get();
    RgbaImage frame;
    {
        auto restoreCursor = ScopeGuard([&] { mouse->setPosition(hoverPosition); });
        mouse->setPosition({0, 479});
        frame = drawOffscreenGameFrame(game);
    }
    ASSERT_EQ(mouse->position(), hoverPosition);
    ASSERT_EQ(engine->_statusBar->get(), hoverText);
    ASSERT_EQ(frame.width(), 640);
    ASSERT_EQ(frame.height(), 480);
    writeOffscreenCapture(path, frame);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}
