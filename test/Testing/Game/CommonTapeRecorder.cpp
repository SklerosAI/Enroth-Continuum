#include "CommonTapeRecorder.h"

#include <algorithm>
#include <cassert>
#include <climits>
#include <ranges>
#include <string>
#include <vector>

#include "Engine/Objects/Character.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/mm7_data.h"
#include "Engine/Party.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8Currency.h"

#include "Utility/Exception.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"

#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/String/Ascii.h"

void PrintTo(const DrawnQuad &quad, std::ostream *stream) {
    *stream << quad.texture << "@(" << quad.position.x << ", " << quad.position.y << ")";
    if (quad.tint != Color(255, 255, 255))
        *stream << " in (" << int(quad.tint.r) << ", " << int(quad.tint.g) << ", " << int(quad.tint.b) << ", " << int(quad.tint.a) << ")";
}

void PrintTo(const DrawnText &text, std::ostream *stream) {
    *stream << "\"" << text.text << "\" in (" << int(text.color.r) << ", " << int(text.color.g) << ", " << int(text.color.b) << ")";
}

void PrintTo(const DrawnLine &line, std::ostream *stream) {
    *stream << "\"" << line.text << "\"@(" << line.position.x << ", " << line.position.y << ") in (" << int(line.color.r) << ", "
            << int(line.color.g) << ", " << int(line.color.b) << ")";
}

void PrintTo(const DrawnTextBounds &text, std::ostream *stream) {
    *stream << "\"" << text.text << "\" covering (" << text.bounds.x << ", " << text.bounds.y << ", " << text.bounds.w << ", "
            << text.bounds.h << ") in (" << text.frame.x << ", " << text.frame.y << ", " << text.frame.w << ", " << text.frame.h << ")";
}

void PrintTo(const DrawnSegment &segment, std::ostream *stream) {
    *stream << "(" << segment.start.x << ", " << segment.start.y << ")-(" << segment.end.x << ", " << segment.end.y << ") in ("
            << int(segment.color.r) << ", " << int(segment.color.g) << ", " << int(segment.color.b) << ")";
}

static DoorState doorStateById(int doorId) {
    auto door = std::ranges::find(pIndoor->doors, doorId, &BLVDoor::doorId);
    assert(door != pIndoor->doors.end());
    return door->state;
}

CommonTapeRecorder::CommonTapeRecorder(TestController *controller) : _controller(controller) {
    assert(controller);
}

TestMultiTape<int> CommonTapeRecorder::musicPauses() {
    return _controller->recordFunctionTape<int>(CALL_PAUSE_MUSIC);
}

TestMultiTape<MusicId> CommonTapeRecorder::music() {
    return _controller->recordFunctionTape<MusicId>(CALL_PLAY_MUSIC);
}

TestMultiTape<float> CommonTapeRecorder::musicStartSeconds() {
    return _controller->recordFunctionTape<float>(CALL_MUSIC_START_SECONDS);
}

TestMultiTape<std::string> CommonTapeRecorder::videoRequests() {
    return _controller->recordFunctionTape<std::string>(CALL_VIDEO_REQUEST);
}

TestTape<int64_t> CommonTapeRecorder::totalExperience() {
    return custom([] {
        int64_t result = 0;
        for (const Character &character : pParty->pCharacters)
            result += character.experience;
        return result;
    });
}

TestTape<int> CommonTapeRecorder::totalHp() {
    return custom([] {
        int result = 0;
        for (const Character &character : pParty->pCharacters)
            result += character.health;
        return result;
    });
}

TestTape<int> CommonTapeRecorder::totalItemCount() {
    return custom([] {
        int result = 0;
        for (const Character &character : pParty->pCharacters)
            result += character.inventory.size();
        if (pParty->pPickedItem.itemId != ITEM_NULL)
            result++;
        return result;
    });
}

TestTape<int> CommonTapeRecorder::totalItemCount(ItemId itemId) {
    return custom([itemId] {
        int result = 0;
        for (const Character &character : pParty->pCharacters)
            result += std::ranges::distance(character.inventory.entries(itemId));
        result += pParty->pPickedItem.itemId == itemId;
        return result;
    });
}

TestTape<int> CommonTapeRecorder::totalItemCount(ItemType itemType) {
    return custom([itemType] {
        int result = 0;
        for (const Character &character : pParty->pCharacters)
            for (InventoryConstEntry item : character.inventory.entries())
                result += item->type() == itemType;
        result += pParty->pPickedItem.type() == itemType;
        return result;
    });
}

TestTape<int> CommonTapeRecorder::totalHirelings() {
    return custom([] {
        FlatHirelings hirelings;
        hirelings.Prepare();
        return static_cast<int>(hirelings.Size());
    });
}

TestTape<bool> CommonTapeRecorder::hasItem(ItemId itemId) {
    return custom([itemId] { return pParty->hasItem(itemId); });
}

TestTape<int> CommonTapeRecorder::gold() {
    return custom([] {
        const int64_t value = pParty->GetGold();
        if (value < INT_MIN || value > INT_MAX)
            throw Exception("Wide MM8 gold needs the native word tape");
        return static_cast<int>(value);
    });
}

TestTape<uint32_t> CommonTapeRecorder::goldWord() {
    return custom([] {
        if (pParty->pCharacters.gameTitle() != GameTitle::MM8)
            throw Exception("Native gold word tape needs MM8");
        return mm8::currencyBits(pParty->uNumGold);
    });
}

TestTape<uint32_t> CommonTapeRecorder::bankGoldWord() {
    return custom([] {
        if (pParty->pCharacters.gameTitle() != GameTitle::MM8)
            throw Exception("Native bank word tape needs MM8");
        return mm8::currencyBits(pParty->uNumGoldInBank);
    });
}

TestTape<int> CommonTapeRecorder::food() {
    return custom([] { return pParty->GetFood(); });
}

TestTape<int> CommonTapeRecorder::reputation() {
    return custom([] { return pParty->GetPartyReputation(); });
}

TestTape<int> CommonTapeRecorder::deaths() {
    return custom([] { return pParty->uNumDeaths; });
}

TestTape<MapId> CommonTapeRecorder::map() {
    return custom([] { return engine->_currentLoadedMapId; });
}

TestTape<ScreenType> CommonTapeRecorder::screen() {
    return custom([] { return current_screen_type; });
}

TestTape<std::string> CommonTapeRecorder::statusBar() {
    return custom([] { return engine->_statusBar->get(); });
}

TestTape<DialogueId> CommonTapeRecorder::dialogueType() {
    return custom([] {
        if (GUIWindow_Dialogue *dlg = dynamic_cast<GUIWindow_Dialogue*>(pDialogueWindow.get())) {
            return dlg->displayedDialogueType();
        } else if (GUIWindow_House *dlg = dynamic_cast<GUIWindow_House*>(window_SpeakInHouse.get())) {
            return dlg->currentDialogue();
        } else {
            return DIALOGUE_NULL;
        }
    });
}

TestTape<Time> CommonTapeRecorder::time() {
    return custom([] { return pParty->GetPlayingTime(); });
}

TestTape<bool> CommonTapeRecorder::turnBasedMode() {
    return custom([] { return pParty->bTurnBasedModeOn; });
}

TestTape<int> CommonTapeRecorder::mapItemCount() {
    return custom([] {
        return static_cast<int>(std::ranges::count_if(pSpriteObjects, [] (const SpriteObject &object) {
            return object.uObjectDescID != 0 && object.containing_item.itemId != ITEM_NULL;
        }));
    });
}

TestTape<int> CommonTapeRecorder::mapItemCount(ItemId itemId) {
    return custom([itemId] {
        return static_cast<int>(std::ranges::count_if(pSpriteObjects, [itemId] (const SpriteObject &object) {
            return object.uObjectDescID != 0 && object.containing_item.itemId == itemId;
        }));
    });
}

TestTape<HouseId> CommonTapeRecorder::house() {
    return custom([] {
        return window_SpeakInHouse ? window_SpeakInHouse->houseId() : HOUSE_INVALID;
    });
}

TestMultiTape<SpriteId> CommonTapeRecorder::sprites() {
    return custom([] {
        AccessibleVector<SpriteId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID != 0)
                result.push_back(sprite.spriteId);
        return result;
    });
}

TestMultiTape<SpriteId> CommonTapeRecorder::drawnSprites() {
    return custom([] {
        AccessibleVector<SpriteId> result;
        for (int i = 0; i < uNumBillboardsToDraw; i++)
            if (pBillboardRenderList[i].object_pid.type() == OBJECT_Sprite)
                result.push_back(pSpriteObjects[pBillboardRenderList[i].object_pid.id()].spriteId);
        return result;
    });
}

TestTape<int> CommonTapeRecorder::activeCharacterIndex() {
    return custom([] { return pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1; });
}

TestTape<bool> CommonTapeRecorder::questBit(QuestBit bit) {
    return custom([bit] { return !!pParty->_questBits[bit]; });
}

TestTape<DoorState> CommonTapeRecorder::doorState(int doorId) {
    return custom([doorId] { return doorStateById(doorId); });
}

TestMultiTape<DoorState> CommonTapeRecorder::doorStates(std::initializer_list<int> doorIds) {
    return custom([doorIds = std::vector(doorIds)] {
        AccessibleVector<DoorState> result;
        for (int doorId : doorIds)
            result.push_back(doorStateById(doorId));
        return result;
    });
}

TestMultiTape<SoundId> CommonTapeRecorder::sounds() {
    return _controller->recordFunctionTape<SoundId>(CALL_PLAY_SOUND);
}

TestMultiTape<SpeechId> CommonTapeRecorder::speeches() {
    return _controller->recordFunctionTape<SpeechId>(CALL_PLAY_SPEECH);
}

TestMultiTape<std::string> CommonTapeRecorder::hudTextures() {
    return _controller->recordFunctionTape<std::string>(CALL_DRAW_2D_TEXTURE);
}

TestMultiTape<DrawnQuad> CommonTapeRecorder::hudQuads() {
    return _controller->recordFunctionTape<DrawnQuad>(CALL_DRAW_2D_QUAD);
}

TestMultiTape<std::string> CommonTapeRecorder::messageBoxes() {
    return _controller->recordFunctionTape<std::string>(CALL_DRAW_MESSAGE_BOX);
}

TestMultiTape<std::string> CommonTapeRecorder::allGUIWindowsText() {
    return _controller->recordFunctionTape<std::string>(CALL_GUIWINDOW_DRAWTEXT);
}

TestMultiTape<DrawnText> CommonTapeRecorder::drawnTexts() {
    return _controller->recordFunctionTape<DrawnText>(CALL_GUIWINDOW_DRAWN_TEXT);
}

TestMultiTape<DrawnLine> CommonTapeRecorder::titleLines() {
    return _controller->recordFunctionTape<DrawnLine>(CALL_GUIWINDOW_DRAWN_TITLE_LINE);
}

TestMultiTape<DrawnTextBounds> CommonTapeRecorder::textBounds() {
    return _controller->recordFunctionTape<DrawnTextBounds>(CALL_DRAWN_TEXT_BOUNDS);
}

TestMultiTape<DrawnSegment> CommonTapeRecorder::lineSegments() {
    return _controller->recordFunctionTape<DrawnSegment>(CALL_DRAW_2D_LINE);
}

TestMultiTape<MonsterSpecialAttack> CommonTapeRecorder::specialAttacks() {
    return _controller->recordFunctionTape<MonsterSpecialAttack>(CALL_SPECIAL_ATTACK);
}

TestMultiTape<UIMessageType> CommonTapeRecorder::uiMessages() {
    return _controller->recordFunctionTape<UIMessageType>(CALL_PROCESS_UIMSG);
}
