#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "Utility/ScopeGuard.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"

static void createHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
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
}

static std::vector<int> equipped(const Character &character) {
    // Native item numbers in each equipment slot, 0 for an empty one.
    std::vector<int> result;
    for (ItemSlot slot : allItemSlots()) {
        InventoryConstEntry entry = character.inventory.entry(slot);
        result.push_back(entry ? std::to_underlying(entry->itemId) : 0);
    }
    return result;
}

static std::vector<int> backpack(const Character &character) {
    // Native item numbers in the backpack, in record order.
    std::vector<int> result;
    for (InventoryConstEntry entry : character.inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID)
            result.push_back(std::to_underlying(entry->itemId));
    return result;
}

GAME_TEST(MM8Recruitment, RecruitCarriesRosterRecord) {
    // A recruit joined as a blank character, because new game never read roster.txt.
    createHero(game);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(2).mm8Biography.empty());
    ASSERT_EQ(pParty->pCharacters.rosterAt(2).mm8RosterReceiptBit, 402);
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).mm8RosterReceiptBit, 400);
    auto namesTape = charTapes.custom([](const Character &character) { return character.name; });
    auto classesTape = charTapes.custom([](const Character &character) { return character.classType; });
    auto levelsTape = charTapes.custom([](const Character &character) { return static_cast<int>(character.uLevel); });
    auto equippedTape = charTapes.custom(&equipped);
    auto backpackTape = charTapes.custom(&backpack);
    test.startTaping();

    EvtInterpreter interpreter;
    EvtInstruction recruit(EVENT_Add);
    recruit.data.variable_descr.type = VAR_MM8_Players;
    recruit.data.variable_descr.value = 2; // Fredrick Talimere.
    EXPECT_EQ(interpreter.executeInstruction(recruit).type, EVT_FLOW_NEXT);
    game.tick();

    EXPECT_EQ(namesTape.back(), std::vector<std::string>({"ari", "Fredrick Talimere"}));
    EXPECT_EQ(classesTape.back(), std::vector<Class>({CLASS_MM8_KNIGHT, CLASS_MM8_CLERIC}));
    EXPECT_EQ(levelsTape.back(), std::vector<int>({1, 5}));
    // Mace, shield, chain mail, cloak and boots go into their slots, the ring into the first ring slot.
    EXPECT_EQ(equippedTape.back()[1], std::vector<int>({99, 66, 0, 89, 0, 0, 123, 0, 132, 0, 139, 0, 0, 0, 0, 0}));
    EXPECT_EQ(backpackTape.back()[1], std::vector<int>({225, 226, 745, 618})); // Potions, a message scroll and a power stone.
}

static void talkToRosterRecruit(EngineController &game) {
    // The initial first map has no actor linked to recruit NPC 451. Bind an existing friendly actor to that
    // native NPC as a surface fixture. The recruitment topic, roster record, click and confirmation stay real.
    auto actor = std::ranges::find(pActors, 451, &Actor::npcId);
    if (actor == pActors.end()) {
        actor = std::ranges::find_if(pActors, [](const Actor &candidate) {
            return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.aiState == Standing;
        });
        ASSERT_NE(actor, pActors.end());
        actor->npcId = 451;
    }
    ASSERT_NE(actor, pActors.end());
    game.teleportTo(engine->_currentLoadedMapId, actor->pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(actor->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 451);
}

static void pressNpcTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string buttonId;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            buttonId = button->id;
    ASSERT_FALSE(buttonId.empty()) << std::to_underlying(topic);
    game.pressGuiButton(buttonId);
    game.tick();
}

static std::vector<size_t> rosterIds() {
    std::vector<size_t> result;
    for (size_t i = 0; i < pParty->pCharacters.size(); ++i)
        result.push_back(pParty->pCharacters.rosterIdAt(i));
    return result;
}

GAME_TEST(MM8Recruitment, DialogueJoinsTheExistingRosterRecord) {
    createHero(game);
    Character &recruit = pParty->pCharacters.rosterAt(2);
    recruit.health = 7; // A previously changed record must not be re-created from roster.txt when hired.
    const auto initialEquipment = equipped(recruit);
    const auto initialBackpack = backpack(recruit);
    const auto initialGold = pParty->GetGold();
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MM8_RECRUIT_OFFER);
    EXPECT_EQ(current_npc_text, pNPCTopics[201].pText);
    auto rosterTape = tapes.custom(&rosterIds);
    test.startTaping();
    game.tick();
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    test.stopTaping();
    EXPECT_EQ(rosterTape, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 2}));
    EXPECT_EQ(pParty->pCharacters[1].health, 7);
    EXPECT_EQ(equipped(pParty->pCharacters[1]), initialEquipment);
    EXPECT_EQ(backpack(pParty->pCharacters[1]), initialBackpack);
    EXPECT_EQ(pParty->GetGold(), initialGold);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
}

GAME_TEST(MM8Recruitment, DialogueDeclineRegistersWithoutJoining) {
    createHero(game);
    const auto initialGold = pParty->GetGold();
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_EQ(pParty->GetGold(), initialGold);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
}

GAME_TEST(MM8Recruitment, DeclinedRegistrationIsNotALegacyFollowerWhenGroundGoldIsPickedUp) {
    createHero(game);
    Character *retained = &pParty->pCharacters.rosterAt(2);
    retained->health = 7;
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
    ASSERT_TRUE(pNPCStats->pNPCData[451].Hired());
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    ASSERT_EQ(rosterIds(), std::vector<size_t>({0}));
    game.goToGame();
    EXPECT_EQ(pParty->CountHirelings(), 0);
    EXPECT_EQ(pParty->cNonHireFollowers, 0);
    FlatHirelings followers;
    followers.Prepare();
    EXPECT_EQ(followers.Size(), 0u);
    for (NpcProfession profession : {NPC_PROFESSION_NONE, NPC_PROFESSION_BANKER, NPC_PROFESSION_FACTOR, NPC_PROFESSION_PIRATE})
        EXPECT_FALSE(CheckHiredNPCSpeciality(profession));
    // This pile is only120 units ahead, below eye level. Look down so its actual pick lies inside the world
    // viewport rather than behind the bottom HUD; the NPC offer/decline and gold click remain ordinary input.
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0, -30);
    Item gold;
    mm8::setItemIdIntoNull(&gold, static_cast<ItemId>(187));
    gold.goldAmount = 137;
    ASSERT_EQ(pItemTable->items[gold.itemId].type, ITEM_TYPE_GOLD);
    SpriteObject object;
    object.spriteId = pItemTable->items[gold.itemId].spriteId;
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
    object.vPosition = pParty->pos + Vec3f(120, 0, 24);
    object.containing_item = gold;
    const int sprite = object.Create(0, 0, 0, 0);
    ASSERT_GE(sprite, 0);
    const auto before = pParty->GetGold();
    game.tick();
    ASSERT_NE(pSpriteObjects[sprite].uObjectDescID, 0); // Distinguish a removed ground object from a visibility failure.
    game.pointMouseAtSprite(sprite);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), before + 137);
    EXPECT_EQ(pSpriteObjects[sprite].uObjectDescID, 0);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), before + 137);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(&pParty->pCharacters.rosterAt(2), retained);
    EXPECT_EQ(retained->health, 7);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
}

GAME_TEST(MM8Recruitment, EscapeFromOfferLeavesRegistrationUnchanged) {
    createHero(game);
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(402)]);
    ASSERT_FALSE(pNPCStats->pNPCData[451].Hired());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_FALSE(pNPCStats->pNPCData[451].Hired());
}

GAME_TEST(MM8Recruitment, ReopenedDialogueRejectsAStaleConfirmation) {
    createHero(game);
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    talkToRosterRecruit(game);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(DIALOGUE_MM8_RECRUIT_JOIN), 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    // Simulate a delayed message from the previous offer. The reopened dialogue has not offered recruitment yet.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectNPCDialogueOption, std::to_underlying(DIALOGUE_MM8_RECRUIT_JOIN), 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_FALSE(pNPCStats->pNPCData[451].Hired());
    EXPECT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MAIN);
}

GAME_TEST(MM8Recruitment, DialogueFullPartyPreservesInactiveRecord) {
    createHero(game);
    // The fixture fills every slot before speaking. The ordinary confirmation must refuse a sixth member.
    const std::array<size_t, 5> fullParty = {0, 3, 4, 5, 6};
    pParty->pCharacters.setActiveRosterIds(fullParty);
    for (int i = 1; i < fullParty.size(); ++i)
        GameUI_ReloadPlayerPortraits(i, pParty->pCharacters[i].uCurrentFace);
    Character &recruit = pParty->pCharacters.rosterAt(2);
    recruit.health = 9;
    const auto initialEquipment = equipped(recruit);
    const auto initialBackpack = backpack(recruit);
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    EXPECT_EQ(rosterIds(), std::vector<size_t>(fullParty.begin(), fullParty.end()));
    EXPECT_EQ(recruit.health, 9);
    EXPECT_EQ(equipped(recruit), initialEquipment);
    EXPECT_EQ(backpack(recruit), initialBackpack);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
}

GAME_TEST(MM8Recruitment, DialogueDuplicateDoesNotAddAnotherSlot) {
    createHero(game);
    const std::array<size_t, 2> members = {0, 2};
    pParty->pCharacters.setActiveRosterIds(members);
    GameUI_ReloadPlayerPortraits(1, pParty->pCharacters[1].uCurrentFace);
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    EXPECT_EQ(rosterIds(), std::vector<size_t>(members.begin(), members.end()));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
}

GAME_TEST(MM8Recruitment, DialogueTurnBasedRefusalKeepsParty) {
    const bool oldTurnBasedHiring = engine->config->gameplay.FixMM8TurnBasedHiring.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TurnBasedHiring.setValue(oldTurnBasedHiring));
    engine->config->gameplay.FixMM8TurnBasedHiring.setValue(false);
    createHero(game);
    talkToRosterRecruit(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    // Model a mode change after the offer opens. Confirmation must recheck it, rather than trusting offer-time state.
    game.runGameRoutine([] {
        pTurnEngine->Start();
        pParty->bTurnBasedModeOn = true;
    });
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    game.runGameRoutine([] {
        pParty->bTurnBasedModeOn = false;
        pTurnEngine->End(false);
    });
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
}

GAME_TEST(MM8Recruitment, ConfirmationLeavesTheHeldItemAndFullPacksAlone) {
    // Confirming a recruit, whether the recruit joins or a full party refuses, must leave the held item on the
    // cursor and every pack as it was, and register the recruit at the Inn.
    for (bool fullParty : {false, true}) {
        SCOPED_TRACE(fullParty);
        game.goToMainMenu();
        createHero(game);
        const std::vector<size_t> members = fullParty ? std::vector<size_t>{0, 3, 4, 5, 6} : std::vector<size_t>{0};
        pParty->pCharacters.setActiveRosterIds(members);
        for (size_t i = 1; i < members.size(); ++i)
            GameUI_ReloadPlayerPortraits(i, pParty->pCharacters[i].uCurrentFace);
        Item filler;
        for (int native = 2; native < 500; ++native) {
            Item candidate;
            mm8::setItemIdIntoNull(&candidate, static_cast<ItemId>(native), 1);
            if (candidate.type() != ITEM_TYPE_GOLD && candidate.inventorySize() == Sizei(1, 1)) {
                filler = candidate;
                break;
            }
        }
        ASSERT_NE(filler.itemId, ITEM_NULL);
        for (Character &body : pParty->pCharacters) {
            while (body.inventory.tryAdd(filler)) {}
            ASSERT_FALSE(body.inventory.findSpace(filler));
        }
        Item held;
        mm8::setItemIdIntoNull(&held, static_cast<ItemId>(1));
        game.runGameRoutine([&] { pParty->setHoldingItem(held); });
        talkToRosterRecruit(game);
        pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
        auto rosterTape = tapes.custom(&rosterIds);
        auto cursorTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto packsTape = tapes.custom([members] {
            std::vector<std::vector<int>> result;
            for (size_t id : members)
                result.push_back(backpack(pParty->pCharacters.rosterAt(id)));
            result.push_back(backpack(pParty->pCharacters.rosterAt(2)));
            return result;
        });
        auto groundTape = tapes.mapItemCount();
        auto registeredTape = tapes.questBit(static_cast<QuestBit>(402));
        test.startTaping();
        game.tick();

        pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
        test.stopTaping();

        EXPECT_EQ(rosterTape, fullParty ? tape(members) : tape(members, std::vector<size_t>{0, 2}));
        EXPECT_EQ(cursorTape, tape(held.itemId));
        EXPECT_EQ(packsTape.size(), 1u);
        EXPECT_EQ(groundTape.size(), 1u);
        EXPECT_EQ(registeredTape, tape(false, true));
    }
}

GAME_TEST(MM8Recruitment, HouseDialogueUsesTheSameRosterOffer) {
    createHero(game);
    // Place the native recruit at the first-map alchemist to exercise the resident UI independently of street talk.
    // Only the house assignment is a fixture. Entry, resident selection, offer and acceptance use input.
    pNPCStats->pNPCData[451].house = static_cast<HouseId>(42);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(5688, 9168, 736), 180);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[451], &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
    game.tick();
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(current_npc_text, pNPCTopics[201].pText);
    // An old street confirmation must not cast this house's plain GUIWindow to GUIWindow_Dialogue.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectNPCDialogueOption, std::to_underlying(DIALOGUE_MM8_RECRUIT_JOIN), 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(402)]);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2}));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(std::ranges::find(houseNpcs, &pNPCStats->pNPCData[451], &HouseNpcDesc::npc), houseNpcs.end());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

static void enterNativeRecruitHouse(EngineController &game, HouseId house) {
    const auto door = std::ranges::find_if(pOutdoor->faces, [house](const BLVFace &face) {
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.hasEvent(face.eventId))
            return false;
        return std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
        });
    });
    ASSERT_NE(door, pOutdoor->faces.end());
    const Vec3f center = door->boundingBox.center();
    const Vec3f approach = center + door->facePlane.normal * 220;
    const Vec2f delta = center.xy() - approach.xy();
    game.teleportTo(engine->_currentLoadedMapId, approach, TrigLUT.atan2(delta.x, delta.y) * 90 / 512);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
}

static void selectNativeHouseResident(EngineController &game, int npc) {
    const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npc]);
}

static void exitNativeRecruitHouse(EngineController &game) {
    for (int i = 0; i < 4 && current_screen_type == SCREEN_HOUSE; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static int nativeDeliveryItemCount() {
    int result = pParty->pPickedItem.itemId == static_cast<ItemId>(617);
    for (const Character &character : pParty->pCharacters)
        for (InventoryConstEntry entry : character.inventory.entries())
            result += entry->itemId == static_cast<ItemId>(617);
    return result;
}

GAME_TEST(MM8Recruitment, NativeFirstMapDeliveryUnlocksRecruitment) {
    createHero(game);
    const int initialDeliveryItems = nativeDeliveryItemCount();
    // Both residents, their houses and the delivery topic changes come from the original first-map scripts.
    // No quest bits, items, NPC placements, topics or membership are injected for this route.
    enterNativeRecruitHouse(game, static_cast<HouseId>(173));
    selectNativeHouseResident(game, 1);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2); // The native conversation reveals its delivery topic.
    ASSERT_EQ(pNPCStats->pNPCData[1].dialogue_2_evt_id, 21);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2); // Accept the delivery and receive its item.
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(617));
    EXPECT_EQ(nativeDeliveryItemCount(), initialDeliveryItems + 1);
    ASSERT_EQ(pNPCStats->pNPCData[32].dialogue_3_evt_id, 12);
    exitNativeRecruitHouse(game); // Ordinary house exit puts the received item in the hero's inventory.
    ASSERT_TRUE(pParty->hasItem(static_cast<ItemId>(617)));
    EXPECT_EQ(nativeDeliveryItemCount(), initialDeliveryItems + 1);

    enterNativeRecruitHouse(game, static_cast<HouseId>(237));
    selectNativeHouseResident(game, 32);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3); // Hand in the delivered item through the authored quest topic.
    ASSERT_EQ(pNPCStats->pNPCData[32].dialogue_3_evt_id, 602);
    // Native global event12 changes quest bits7/8 and unlocks recruitment without removing the delivered message.
    EXPECT_EQ(nativeDeliveryItemCount(), initialDeliveryItems + 1);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3);
    EXPECT_EQ(current_npc_text, pNPCTopics[201].pText);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2}));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(pNPCStats->pNPCData[32].Hired());
    EXPECT_EQ(std::ranges::find(houseNpcs, &pNPCStats->pNPCData[32], &HouseNpcDesc::npc), houseNpcs.end());
    if (current_screen_type == SCREEN_HOUSE)
        exitNativeRecruitHouse(game);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

static std::vector<std::string> dragonInitialInventorySignature(const CharacterInventory &inventory) {
    std::vector<std::string> result;
    for (const auto entry : inventory.entries()) {
        const Recti rectangle = entry.geometry();
        std::string signature = fmt::format("{}:{}:{},{},{},{}:{}:{}:", entry.index(), std::to_underlying(entry.zone()),
            rectangle.x, rectangle.y, rectangle.w, rectangle.h, std::to_underlying(entry.slot()), std::to_underlying(entry->itemId));
        signature += fmt::format("{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:", entry->potionPower, entry->goldAmount,
            entry->standardEnchantment ? std::to_underlying(*entry->standardEnchantment) : -1,
            entry->standardEnchantmentStrength, std::to_underlying(entry->specialEnchantment), entry->numCharges,
            entry->maxCharges, std::to_underlying(entry->flags), entry->lichJarCharacterIndex, entry->chestRerollSource,
            entry->enchantmentExpirationTime.ticks());
        if (entry->mm8RawRecord) {
            const auto bytes = entry->mm8RawRecord->bytes();
            signature.append(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        }
        result.push_back(std::move(signature));
    }
    return result;
}

GAME_TEST(MM8Recruitment, AuthoredDragonKeepsItsInitialLoadoutAndOpensItsNativeFirstSchool) {
    createHero(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(rosterIds(), std::vector<size_t>({0}));
    auto &dragon = pParty->pCharacters.rosterAt(8);
    Character *const body = &dragon;
    const auto binding = pParty->pCharacters.mm8BindingForRoster(8);
    ASSERT_EQ(binding.rosterIndex, 8u);
    ASSERT_FALSE(binding.instanceId.empty());
    const auto protagonistItems = dragonInitialInventorySignature(pParty->pCharacters.rosterAt(0).inventory);
    const auto name = dragon.name;
    const auto identity = mm8::characterClassIdentity(dragon);
    ASSERT_EQ(identity.nativeShadow, 14);
    ASSERT_FALSE(identity.form);
    ASSERT_FALSE(dragon.mm8Appearance);
    ASSERT_EQ(dragon.uCurrentFace, 24);
    ASSERT_EQ(dragon.uVoiceID, 24);
    ASSERT_EQ(dragon.uLevel, 5);
    ASSERT_EQ(dragon.mm8RosterReceiptBit, 408);
    ASSERT_EQ(dragon.health, dragon.GetMaxHealth());
    ASSERT_EQ(dragon.mana, dragon.GetMaxMana());
    // Literal original roster8 ranks. All ten learned skills are novice, including Dragon rank2; these are not
    // protagonist creation defaults or a fixture that assigns class/skills/items/spells after initialization.
    const std::array<int, 39> expectedRanks = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 0, 1, 1, 2, 2, 0, 0, 0, 1, 0, 0, 2, 2};
    const auto expectAuthored = [&] {
        ASSERT_EQ(&pParty->pCharacters.rosterAt(8), body);
        const auto &current = pParty->pCharacters.mm8BindingForRoster(8);
        EXPECT_EQ(current.instanceId, binding.instanceId);
        EXPECT_EQ(current.definitionId, binding.definitionId);
        EXPECT_EQ(current.definitionVersion, binding.definitionVersion);
        EXPECT_EQ(current.rosterIndex, binding.rosterIndex);
        EXPECT_EQ(mm8::characterClassIdentity(dragon), identity);
        EXPECT_EQ(dragon.name, name);
        EXPECT_EQ(dragon.uCurrentFace, 24);
        EXPECT_EQ(dragon.uVoiceID, 24);
        EXPECT_EQ(dragon.uLevel, 5);
        for (int native = 0; native < 39; ++native) {
            SCOPED_TRACE(native);
            const auto expected = expectedRanks[native] ? CombinedSkillValue::novice(expectedRanks[native]) : CombinedSkillValue::none();
            EXPECT_EQ(dragon.getSkillValue(*mm8::engineSkill(native)), expected);
        }
        EXPECT_EQ(std::ranges::count(dragon.bHaveSpell, true), 0);
        EXPECT_EQ(std::ranges::count(dragon.mm8KnownSpells, true), 1);
        EXPECT_TRUE(dragon.knowsSpell(SPELL_DRAGON_FEAR)); // Original native known byte122, not123 or a new taught book.
        std::vector<int> equipment;
        for (int item : equipped(dragon))
            if (item)
                equipment.push_back(item);
        std::ranges::sort(equipment);
        EXPECT_EQ(equipment, std::vector<int>({138, 139, 140, 148}));
        auto pack = backpack(dragon);
        std::ranges::sort(pack);
        EXPECT_EQ(pack, std::vector<int>({180, 181, 182, 225, 226, 229}));
        EXPECT_EQ(dragon.inventory.size(), 10u);
        for (const auto entry : dragon.inventory.entries())
            EXPECT_TRUE(entry->IsIdentified()) << std::to_underlying(entry->itemId);
    };
    ASSERT_NO_FATAL_FAILURE(expectAuthored());
    const auto items = dragonInitialInventorySignature(dragon.inventory);
    EXPECT_EQ(dragon.mm8SpellbookPage, 11); // Safe current-source red: original496B6C initializes raw1C44 to11.

    // Declared dialogue surface only, matching existing native recruitment controls. The original NPC457/topic608
    // and untouched roster8 remain authoritative; no natural dungeon access, quest or campaign claim is made.
    ASSERT_EQ(pNPCStats->pNPCData[457].dialogue_1_evt_id, 608);
    auto actor = std::ranges::find_if(pActors, [](const Actor &candidate) {
        return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.aiState == Standing;
    });
    ASSERT_NE(actor, pActors.end());
    actor->npcId = 457;
    game.teleportTo(engine->_currentLoadedMapId, actor->pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(actor->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 457);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MM8_RECRUIT_OFFER);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    ASSERT_EQ(rosterIds(), std::vector<size_t>({0, 8}));
    ASSERT_NO_FATAL_FAILURE(expectAuthored());
    EXPECT_EQ(dragonInitialInventorySignature(dragon.inventory), items);
    EXPECT_EQ(dragonInitialInventorySignature(pParty->pCharacters.rosterAt(0).inventory), protagonistItems);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(408)]);
    EXPECT_TRUE(pNPCStats->pNPCData[457].Hired());
    for (int attempt = 0; attempt < 4 && current_screen_type == SCREEN_NPC_DIALOGUE; ++attempt) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressGuiButton("Game_Character2");
    game.tick(2);
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
    ASSERT_EQ(&pParty->activeCharacter(), body);
    EXPECT_EQ(dragon.mm8SpellbookPage, 11);
    // No prior Inn spell inspection or manual page change is allowed to repair the initial field in this witness.
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    EXPECT_EQ(dragon.mm8SpellbookPage, 11);
    const auto button = [&](std::string_view id) -> GUIButton * {
        const auto &buttons = pGUIWindow_CurrentMenu->vButtons;
        const auto found = std::ranges::find(buttons, id, &GUIButton::id);
        return found == buttons.end() ? nullptr : *found;
    };
    EXPECT_NE(button("SpellBook_School11"), nullptr);
    EXPECT_EQ(button("SpellBook_School0"), nullptr);
    GUIButton *const fear = button("SpellBook_Spell0");
    ASSERT_NE(fear, nullptr);
    EXPECT_EQ(fear->msg, UIMSG_SelectSpell);
    EXPECT_EQ(fear->msg_param, std::to_underlying(SPELL_DRAGON_FEAR));
    EXPECT_EQ(button("SpellBook_Spell1"), nullptr);
    ASSERT_NO_FATAL_FAILURE(expectAuthored());
    EXPECT_EQ(dragonInitialInventorySignature(dragon.inventory), items);
    EXPECT_EQ(dragonInitialInventorySignature(pParty->pCharacters.rosterAt(0).inventory), protagonistItems);
}
