#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "Utility/ScopeGuard.h"
#include "MM8ChestTestHelpers.h"
#include "MM8CreationTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Data/AwardEnumFunctions.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/MM8Spellbook.h"
#include "GUI/UI/Houses/MM8InnLayout.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/Memory/Blob.h"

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

static void enterNativeRecruitHouse(EngineController &game, HouseId house) {
    SCOPED_TRACE(fmt::format("house={}", std::to_underlying(house)));
    std::string attempts;
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.hasEvent(face.eventId))
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        Vec3f approach = center + face.facePlane.normal * 220;
        // Aim from the camera at the door's centre, rather than placing the party's feet at its centre.
        approach.z -= pParty->eyeLevel;
        const Vec2f delta = center.xy() - approach.xy();
        game.teleportTo(engine->_currentLoadedMapId, approach, TrigLUT.atan2(delta.x, delta.y) * 90 / 512);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_GAME) {
            try {
                game.pointMouseAtFace(faceId);
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
            } catch (const std::exception &error) {
                attempts += fmt::format(" face={} event={} picking={};", faceId, face.eventId, error.what());
            }
        }
        if (current_screen_type == SCREEN_HOUSE) {
            ASSERT_EQ(window_SpeakInHouse->houseId(), house);
            return;
        }
        attempts += fmt::format(" face={} event={} center=({},{},{}) normal=({},{},{}) screen={};",
            faceId, face.eventId, center.x, center.y, center.z, face.facePlane.normal.x,
            face.facePlane.normal.y, face.facePlane.normal.z, std::to_underlying(current_screen_type));
    }
    FAIL() << "No authored door entered house: " << attempts;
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

static void recruitFixture(int roster) {
    EvtInstruction add(EVENT_Add);
    add.data.variable_descr.type = VAR_MM8_Players;
    add.data.variable_descr.value = roster;
    EXPECT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT);
}

static bool innButton(std::string_view id) {
    return std::ranges::any_of(window_SpeakInHouse->vButtons, [id](const GUIButton *button) { return button->id == id; });
}

static GUIButton *findInnButton(std::string_view id) {
    const auto found = std::ranges::find(window_SpeakInHouse->vButtons, id, &GUIButton::id);
    if (found == window_SpeakInHouse->vButtons.end()) {
        ADD_FAILURE() << id;
        return nullptr;
    }
    return *found;
}

static unsigned innAction(std::string_view id) {
    for (const GUIButton *button : window_SpeakInHouse->vButtons)
        if (button->id == id)
            return button->msg_param;
    ADD_FAILURE() << id;
    return 0;
}

static void dismissSelected(EngineController &game) {
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
}

static std::vector<std::string> inventorySignature(const CharacterInventory &inventory) {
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

static void transferBackingFixtureThroughInput(EngineController &game, Character *source) {
    // Inventory-only synthetic provenance after ordinary authored recruitment. This is not native-save import.
    source->inventory.clear();
    MM8ItemRecord raw;
    raw.setRawDword(MM8ItemDword::NUMBER, 1);
    raw.setRawByte(MM8ItemByte::MAX_CHARGES, 13);
    raw.setRawByte(MM8ItemByte::OWNER, 91);
    raw.setRawByte(MM8ItemByte::PADDING, 0xA5);
    Item marked;
    applyMM8ItemFields(raw, {ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED}, &marked);
    ASSERT_TRUE(source->inventory.tryAdd(Pointi(0, 0), marked, InventoryItemGeometry{marked.itemId, marked.inventorySize()}));
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // Inventory opens from a queued keyboard action on the following frame.
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33)); // Native backpack cell (0,0), via inventory click routing.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, marked.itemId);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::OWNER), 91);
    game.pressGuiButton("Game_Character1");
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(source->inventory.size(), 0);
    int markedItems = 0;
    for (const auto entry : pParty->pCharacters[0].inventory.entries()) {
        ASSERT_TRUE(entry->mm8RawRecord);
        if (entry->mm8RawRecord->rawByte(MM8ItemByte::OWNER) != 91 || entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) != 0xA5)
            continue;
        ++markedItems;
        EXPECT_EQ(entry->itemId, marked.itemId);
        EXPECT_EQ(entry->maxCharges, 13);
    }
    EXPECT_EQ(markedItems, 1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static std::vector<std::string> innOfferNames() {
    std::vector<std::string> result;
    if (window_SpeakInHouse && window_SpeakInHouse->houseId() == static_cast<HouseId>(185))
        for (const GUIButton *button : window_SpeakInHouse->vButtons)
            if (button->id.starts_with("MM8Inn_Offer"))
                result.push_back(button->label);
    return result;
}

static int npcSpeaker() {
    return current_screen_type == SCREEN_NPC_DIALOGUE ? speakingNpcId : 0;
}

static void enterTemple(EngineController &game) {
    // Walks into the Abandoned Temple on Dagger Wound Island and leaves whatever greets the party open.
    standAtEventFace(game, 501);
    pressSpace(game);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
}

static void hireInnOffer(EngineController &game, int row) {
    game.pressGuiButton(fmt::format("MM8Inn_Offer{}", row));
    game.tick();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
}

static void nativeRecruitDismissAndRehire(EngineController &game, const char *capture = nullptr, bool transferFixture = false) {
    createHero(game);
    // Original first-map doors, topics and delivery unlock; no membership, item or receipt fixtures.
    enterNativeRecruitHouse(game, static_cast<HouseId>(173));
    selectNativeHouseResident(game, 1);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2);
    exitNativeRecruitHouse(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(237));
    selectNativeHouseResident(game, 32);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    if (current_screen_type == SCREEN_HOUSE)
        exitNativeRecruitHouse(game);
    ASSERT_EQ(rosterIds(), std::vector<size_t>({0, 2}));
    Character *record = &pParty->pCharacters[1];
    record->health = 17;
    record->mana = 11;
    if (transferFixture) {
        transferBackingFixtureThroughInput(game, record);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
    }
    const auto items = inventorySignature(record->inventory);
    const auto heroItems = inventorySignature(pParty->pCharacters[0].inventory);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    EXPECT_FALSE(std::ranges::any_of(window_SpeakInHouse->vButtons, [record](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == record->name;
    })); // An active member is not an Inn offer; other native recruits may already be registered.
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2})); // First click only asks.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE); // Escape cancels the confirmation.
    dismissSelected(game);
    ASSERT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_EQ(&pParty->pCharacters.rosterAt(2), record);
    EXPECT_EQ(record->health, 17);
    EXPECT_EQ(record->mana, 11);
    EXPECT_EQ(inventorySignature(record->inventory), items);
    EXPECT_EQ(inventorySignature(pParty->pCharacters[0].inventory), heroItems);
    EXPECT_FALSE(innButton("MM8Inn_Dismiss")); // Native first/last occupied slot restriction.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectCharacter, 4, 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [record](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == record->name;
    });
    ASSERT_NE(offer, window_SpeakInHouse->vButtons.end());
    const std::string offerId = (*offer)->id;
    game.pressGuiButton(offerId);
    game.tick();
    if (capture) {
        ASSERT_TRUE(isOffscreenCapturePath(capture));
        writeOffscreenCapture(capture, drawOffscreenGameFrame(game, true));
    }
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2}));
    EXPECT_EQ(&pParty->pCharacters[1], record);
    EXPECT_EQ(record->health, 17);
    EXPECT_EQ(record->mana, 11);
    EXPECT_EQ(inventorySignature(record->inventory), items);
    EXPECT_EQ(inventorySignature(pParty->pCharacters[0].inventory), heroItems);
    exitNativeRecruitHouse(game);
}

static void enterInspectionFixture(EngineController &game, bool doubleClick = false, std::string_view firstLineEnding = "\n") {
    createHero(game);
    pParty->_questBits.set(static_cast<QuestBit>(401));
    auto &member = pParty->pCharacters.rosterAt(1);
    member.name = "Retained recruit";
    member._stats[ATTRIBUTE_MIGHT] = 43;
    member.uSkillPoints = 15;
    member.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    member.mm8Biography.clear();
    for (int line = 0; line < 30; ++line)
        member.mm8Biography += fmt::format("History row {:02}{}", line, line == 0 ? firstLineEnding : "\n");
    member.mm8Biography += "End of retained biography.";
    member.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(2));
    member.setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(2));
    member.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(3, MASTERY_EXPERT));
    member.setSpellKnown(*mm8::engineSpell(1));
    member.setSpellKnown(*mm8::engineSpell(122));
    for (AwardId award : allAwards())
        if (!pAwards[award].pText.empty()) {
            member._achievedAwardsBits.set(award);
            break;
        }
    member.inventory.clear();
    MM8ItemRecord raw;
    raw.setRawDword(MM8ItemDword::NUMBER, 1);
    raw.setRawByte(MM8ItemByte::OWNER, 91);
    raw.setRawByte(MM8ItemByte::PADDING, 0xA5);
    Item item;
    applyMM8ItemFields(raw, {ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED}, &item);
    ASSERT_TRUE(member.inventory.tryAdd(Pointi(0, 0), item, InventoryItemGeometry{item.itemId, item.inventorySize()}));
    pParty->pCharacters[0].inventory.clear();
    recruitFixture(2); // A different occupied member makes an accidental active-slot lookup observable.
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    game.pressGuiButton("MM8Inn_Offer1");
    game.tick();
    if (doubleClick) {
        game.doubleClickGuiButton("MM8Inn_Offer1");
    } else {
        game.pressGuiButton("MM8Inn_Inspect");
    }
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
}

GAME_TEST(MM8Inn, DoubleClickOpensTheRetainedRecordWithoutHiringIt) {
    enterInspectionFixture(game, true);
    auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    ASSERT_NE(record, nullptr);
    ASSERT_NE(record->displayedCharacter(), nullptr);
    EXPECT_EQ(record->displayedCharacter()->name, "Retained recruit");
    EXPECT_EQ(rosterIds(), (std::vector<size_t>{0, 2}));
}

GAME_TEST(MM8Inn, RetainedBiographyDrawsOneLineBreakForCrLf) {
    // Windows line endings inserted an extra blank row into a retained recruit's biography.
    auto &fix = engine->config->gameplay.FixMM8BiographyLineBreaks;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(enterInspectionFixture(game, false, "\r\n"));
        auto text = tapes.drawnTexts();
        auto biography = tapes.custom([] { return pParty->pCharacters.rosterAt(1).mm8Biography.starts_with("History row 00\r\n"); });
        test.startTaping();
        game.tick();
        game.pressGuiButton("MM8Inspect_Biography");
        game.tick();
        std::vector<std::string> rows;
        for (const auto &line : text.back())
            if (line.position.x == 16 && line.position.y >= 64 && line.position.y < 326)
                rows.push_back(line.text);
        ASSERT_GE(rows.size(), 3u);
        EXPECT_EQ((std::vector<std::string>{rows[0], rows[1], rows[2]}),
            fixed ? tape<std::string>("History row 00", "History row 01", "History row 02") : tape<std::string>("History row 00", "", "History row 01"));
        EXPECT_EQ(biography, tape(true));
        test.stopTaping();
    }
}

GAME_TEST(MM8Inn, ExitButtonHighlightsWhenHovered) {
    // The Inn exit did not highlight when hovered.
    createHero(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    auto &fix = engine->config->gameplay.FixMM8InnButtonHover;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    auto quads = tapes.hudQuads();
    auto screen = tapes.screen();
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        fix.setValue(fixed);
        game.moveMouse({0, 0});
        test.startTaping();
        game.tick();
        EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but24u", {520, 450}}));
        game.hoverGuiButton("MM8Inn_Exit");
        game.tick();
        EXPECT_CONTAINS(quads.back(), (DrawnQuad{fixed ? "but24h" : "but24u", {520, 450}}));
        test.stopTaping();
    }
    EXPECT_EQ(screen, tape(SCREEN_HOUSE));
}

GAME_TEST(MM8Inn, RetainedInspectionUsesItsOwnCharacterAndPreservesBothInventoriesAndSelection) {
    enterInspectionFixture(game);
    auto &member = pParty->pCharacters.rosterAt(1);
    const auto memberBefore = member;
    const auto heroBefore = pParty->activeCharacter();
    const auto occupied = rosterIds();
    const auto selected = pParty->activeCharacterIndex();
    const auto retainedItems = inventorySignature(member.inventory);
    const auto activeItems = inventorySignature(pParty->activeCharacter().inventory);
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    test.startTaping();
    game.tick();
    ASSERT_GT(text.size(), 0u);
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
        return line.text.find("Retained rec... the Necromancer") != std::string::npos;
    })); // The Stats header shortens the name to fit the class beside the skill points.
    game.pressButton(BUTTON_RIGHT, {30, 300});
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
        return line.text.starts_with(localization->characterConditionDescription()) &&
            line.text.find(localization->characterConditionName(CONDITION_WEAK)) != std::string::npos;
    }));
    game.releaseButton(BUTTON_RIGHT, {30, 300});
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick(2);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    const auto awards = allAwards();
    const auto retainedAward = std::ranges::find_if(awards, [&](AwardId award) {
        return memberBefore._achievedAwardsBits[award] && !heroBefore._achievedAwardsBits[award] &&
            !pAwards[award].pText.empty();
    });
    ASSERT_NE(retainedAward, awards.end());
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
        return line.text.find("Retained recruit") != std::string::npos;
    }));
    EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &line) {
        return line.text == pAwards[*retainedAward].pText;
    }));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_ClickAwardsUpBtn, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_ClickAwardsDownBtn, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_ClickAwardScrollBar, 0, 0);
    game.tick();
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    engine->_statusBar->clearEvent();
    game.hoverGuiButton("CharacterSkill_1");
    game.tick();
    EXPECT_EQ(engine->_statusBar->get(), localization->skillName(SKILL_SWORD));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SkillUp, std::to_underlying(SKILL_SWORD), 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectCharacter, 0, 0);
    game.tick();
    EXPECT_EQ(member.getSkillValue(SKILL_SWORD), memberBefore.getSkillValue(SKILL_SWORD));
    EXPECT_EQ(pParty->activeCharacter().uSkillPoints, heroBefore.uSkillPoints);
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    engine->_statusBar->clearEvent();
    game.moveMouse({16, 40});
    game.tick();
    for (auto entry : member.inventory.entries()) {
        EXPECT_EQ(engine->_statusBar->get(), entry->GetDisplayName());
        break;
    }
    for (auto entry : member.inventory.entries()) {
        pParty->setHoldingItem(*entry);
        break;
    }
    const auto held = pParty->pPickedItem;
    game.pressAndReleaseButton(BUTTON_LEFT, {16, 40});
    game.tick();
    game.pressAndReleaseButton(BUTTON_RIGHT, {30, 420});
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, held.itemId);
    EXPECT_EQ(pParty->pPickedItem.flags, held.flags);
    game.pressButton(BUTTON_RIGHT, {16, 40});
    game.tick();
    game.releaseButton(BUTTON_RIGHT, {16, 40});
    game.tick();
    game.pressGuiButton("MM8Inspect_Biography");
    game.tick();
    for (int line = 0; line < 40; ++line) {
        game.pressGuiButton("MM8Inspect_BioDown");
        game.tick();
    }
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) { return line.text == "End of retained biography."; }));
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    game.pressGuiButton("MM8Inspect_School11");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick(2);
    EXPECT_EQ(static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get())->displayedCharacter()->mm8SpellbookPage, 0);
    game.pressGuiButton("MM8Inspect_School11");
    game.tick();
    game.pressButton(BUTTON_RIGHT, {60, 300});
    game.tick();
    std::string heading;
    for (const auto &line : titles.back())
        heading += line.text + " ";
    EXPECT_NE(heading.find(localization->skillName(SKILL_DRAGON_ABILITY)), std::string::npos);
    game.releaseButton(BUTTON_RIGHT, {60, 300});
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHARACTERS);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_InventoryLeftClick, 0, 0);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(rosterIds(), occupied);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    EXPECT_EQ(inventorySignature(member.inventory), retainedItems);
    EXPECT_EQ(inventorySignature(pParty->activeCharacter().inventory), activeItems);
    EXPECT_EQ(member._stats, memberBefore._stats);
    EXPECT_EQ(member.mm8Biography, memberBefore.mm8Biography);
    EXPECT_EQ(member.mm8SpellbookPage, memberBefore.mm8SpellbookPage);
    EXPECT_EQ(member.uQuickSpell, memberBefore.uQuickSpell);
    EXPECT_EQ(member._achievedAwardsBits, memberBefore._achievedAwardsBits);
    EXPECT_EQ(member.conditions.get(CONDITION_WEAK), memberBefore.conditions.get(CONDITION_WEAK));
}

GAME_TEST(MM8Inn, UnavailableRetainedInspectionRefusesQueuedActionsAndReturnsToTheInn) {
    // An inspection whose recruit becomes unavailable should show a warning and return to the Inn on Escape.
    enterInspectionFixture(game);
    auto screens = tapes.screen();
    auto houses = tapes.house();
    auto roster = tapes.custom(rosterIds);
    auto messages = tapes.messageBoxes();
    auto preview = tapes.custom([] {
        auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
        return record && record->displayedCharacter();
    });
    auto spellbook = tapes.custom([] {
        auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
        return record && record->inspectionSpellbookOpen();
    });
    test.startTaping();
    game.tick();

    pParty->_questBits.reset(static_cast<QuestBit>(401));
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    EXPECT_EQ(preview, tape(true, false));
    EXPECT_EQ(spellbook, tape(false));
    EXPECT_CONTAINS(messages.flatten(), std::string("This recruit view is no longer current. Press Escape to return to the Inn."));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(screens, tape(SCREEN_CHARACTERS, SCREEN_HOUSE));
    EXPECT_EQ(houses, tape(static_cast<HouseId>(185)));
    EXPECT_EQ(roster, tape(std::vector<size_t>{0, 2}));
}

GAME_TEST(MM8Inn, ReopenedInspectionRejectsNavigationFromThePreviousCharacterWindow) {
    // An unavailable recruit should not open an inspection, and a reopened inspection should ignore old controls.
    enterInspectionFixture(game);
    auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    ASSERT_NE(record, nullptr);
    const auto stale = record->inspectionControlMessage(1);
    auto screens = tapes.screen();
    auto spellbook = tapes.custom([] {
        auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
        return record && record->inspectionSpellbookOpen();
    });
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(screens, tape(SCREEN_CHARACTERS, SCREEN_HOUSE));
    pParty->_questBits.reset(static_cast<QuestBit>(401));
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    ASSERT_EQ(screens, tape(SCREEN_CHARACTERS, SCREEN_HOUSE));

    pParty->_questBits.set(static_cast<QuestBit>(401));
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    ASSERT_EQ(screens, tape(SCREEN_CHARACTERS, SCREEN_HOUSE, SCREEN_CHARACTERS));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MM8InspectControl, stale, 0);
    game.tick();
    EXPECT_EQ(spellbook, tape(false));
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    EXPECT_EQ(spellbook, tape(false, true));
}

GAME_TEST(MM8Inn, ReplacedInspectionResourcesRefuseTheOldPreviewAndControls) {
    // A change of session resources should invalidate the open recruit view and its controls.
    enterInspectionFixture(game);
    auto screens = tapes.screen();
    auto messages = tapes.messageBoxes();
    auto spellbook = tapes.custom([] {
        auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
        return record && record->inspectionSpellbookOpen();
    });
    test.startTaping();
    game.tick();

    auto replacement = creation_test::provider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restoreResources([&] { engine->_mm8SessionResources = std::move(previous); });
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    EXPECT_EQ(spellbook, tape(false));
    EXPECT_CONTAINS(messages.flatten(), std::string("This recruit view is no longer current. Press Escape to return to the Inn."));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(screens, tape(SCREEN_CHARACTERS, SCREEN_HOUSE));
}

GAME_TEST(MM8Inn, RetainedInspectionCanDescribeKnownSpellsWithoutTheirLearnedSchool) {
    enterInspectionFixture(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    auto &member = pParty->pCharacters.rosterAt(1);
    for (int page = 0; page < MM8_SPELLBOOK_PAGE_COUNT; ++page)
        member.setSkillValue(skillForMM8SpellbookPage(page), CombinedSkillValue::none());
    member.setSpellKnown(*mm8::engineSpell(23));
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    game.pressGuiButton("MM8Inspect_School2");
    game.tick();
    auto titles = tapes.titleLines();
    test.startTaping();
    game.pressButton(BUTTON_RIGHT, {453, 334});
    game.tick();
    ASSERT_GT(titles.size(), 0u);
    EXPECT_TRUE(std::ranges::any_of(titles.back(), [](const DrawnLine &line) { return line.text == "N/A"; }));
    EXPECT_EQ(member.getSkillValue(SKILL_WATER), CombinedSkillValue::none());
    EXPECT_TRUE(member.knowsSpell(*mm8::engineSpell(23)));
    EXPECT_EQ(rosterIds(), (std::vector<size_t>{0, 2}));
    game.releaseButton(BUTTON_RIGHT, {453, 334});
    game.tick();
}

GAME_TEST(MM8Inn, DISABLED_RetainedInspectionCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_RETAINED_INSPECTION_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    enterInspectionFixture(game);
    const auto capture = [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    capture("stats");
    for (const auto &[name, button] : std::array{
            std::pair{"skills", "CharacterWindow_Skills"}, std::pair{"inventory", "CharacterWindow_Inventory"},
            std::pair{"awards", "CharacterWindow_Awards"}, std::pair{"biography", "MM8Inspect_Biography"}}) {
        game.pressGuiButton(button);
        game.tick();
        capture(name);
    }
    for (int line = 0; line < 40; ++line) {
        game.pressGuiButton("MM8Inspect_BioDown");
        game.tick();
    }
    capture("biography-end");
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    capture("spell-fire");
    game.pressGuiButton("MM8Inspect_School11");
    game.tick();
    capture("spell-dragon");
    game.pressButton(BUTTON_RIGHT, {60, 300});
    game.tick();
    capture("spell-dragon-hint");
    game.releaseButton(BUTTON_RIGHT, {60, 300});
    game.tick();
}

GAME_TEST(MM8Inn, NativeRecruitDismissAndRehireRetainsRecord) {
    nativeRecruitDismissAndRehire(game);
}

GAME_TEST(MM8Inn, SourceBackingFollowsInputTransferThenNativeDismissAndRehire) {
    nativeRecruitDismissAndRehire(game, nullptr, true);
}

GAME_TEST(MM8Inn, TemplePriestAsksAgainUntilAnsweredThenWaitsAtTheInn) {
    // The Abandoned Temple's priest offers to join on every visit until the party answers. Once declined, the priest
    // waits at the Inn beside the two recruits the first map registers, and the Inn hires the priest.
    for (bool decline : {false, true}) {
        game.goToMainMenu();
        createHero(game);
        auto speakers = tapes.custom(&npcSpeaker);
        auto registered = tapes.questBit(static_cast<QuestBit>(403));
        auto offers = tapes.custom(&innOfferNames);
        auto roster = tapes.custom(&rosterIds);
        test.startTaping();
        enterTemple(game);
        pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
        ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MM8_RECRUIT_OFFER);
        if (decline)
            pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
        game.goToGame();
        travel(game, 501); // The temple's exit to the island.
        enterTemple(game);
        game.goToGame();
        travel(game, 501);
        enterNativeRecruitHouse(game, static_cast<HouseId>(185));
        hireInnOffer(game, 2);
        exitNativeRecruitHouse(game);
        test.stopTaping();
        const std::string first = pParty->pCharacters.rosterAt(1).name;
        const std::string priest = pParty->pCharacters.rosterAt(3).name;
        const std::string seventh = pParty->pCharacters.rosterAt(7).name;
        using Names = std::vector<std::string>;
        if (decline) {
            EXPECT_EQ(speakers, tape(0, 452, 0));
            EXPECT_EQ(registered, tape(false, true));
            EXPECT_EQ(offers, tape(Names{}, Names{first, priest, seventh}, Names{first, seventh}, Names{}));
            EXPECT_EQ(roster, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 3}));
        } else {
            EXPECT_EQ(speakers, tape(0, 452, 0, 452, 0));
            EXPECT_EQ(registered, tape(false));
            EXPECT_EQ(offers, tape(Names{}, Names{first, seventh}, Names{first}, Names{}));
            EXPECT_EQ(roster, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 7}));
        }
    }
}

GAME_TEST(MM8Inn, HouseRecruitDismissedAtTheInnLeavesTheHouseEmptyForGood) {
    // A recruit who joins from a house waits at the Inn once dismissed there, and the house stays empty.
    createHero(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(173));
    selectNativeHouseResident(game, 1);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2); // Takes the delivery that unlocks the recruit.
    exitNativeRecruitHouse(game);
    auto houses = tapes.house();
    auto resident = tapes.custom([] {
        return window_SpeakInHouse && std::ranges::contains(houseNpcs, &pNPCStats->pNPCData[32], &HouseNpcDesc::npc);
    });
    auto offers = tapes.custom(&innOfferNames);
    auto roster = tapes.custom(&rosterIds);
    test.startTaping();
    enterNativeRecruitHouse(game, static_cast<HouseId>(237));
    selectNativeHouseResident(game, 32);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3); // Hands the delivery in.
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    exitNativeRecruitHouse(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    game.pressGuiButton("Game_Character2");
    game.tick();
    dismissSelected(game);
    exitNativeRecruitHouse(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(237));
    exitNativeRecruitHouse(game);
    test.stopTaping();
    const std::string first = pParty->pCharacters.rosterAt(1).name;
    const std::string recruit = pParty->pCharacters.rosterAt(2).name;
    const std::string seventh = pParty->pCharacters.rosterAt(7).name;
    using Names = std::vector<std::string>;
    EXPECT_EQ(houses, tape(HOUSE_INVALID, static_cast<HouseId>(237), HOUSE_INVALID, static_cast<HouseId>(185), HOUSE_INVALID,
                           static_cast<HouseId>(237), HOUSE_INVALID));
    EXPECT_EQ(resident, tape(false, true, false));
    EXPECT_EQ(offers, tape(Names{}, Names{first, seventh}, Names{first, recruit, seventh}, Names{}));
    EXPECT_EQ(roster, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 2}, std::vector<size_t>{0}));
}

GAME_TEST(MM8Inn, CaveDragonDeclinedInItsHouseLeavesItForTheInn) {
    // The dragon living in the cave's house offers to join there. Once declined, it leaves the house for the Inn.
    createHero(game);
    const Vec3f island = pParty->pos;
    game.teleportTo(pMapTable->GetMapInfo("d17.blv"), Vec3f(223, -8, 170), 0); // Where the out05 door puts the party.
    auto houses = tapes.house();
    auto resident = tapes.custom([] {
        return window_SpeakInHouse && std::ranges::contains(houseNpcs, &pNPCStats->pNPCData[457], &HouseNpcDesc::npc);
    });
    auto offers = tapes.custom(&innOfferNames);
    auto roster = tapes.custom(&rosterIds);
    test.startTaping();
    standAtEventFace(game, 132);
    pressSpace(game);
    selectNativeHouseResident(game, 457);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
    exitNativeRecruitHouse(game);
    standAtEventFace(game, 132);
    pressSpace(game);
    exitNativeRecruitHouse(game);
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), island, 0);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    exitNativeRecruitHouse(game);
    test.stopTaping();
    const std::string first = pParty->pCharacters.rosterAt(1).name;
    const std::string seventh = pParty->pCharacters.rosterAt(7).name;
    const std::string dragon = pParty->pCharacters.rosterAt(8).name;
    using Names = std::vector<std::string>;
    EXPECT_EQ(houses, tape(HOUSE_INVALID, static_cast<HouseId>(351), HOUSE_INVALID, static_cast<HouseId>(351), HOUSE_INVALID,
                           static_cast<HouseId>(185), HOUSE_INVALID));
    EXPECT_EQ(resident, tape(false, true, false));
    EXPECT_EQ(offers, tape(Names{}, Names{first, seventh, dragon}, Names{}));
    EXPECT_EQ(roster, tape(std::vector<size_t>{0}));
}

GAME_TEST(MM8Inn, ArtifactRecruitAcceptsTheAwardInPlaceOfTheArtifact) {
    // Once the prisoner is registered, the out05 recruit's quest also accepts a hero holding the award the script
    // checks in place of the artifact, and the offer that follows registers the recruit at the Inn when declined.
    createHero(game);
    pParty->_questBits.set(static_cast<QuestBit>(435)); // The prisoner's registration, earned from d20 in the original.
    pParty->pCharacters[0]._achievedAwardsBits.set(static_cast<AwardId>(24));
    game.teleportTo(pMapTable->GetMapInfo("out05.odm"), Vec3f(0, 0, 1000), 0);
    auto topic = tapes.custom([] { return static_cast<int>(pNPCStats->pNPCData[62].dialogue_1_evt_id); });
    auto resident = tapes.custom([] {
        return window_SpeakInHouse && std::ranges::contains(houseNpcs, &pNPCStats->pNPCData[62], &HouseNpcDesc::npc);
    });
    auto registered = tapes.questBit(static_cast<QuestBit>(411));
    auto experience = tapes.totalExperience();
    auto roster = tapes.custom(&rosterIds);
    test.startTaping();
    enterNativeRecruitHouse(game, static_cast<HouseId>(316));
    selectNativeHouseResident(game, 62);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1); // The quest.
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1); // Its hand-in, which the award satisfies.
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * 11].pText);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
    exitNativeRecruitHouse(game);
    test.stopTaping();
    EXPECT_EQ(topic, tape(52, 59, 611));
    EXPECT_EQ(resident, tape(false, true, false));
    EXPECT_EQ(registered, tape(false, true));
    EXPECT_EQ(experience.delta(), 5000);
    EXPECT_EQ(roster, tape(std::vector<size_t>{0}));
}

GAME_TEST(MM8Inn, ResidentHealsAtDawn) {
    // A character left at the Inn kept its wounds and its weakness through every dawn.
    createHero(game);
    completeMM8FirstMapGreeting(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    hireInnOffer(game, 1);
    ASSERT_EQ(rosterIds(), (std::vector<size_t>{0, 1}));
    Character &recruit = pParty->pCharacters.rosterAt(1);
    recruit.health = 1;
    recruit.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    auto texts = tapes.allGUIWindowsText();
    auto days = tapes.custom([] { return pParty->uCurrentDayOfMonth; });
    test.startTaping();
    game.pressGuiButton("Game_Character2");
    game.tick();
    dismissSelected(game);
    game.pressGuiButton("MM8Inn_Offer1");
    game.tick();
    exitNativeRecruitHouse(game);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Cancelling finishes the wait at once.
    game.tick();
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    game.pressGuiButton("MM8Inn_Offer1");
    game.tick();
    test.stopTaping();

    const std::string name = localization->str(LSTR_NAME) + ": " + recruit.name;
    const auto summary = [&](LstrId label) {
        // The lines the Inn shows for the recruit, leaving out frames that show the hero.
        const std::string prefix = localization->str(label) + ": ";
        AccessibleVector<std::string> result;
        for (const auto &frame : texts)
            if (frame.contains(name))
                for (const std::string &text : frame)
                    if (text.starts_with(prefix))
                        result.push_back(text);
        return result.unique();
    };
    const std::string hp = localization->str(LSTR_HP);
    const std::string cond = localization->str(LSTR_COND);
    EXPECT_EQ(days.size(), 2);
    EXPECT_EQ(summary(LSTR_HP), tape(hp + ": 1", fmt::format("{}: {}", hp, recruit.GetMaxHealth())));
    EXPECT_EQ(summary(LSTR_COND), tape(cond + ": " + localization->characterConditionName(CONDITION_WEAK),
                                       cond + ": " + localization->characterConditionName(CONDITION_GOOD)));
}

GAME_TEST(MM8RecruitOfferProfile, DISABLED_WriteProfile) {
    // The temple priest's declined offer must reach an ordinary Save menu save made after leaving the temple.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    auto speakers = tapes.custom(&npcSpeaker);
    auto registered = tapes.questBit(static_cast<QuestBit>(403));
    test.startTaping();
    enterTemple(game);
    pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_1);
    pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
    game.goToGame();
    travel(game, 501); // The temple's exit to the island.
    test.stopTaping();
    EXPECT_EQ(speakers, tape(0, 452, 0));
    EXPECT_EQ(registered, tape(false, true));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    saveClassProfile(game, true);
}

GAME_TEST(MM8RecruitOfferProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the save. The priest no longer greets the party in the temple but waits at the Inn, and
    // hiring the priest there rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    auto speakers = tapes.custom(&npcSpeaker);
    auto offers = tapes.custom(&innOfferNames);
    auto roster = tapes.custom(&rosterIds);
    test.startTaping();
    enterTemple(game);
    travel(game, 501);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    hireInnOffer(game, 2);
    exitNativeRecruitHouse(game);
    test.stopTaping();
    const std::string first = pParty->pCharacters.rosterAt(1).name;
    const std::string priest = pParty->pCharacters.rosterAt(3).name;
    const std::string seventh = pParty->pCharacters.rosterAt(7).name;
    using Names = std::vector<std::string>;
    EXPECT_EQ(speakers, tape(0));
    EXPECT_EQ(offers, tape(Names{}, Names{first, priest, seventh}, Names{first, seventh}, Names{}));
    EXPECT_EQ(roster, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 3}));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8OffscreenFrame, DISABLED_InnCapture) {
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capture = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    nativeRecruitDismissAndRehire(game, capture);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8OffscreenFrame, DISABLED_InnRosterRowsCapture) {
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *directory = std::getenv("MM8_INN_CAPTURE_DIR");
    ASSERT_NE(directory, nullptr);
    createHero(game);
    // Explicit availability fixture for native scrolling and confirmation screens, not a claimed acquisition route.
    for (int roster = 1; roster <= 12; ++roster)
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster));
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    const auto capture = [&](const char *name) {
        const auto path = fmt::format("{}/{}.png", directory, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    capture("native-first-row");
    game.pressGuiButton("MM8Inn_Next");
    game.tick();
    capture("native-scrolled-row");
    game.pressGuiButton("MM8Inn_Offer2");
    game.tick();
    capture("native-selected-recruit");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    capture("native-dismiss-confirmation");
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8Inn, NativeRosterGeometryAndRowScrollingUseTheDisplayedRecruit) {
    createHero(game);
    // Availability fixture supplies more than one visible native roster panel.
    for (int roster = 1; roster <= 12; ++roster)
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster));
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    for (int i = 0; i < 8; ++i) {
        const auto *button = findInnButton(fmt::format("MM8Inn_Offer{}", i + 1));
        ASSERT_NE(button, nullptr);
        EXPECT_EQ(button->rect, Recti(32 + 65 * (i % 2), 46 + 75 * (i / 2), 63, 73));
        EXPECT_EQ(button->label, pParty->pCharacters.rosterAt(i + 1).name);
    }
    ASSERT_NE(findInnButton("Game_Character1"), nullptr);
    EXPECT_EQ(findInnButton("Game_Character1")->rect, Recti(19, 389, 62, 80));
    ASSERT_NE(findInnButton("MM8Inn_Next"), nullptr);
    ASSERT_FALSE(findInnButton("MM8Inn_Next")->vTextures.empty());
    EXPECT_EQ(findInnButton("MM8Inn_Next")->rect.size(), findInnButton("MM8Inn_Next")->vTextures.front()->size());
    ASSERT_NE(findInnButton("MM8Inn_Hire"), nullptr);
    ASSERT_FALSE(findInnButton("MM8Inn_Hire")->vTextures.empty());
    EXPECT_EQ(findInnButton("MM8Inn_Hire")->rect.size(), findInnButton("MM8Inn_Hire")->vTextures.front()->size());
    ASSERT_NE(findInnButton("MM8Inn_Exit"), nullptr);
    ASSERT_FALSE(findInnButton("MM8Inn_Exit")->vTextures.empty());
    EXPECT_EQ(findInnButton("MM8Inn_Exit")->rect.size(), findInnButton("MM8Inn_Exit")->vTextures.front()->size());
    ASSERT_NE(findInnButton("MM8Inn_Inspect"), nullptr);
    EXPECT_EQ(findInnButton("MM8Inn_Inspect")->rect, Recti(192, 340, 112, 24));
    EXPECT_EQ(findInnButton("MM8Inn_Next")->rect.topLeft(), Pointi(8, 324));
    EXPECT_EQ(findInnButton("MM8Inn_Hire")->rect.topLeft(), Pointi(520, 380));
    EXPECT_EQ(findInnButton("MM8Inn_Exit")->rect.topLeft(), Pointi(520, 450));
    const auto occupied = rosterIds();
    const int selected = pParty->activeCharacterIndex();
    game.pressAndReleaseButton(BUTTON_LEFT, {16, 332}); // Native down arrow, rather than a synthetic dialogue call.
    game.tick();
    EXPECT_EQ(findInnButton("MM8Inn_Offer1")->label, pParty->pCharacters.rosterAt(3).name);
    EXPECT_EQ(findInnButton("MM8Inn_Previous")->rect.topLeft(), Pointi(8, 45));
    game.pressAndReleaseButton(BUTTON_LEFT, {110, 70}); // Second card now refers to stable roster record four.
    game.tick();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 4}));
    EXPECT_EQ(selected, 0);
    EXPECT_EQ(occupied, std::vector<size_t>({0}));
}

GAME_TEST(MM8Inn, RosterButtonsHighlightAtTheirNativePixels) {
    // The roster's arrows, Exit and Hire did not highlight under the pointer.
    createHero(game);
    for (int roster = 1; roster <= 12; ++roster)
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster));
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    auto quads = tapes.hudQuads();
    game.moveMouse({0, 0});
    test.startTaping();
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but24u", {520, 450}}));
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"ar_dn_up", {8, 324}}));
    game.moveMouse({557, 461});
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but24h", {520, 450}}));
    game.moveMouse({16, 332});
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"ar_dn_ht", {8, 324}}));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    game.moveMouse({16, 53});
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"ar_up_ht", {8, 45}}));
    game.pressAndReleaseButton(BUTTON_LEFT, {50, 70});
    game.tick();
    game.moveMouse({557, 391});
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but25h", {520, 380}}));
}

GAME_TEST(MM8Inn, NativeSummaryUsesTheRetainedRecruitWithoutChangingActiveSelection) {
    createHero(game);
    pParty->_questBits.set(static_cast<QuestBit>(401));
    Character &member = pParty->pCharacters.rosterAt(1);
    member.health = 17;
    member.mana = 11;
    member.uSkillPoints = 9;
    member.mm8Biography = "Retained recruit biography.";
    const auto items = inventorySignature(member.inventory);
    const auto occupied = rosterIds();
    const int selected = pParty->activeCharacterIndex();
    auto text = tapes.drawnTexts();
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, {50, 70});
    game.tick();
    test.stopTaping();
    ASSERT_GT(text.size(), 0u);
    ASSERT_FALSE(text.back().empty());
    const auto field = [&](LstrId label, std::string value, int x) {
        return std::ranges::any_of(text.back(), [&](const DrawnText &line) {
            return line.position.x == x && line.text == fmt::format("{}: {}", localization->str(label), value);
        });
    };
    EXPECT_TRUE(field(LSTR_NAME, member.name, 192));
    EXPECT_TRUE(field(LSTR_HP, "17", 192));
    EXPECT_TRUE(field(LSTR_SP, "11", 332));
    EXPECT_TRUE(field(LSTR_POINTS, "9", 332));
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) { return line.text == "Retained recruit biography."; }));
    EXPECT_EQ(rosterIds(), occupied);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    EXPECT_EQ(member.health, 17);
    EXPECT_EQ(member.mana, 11);
    EXPECT_EQ(inventorySignature(member.inventory), items);
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(rosterIds(), occupied);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
}

GAME_TEST(MM8Inn, PagesRejectStaleRowsAndHireConfirmations) {
    createHero(game);
    // Availability fixture exercises more offers than the authored early quest path supplies.
    for (int roster = 1; roster <= 12; ++roster)
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster));
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    const unsigned oldRow = innAction("MM8Inn_Offer1");
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, innAction("MM8Inn_Next"), 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, oldRow, 0);
    game.tick();
    EXPECT_FALSE(innButton("MM8Inn_Hire"));
    game.pressGuiButton("MM8Inn_Offer1");
    game.tick();
    const unsigned oldHire = innAction("MM8Inn_Hire");
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, innAction("MM8Inn_Offer2"), 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, oldHire, 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 4}));
    EXPECT_FALSE(innButton("MM8Inn_Hire"));
    exitNativeRecruitHouse(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, oldHire, 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 4}));
    exitNativeRecruitHouse(game);
}

GAME_TEST(MM8Inn, CapacityAndFirstOccupiedSlotAreProtected) {
    createHero(game);
    for (int roster : {2, 3, 4, 5})
        recruitFixture(roster);
    pParty->_questBits.set(static_cast<QuestBit>(406));
    const auto expected = rosterIds();
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    game.pressGuiButton("MM8Inn_Offer1");
    game.tick();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(rosterIds(), expected);
    game.pressGuiButton("Game_Character5");
    game.tick();
    EXPECT_EQ(pParty->activeCharacterIndex(), 4);
    EXPECT_TRUE(innButton("MM8Inn_Dismiss"));
    game.pressGuiButton("Game_Character1");
    game.tick();
    EXPECT_FALSE(innButton("MM8Inn_Dismiss"));
    exitNativeRecruitHouse(game);
    // Script policy can reorder the party; the Inn still protects the new first occupied slot.
    const auto first = mm8::resolveNativeRecruitOffer(600);
    ASSERT_EQ(mm8::dismissRosterMember(*pParty, *first, mm8::RosterActionPolicy::ROSTER_ACTION_EVENT),
        mm8::RosterActionResult::ROSTER_ACTION_DISMISSED);
    const auto newFirst = mm8::resolveNativeRecruitOffer(602);
    EXPECT_EQ(mm8::dismissRosterMember(*pParty, *newFirst, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_FIRST_MEMBER);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({2, 3, 4, 5}));
    const mm8::RecruitCatalog catalog;
    const auto offers = mm8::availableInnRecruits(*pParty, catalog);
    EXPECT_FALSE(std::ranges::any_of(offers, [](const mm8::RecruitIdentity &identity) { return identity.nativeRosterIndex == 0; }));
}

GAME_TEST(MM8Inn, AdditionalMetadataNeverOccupiesNativeRecords) {
    createHero(game);
    mm8::RecruitCatalog catalog;
    const std::array custom = {mm8::RecruitIdentity{"example:new-companion", 3, std::nullopt, std::nullopt}};
    catalog.registerCustom(custom);
    pParty->_questBits.set(static_cast<QuestBit>(402));
    const auto offers = mm8::availableInnRecruits(*pParty, catalog);
    EXPECT_TRUE(std::ranges::contains(offers, *catalog.nativeOffer(602)));
    EXPECT_FALSE(std::ranges::contains(offers, custom[0]));
    EXPECT_EQ(mm8::recruitRosterCharacter(*pParty, custom[0], mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_UNAVAILABLE);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
}

GAME_TEST(MM8Inn, MiddleDismissalPreservesSelectionRecoveryAndCasterOwnership) {
    createHero(game);
    for (int roster : {49, 7, 12, 28})
        recruitFixture(roster);
    pParty->setActiveCharacterIndex(3); // Keep roster12 selected across removing roster49.
    pParty->pTurnBasedCharacterRecoveryTimes = {1_ticks, 2_ticks, 3_ticks, 4_ticks, 5_ticks};
    pParty->playerAlreadyPicked.fill(false);
    pParty->playerAlreadyPicked[4] = true;
    pParty->pPartyBuffs[PARTY_BUFF_HASTE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 7, 0, 49);
    pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 8, 0, 28);
    SpellBuff &expired = pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL];
    expired.expireTime = Time::fromTicks(-1);
    expired.caster = 49;
    expired.power = 17;
    expired.isGM = true;
    Character &inactive = pParty->pCharacters.rosterAt(20);
    inactive.pCharacterBuffs[CHARACTER_BUFF_BLESS].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 9, 0, 4);
    pParty->pCharacters.rosterAt(49).mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Apply(
        pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 4, 0, 1);
    auto *effects = EngineIocContainer::ResolveSpellFxRenderer();
    effects->pCharacterBuffs[4].uSpellIconID = 123;
    pParty->pPickedItem = Item(ITEM_SCROLL_FIRE_BOLT);
    pParty->_delayedReactionCharacterId = 4;
    const auto identity = mm8::resolveNativeRecruitOffer(649);
    ASSERT_EQ(mm8::dismissRosterMember(*pParty, *identity, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_DISMISSED);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 7, 12, 28}));
    EXPECT_EQ(pParty->activeCharacterIndex(), 2);
    EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes, (std::array<Duration, 5>{1_ticks, 3_ticks, 4_ticks, 5_ticks, Duration()}));
    EXPECT_TRUE(pParty->playerAlreadyPicked[3]);
    EXPECT_FALSE(pParty->playerAlreadyPicked[4]);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active());
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].caster, 28);
    EXPECT_EQ(expired.expireTime, Time::fromTicks(-1));
    EXPECT_EQ(expired.caster, 49);
    EXPECT_EQ(expired.power, 17);
    EXPECT_TRUE(expired.isGM);
    // Personal metadata is not governed by the party-buff retained-roster contract.
    EXPECT_EQ(inactive.pCharacterBuffs[CHARACTER_BUFF_BLESS].caster, 4);
    EXPECT_TRUE(pParty->pCharacters.rosterAt(49).mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].caster, 1);
    EXPECT_EQ(pParty->_delayedReactionCharacterId, 3);
    EXPECT_EQ(effects->pCharacterBuffs[3].uSpellIconID, 123);
    EXPECT_EQ(effects->pCharacterBuffs[4].uSpellIconID, 0);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_SCROLL_FIRE_BOLT);
}

GAME_TEST(MM8Inn, QueuedSpellKeepsOriginalCasterAndTargetAfterMiddleDismissal) {
    createHero(game);
    for (int roster : {2, 3, 4})
        recruitFixture(roster);
    Character &caster = pParty->pCharacters.rosterAt(3);
    Character &target = pParty->pCharacters.rosterAt(4);
    caster.mana = 100;
    target.health = 1;
    caster.timeToRecovery = Duration();
    ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_BODY_FIRST_AID, 2, CombinedSkillValue(5, MASTERY_NOVICE), {}));
    spellTargetPicked(Pid(), 3);
    const auto identity = mm8::resolveNativeRecruitOffer(602);
    ASSERT_EQ(mm8::dismissRosterMember(*pParty, *identity, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_DISMISSED);
    CastSpellInfoHelpers::castSpell();
    EXPECT_GT(target.health, 1);
    EXPECT_GT(caster.timeToRecovery, Duration());
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 3, 4}));
}

GAME_TEST(MM8Inn, DepartingTargetedScrollCasterRefundsPartyOwnedScroll) {
    createHero(game);
    recruitFixture(2);
    // The scroll queue is prepared between frames, then the same membership service as the Inn cancels it.
    const Item scroll(ITEM_SCROLL_FIRE_BOLT);
    pushScrollSpell(SPELL_FIRE_FIRE_BOLT, 1, scroll);
    ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    const auto identity = mm8::resolveNativeRecruitOffer(602);
    ASSERT_EQ(mm8::dismissRosterMember(*pParty, *identity, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_DISMISSED);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_SCROLL_FIRE_BOLT);
}

GAME_TEST(MM8Inn, FifthMemberSelectionHistoryCyclesAllOccupiedSlots) {
    createHero(game);
    for (int roster : {2, 3, 4, 5})
        recruitFixture(roster);
    pParty->playerAlreadyPicked.fill(false);
    pParty->setActiveCharacterIndex(-1);
    std::vector<size_t> selected;
    for (int i = 0; i < 5; ++i) {
        pParty->setActiveCharacterIndex(-1);
        pParty->switchToNextActiveCharacter();
        ASSERT_TRUE(pParty->hasActiveCharacter());
        selected.push_back(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()));
    }
    std::ranges::sort(selected);
    EXPECT_EQ(selected, std::vector<size_t>({0, 2, 3, 4, 5}));
    pParty->switchToNextActiveCharacter();
    EXPECT_TRUE(pParty->hasActiveCharacter());
}

GAME_TEST(MM8Inn, ReusedQueueProjectileDoesNotRetainFormerCharacterTarget) {
    createHero(game);
    for (int roster : {2, 3})
        recruitFixture(roster);
    Character &caster = pParty->pCharacters.rosterAt(2);
    caster.mana = 100;
    ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_BODY_FIRST_AID, 1, CombinedSkillValue(5, MASTERY_NOVICE), {}));
    spellTargetPicked(Pid(), 2);
    CastSpellInfoHelpers::castSpell();
    ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    caster.timeToRecovery = Duration();
    ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_FIRE_FIRE_BOLT, 1, CombinedSkillValue(5, MASTERY_NOVICE), {}, Pid(OBJECT_Actor, 0)));
    const auto formerTarget = mm8::resolveNativeRecruitOffer(603);
    ASSERT_EQ(mm8::dismissRosterMember(*pParty, *formerTarget, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_DISMISSED);
    EXPECT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    caster.timeToRecovery = Duration();
    CastSpellInfoHelpers::castSpell();
    EXPECT_GT(caster.timeToRecovery, Duration());
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
}

GAME_TEST(MM8Inn, TurnBasedModeRechecksHireAndDismissAtConfirmation) {
    const bool oldTurnBasedHiring = engine->config->gameplay.FixMM8TurnBasedHiring.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TurnBasedHiring.setValue(oldTurnBasedHiring));
    engine->config->gameplay.FixMM8TurnBasedHiring.setValue(false);
    createHero(game);
    recruitFixture(2);
    pParty->_questBits.set(static_cast<QuestBit>(403));
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    game.pressGuiButton("MM8Inn_Offer1");
    game.tick();
    game.runGameRoutine([] {
        pTurnEngine->Start();
        pParty->bTurnBasedModeOn = true;
    });
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2}));
    game.pressGuiButton("Game_Character2");
    game.tick();
    dismissSelected(game);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2}));
    game.runGameRoutine([] {
        pParty->bTurnBasedModeOn = false;
        pTurnEngine->End(false);
    });
    exitNativeRecruitHouse(game);
}

GAME_TEST(MM8Inn, LegacyTitlesNeverPublishNativeOffers) {
    const mm8::RecruitCatalog catalog;
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        auto party = std::make_unique<Party>();
        party->pCharacters.configureForTitle(title);
        party->_questBits.set(static_cast<QuestBit>(401));
        EXPECT_TRUE(mm8::availableInnRecruits(*party, catalog).empty());
        EXPECT_FALSE(mm8::activeRecruitIdentity(*party, 0, catalog));
    }
}

GAME_TEST(MM8Inn, EmptyPortraitMessagePreservesSelectionAndHeldItem) {
    createHero(game);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    pParty->pPickedItem = Item(ITEM_SCROLL_FIRE_BOLT);
    const int selection = pParty->activeCharacterIndex();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectCharacter, 4, 0);
    game.tick();
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    EXPECT_EQ(pParty->activeCharacterIndex(), selection);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_SCROLL_FIRE_BOLT);
    pParty->pPickedItem.Reset();
    exitNativeRecruitHouse(game);
}

// Internal renderer also accepts indices from the shared popup dispatcher; exercise its defensive boundary directly.
void GameUI_CharacterQuickRecord_Draw(Recti window, int characterIndex);

GAME_TEST(MM8Inn, SoloPortraitHintsAndPopupRejectUnoccupiedSlots) {
    createHero(game);
    pParty->pPickedItem = Item(ITEM_POTION_CURE_WOUNDS);
    pParty->pPickedItem.potionPower = 5;
    const Pointi emptyPortrait = mm8HudPortraitPosition(4) + Pointi(31, 40);
    EXPECT_FALSE(tryUseItemOnPortrait(emptyPortrait));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_POTION_CURE_WOUNDS);
    EXPECT_EQ(pParty->pPickedItem.potionPower, 5);
    const int selection = pParty->activeCharacterIndex();
    EXPECT_NO_THROW(game.runGameRoutine([emptyPortrait] {
        for (int slot : {-1, 4, 5})
            GameUI_handleHintMessage(UIMSG_ShowStatus_Player, slot);
        for (int oneBasedSlot : {0, 5, 6})
            GameUI_handleHintMessage(UIMSG_ShowStatus_ManaHP, oneBasedSlot);
        for (int slot : {-1, 4, 5})
            GameUI_CharacterQuickRecord_Draw(Recti(38, 60, 400, 200), slot);
        UI_OnMouseRightClick(emptyPortrait);
    }));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_POTION_CURE_WOUNDS);
    EXPECT_EQ(pParty->activeCharacterIndex(), selection);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
}

GAME_TEST(MM8Inn, HeldHealingPotionUsesOnlyTheFifthNativePortrait) {
    createHero(game);
    for (int roster : {2, 3, 4, 5})
        recruitFixture(roster);
    for (Character &member : pParty->pCharacters)
        member.health = 1;
    pParty->setActiveCharacterIndex(0);
    // Native MM8 items.txt222 is the healing potion, matching the shared enum and useItem branch.
    pParty->pPickedItem = Item(ITEM_POTION_CURE_WOUNDS);
    pParty->pPickedItem.potionPower = 5;
    const Pointi fifthPortrait = mm8HudPortraitPosition(4) + Pointi(31, 40);
    game.pressAndReleaseButton(BUTTON_RIGHT, fifthPortrait.x, fifthPortrait.y);
    game.tick();
    for (int slot = 0; slot < 4; ++slot)
        EXPECT_EQ(pParty->pCharacters[slot].health, 1);
    EXPECT_EQ(pParty->pCharacters[4].health, 16); // Five strength plus ten healing.
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0, 2, 3, 4, 5}));
}

GAME_TEST(MM8Inn, RetainedRecoveringMemberCanUsePotionAndBeSelectedAfterDismissal) {
    createHero(game);
    recruitFixture(2);
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    pParty->pCharacters[0].health = 1;
    pParty->pCharacters[0].timeToRecovery = 1000_ticks;
    game.pressGuiButton("Game_Character2");
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
    dismissSelected(game);
    ASSERT_EQ(rosterIds(), std::vector<size_t>({0}));
    ASSERT_FALSE(pParty->hasActiveCharacter()); // The retained member can act, but is still recovering.
    pParty->pPickedItem = Item(ITEM_POTION_CURE_WOUNDS);
    pParty->pPickedItem.potionPower = 5;
    const Pointi portrait = mm8HudPortraitPosition(0) + Pointi(31, 40);
    game.pressAndReleaseButton(BUTTON_RIGHT, portrait.x, portrait.y);
    game.tick();
    EXPECT_EQ(pParty->pCharacters[0].health, 16);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_FALSE(pParty->hasActiveCharacter());
    game.pressGuiButton("Game_Character1");
    game.tick();
    ASSERT_TRUE(pParty->hasActiveCharacter());
    EXPECT_EQ(pParty->activeCharacterIndex(), 0);
    EXPECT_EQ(pParty->pCharacters[0].health, 16);
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, Duration());
    EXPECT_EQ(rosterIds(), std::vector<size_t>({0}));
    exitNativeRecruitHouse(game);
}


static Item transferRecord(int tag) {
    MM8ItemRecord record;
    record.setRawDword(MM8ItemDword::NUMBER, 1);
    record.setRawDword(MM8ItemDword::ENCHANTMENT, 1);
    record.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 19);
    record.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 5);
    record.setRawDword(MM8ItemDword::CHARGES, 37);
    record.setRawDword(MM8ItemDword::FLAGS, 0x40000001);
    record.setRawByte(MM8ItemByte::BODY_SLOT, 17);
    record.setRawByte(MM8ItemByte::MAX_CHARGES, 13);
    record.setRawByte(MM8ItemByte::OWNER, 201);
    record.setRawByte(MM8ItemByte::PADDING, tag);
    record.setExpirationBits(0x8000000000000000ULL);
    Item result;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &result);
    return result;
}

static std::vector<std::vector<std::string>> allRetainedTransferInventories() {
    std::vector<std::vector<std::string>> result;
    for (const Character &character : pParty->pCharacters.roster())
        result.push_back(inventorySignature(character.inventory));
    return result;
}

GAME_TEST(MM8ItemTransfers, EveryOccupiedPortraitKeepsTheWholeCursorOwnerOnSuccessOrFullPackRefusal) {
    createHero(game);
    const auto context = mm8::liveInventoryContext();
    const std::array<int, 4> additions = {2, 20, 24, 49};
    int rows = 0;
    int accepted = 0;
    int refused = 0;
    for (size_t size = 1; size <= 5; ++size) {
        if (size > 1)
            recruitFixture(additions[size - 2]); // Declared nonadjacent occupied identities, not natural recruitment.
        ASSERT_EQ(pParty->pCharacters.size(), size);
        for (size_t target = 0; target < size; ++target) {
            for (int state = 0; state < 3; ++state) {
                if (size == 1 && state == 2)
                    continue; // Never advance a sole unconscious fixture into world defeat.
                for (bool full : {false, true}) {
                    SCOPED_TRACE(fmt::format("size{} target{} state{} full{}", size, target, state, full));
                    for (Character &character : pParty->pCharacters) {
                        character.conditions.resetAll();
                        character.timeToRecovery = 0_ticks;
                    }
                    game.goToInventory(0); // Pause world updates before setting inspection-only incapacity.
                    auto &recipient = pParty->pCharacters[target];
                    recipient.inventory.clear();
                    if (full) {
                        ASSERT_EQ(pItemTable->itemSizes[static_cast<ItemId>(137)], Sizei(1, 1));
                        while (mm8::addItemById(&recipient.inventory, static_cast<ItemId>(137))) {}
                        ASSERT_EQ(recipient.inventory.size(), 126);
                    }
                    if (state == 1)
                        recipient.timeToRecovery = Duration::fromMinutes(1);
                    else if (state == 2)
                        recipient.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
                    const auto before = allRetainedTransferInventories();
                    const Item source = transferRecord(0xA5);
                    const auto raw = captureMM8WorldItem(source, context);
                    pParty->setHoldingItem(source);
                    game.pressGuiButton(fmt::format("Game_Character{}", target + 1));
                    game.tick();
                    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
                    if (full) {
                        EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), raw);
                        EXPECT_EQ(allRetainedTransferInventories(), before);
                        ++refused;
                    } else {
                        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                        ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
                        EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 13);
                        EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
                        ASSERT_EQ(recipient.inventory.size(), 1);
                        EXPECT_EQ(captureMM8WorldItem(**recipient.inventory.entries().begin(), context), raw);
                        const auto after = allRetainedTransferInventories();
                        for (size_t roster = 0; roster < before.size(); ++roster)
                            if (roster != pParty->pCharacters.rosterIdAt(target))
                                EXPECT_EQ(after[roster], before[roster]);
                        ++accepted;
                    }
                    pParty->takeHoldingItem();
                    recipient.conditions.resetAll();
                    recipient.timeToRecovery = 0_ticks;
                    ++rows;
                }
            }
        }
        game.goToGame();
    }
    EXPECT_EQ(rows, 88);
    EXPECT_EQ(accepted, 44);
    EXPECT_EQ(refused, 44);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("portrait_transfer_rows", rows);
    testing::Test::RecordProperty("successful_whole_record_transfers", accepted);
    testing::Test::RecordProperty("full_pack_whole_record_refusals", refused);
}

GAME_TEST(MM8ItemTransfers, InactiveInspectionRefusesCursorGridDollAndPortraitTransfersWithoutChangingAnyRetainedOwner) {
    enterInspectionFixture(game);
    const auto context = mm8::liveInventoryContext();
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    const auto before = allRetainedTransferInventories();
    const auto occupied = rosterIds();
    const auto selected = pParty->activeCharacterIndex();
    const Item source = transferRecord(0xA6);
    const auto raw = captureMM8WorldItem(source, context);
    pParty->setHoldingItem(source);
    int rows = 0;
    const auto unchanged = [&] {
        EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), raw);
        EXPECT_EQ(allRetainedTransferInventories(), before);
        EXPECT_EQ(rosterIds(), occupied);
        EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    };
    for (Pointi point : {Pointi(16, 40), Pointi(510, 180),
            mm8HudPortraitPosition(0) + Pointi(31, 40), mm8HudPortraitPosition(1) + Pointi(31, 40)}) {
        game.pressAndReleaseButton(BUTTON_LEFT, point);
        game.tick();
        unchanged();
        ++rows;
    }
    for (PlatformKey key : {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_TAB}) {
        game.pressAndReleaseKey(key);
        game.tick();
        unchanged();
        ++rows;
    }
    game.pressAndReleaseButton(BUTTON_RIGHT, Pointi(16, 40));
    game.tick();
    unchanged();
    ++rows;
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    unchanged();
    pParty->takeHoldingItem();
    EXPECT_EQ(rows, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("inactive_inspection_transfer_refusals", rows);
}


GAME_TEST(MM8ItemTransfers, FailedGridSwapAndEmptyCellPlacementKeepBothWholeOwnersUntilSpaceIsActuallyFreed) {
    createHero(game);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const auto context = mm8::liveInventoryContext();
    const Item source = transferRecord(0xA7);
    const auto raw = captureMM8WorldItem(source, context);
    const Sizei size = source.inventorySize();
    ASSERT_GT(size.h, 1);
    ASSERT_EQ(size.w, 1);
    while (mm8::addItemById(&hero.inventory, static_cast<ItemId>(137))) {}
    ASSERT_EQ(hero.inventory.size(), 126);
    game.goToInventory(0);
    pParty->setHoldingItem(source);
    int refusals = 0;
    const auto refuseAt = [&](Pointi point) {
        const auto before = allRetainedTransferInventories();
        game.pressAndReleaseButton(BUTTON_LEFT, point);
        game.tick();
        EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), raw);
        EXPECT_EQ(allRetainedTransferInventories(), before);
        ++refusals;
    };
    refuseAt(Pointi(22, 48)); // Occupied cell: taking its1x1owner still cannot fit the held weapon anywhere.
    hero.inventory.take(hero.inventory.entry(Pointi(13, 8)));
    refuseAt(Pointi(438, 304)); // Empty corner: held footprint would cross the native grid boundary.
    hero.inventory.take(hero.inventory.entry(Pointi(0, 0)));
    refuseAt(Pointi(7, 33)); // In-bounds empty anchor still overlaps occupied cells below it.
    for (int y = 1; y < size.h; ++y)
        hero.inventory.take(hero.inventory.entry(Pointi(0, y)));
    const auto before = allRetainedTransferInventories();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(7, 33));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(hero.inventory.entry(Pointi(0, 0)));
    EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(Pointi(0, 0)), context), raw);
    EXPECT_EQ(hero.inventory.entry(Pointi(0, 0)).geometry().size(), size);
    const auto after = allRetainedTransferInventories();
    for (size_t roster = 1; roster < before.size(); ++roster)
        EXPECT_EQ(after[roster], before[roster]);
    EXPECT_EQ(refusals, 3);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("whole_record_grid_refusals", refusals);
    testing::Test::RecordProperty("actual_freed_space_placement", 1);
}
