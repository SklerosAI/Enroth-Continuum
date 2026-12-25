#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Tables/HouseTable.h"
#include "Engine/MapEnums.h"

#include "GUI/GUIWindow.h"

#include "Library/Geometry/Point.h"

#include "Utility/IndexedArray.h"

#include "UIHouseEnums.h"

// Right hand side dialogue writing constants
constexpr int SIDE_TEXT_BOX_WIDTH = 144;
constexpr int SIDE_TEXT_BOX_POS_X = 484;
constexpr int SIDE_TEXT_BOX_POS_Z = 334;
constexpr int SIDE_TEXT_BOX_POS_Y = 113;
constexpr int SIDE_TEXT_BOX_BODY_TEXT_HEIGHT = 174;
constexpr int SIDE_TEXT_BOX_BODY_TEXT_OFFSET = 138;
constexpr int SIDE_TEXT_BOX_MAX_SPACING = 32;

// Native MM8 conversation Escape hit area. Its original generic button image is absent
// from the owned MM8 archives, so compose an opaque stone button and localize its label.
inline constexpr Recti MM8_DIALOGUE_EXIT_RECT{471, 445, 169, 35};
GUIButton *createMM8DialogueButton(GUIWindow *window, std::string id, Recti rect, UIMessageType message, unsigned parameter,
                                   InputAction action, std::string_view hint);
void drawMM8DialogueButton(Recti rect, std::string_view label);
GUIButton *createMM8DialogueExitButton(GUIWindow *window, std::string id, std::string_view hint);
void drawMM8DialogueExitButton();

inline constexpr Recti MM8_HOUSE_VIEW_RECT{8, 8, 460, 344};

/**
 * @return                              Height of the house dialogue window, which takes the clicks on the house view.
 */
int houseDialogueWindowHeight();

void BackToHouseMenu();

/**
 * Adds the blue map pin that names a house's teachers, as MM8-Rel.exe 0x44420D does when the party enters a house.
 *
 * @param notes                         Map notes of the house's map, in the native layout.
 * @param house                         House whose resident teachers the pin names.
 * @param position                      Map position of the pin.
 * @return                              Whether a pin was added. A house that has its pin already, or has no teachers,
 *                                      gets none.
 */
bool addMM8TeacherMapNote(std::vector<uint8_t> *notes, HouseId house, Pointi position);

/**
 * @offset 0x4BCACC
 */
void selectProprietorDialogueOption(DialogueId option);

/**
 * @offset 0x44606A
 */
void prepareHouse(HouseId house);

void createHouseUI(HouseId houseId);

// MM6 houses back out of their own dialogue, and leaving one doesn't switch the active character.
bool isMM6HousePresentationScreen(GameTitle title, ScreenType screen);

/**
 * @offset 0x44622E
 */
bool enterHouse(HouseId uHouseID);

/**
 * Backs the house dialogue up one level, the way the player's escape does. The level above a house option comes from
 * `GUIWindow_House::updateDialogueOnEscape`. At the speaker's menu the speaker is deselected and the dialogue window
 * is queued to close. Also clears the message queue.
 *
 * @return                              Whether there is more to back out of. In a house with one NPC, the call
 *                                      that deselects it already returns `false`. With several NPCs it returns
 *                                      `true`, and the next call `false`.
 */
bool houseDialogueGoBack();

/**
 * Backs the house dialogue all the way out, to the house screen with no speaker selected. Doesn't leave the house.
 * Clears the message queue, so a message that should leave the house goes in after the call.
 */
void houseDialogueGoBackToTop();

/**
 * @offset 0x4B1E92
 */
void playHouseSound(HouseId houseID, HouseSoundType type);

/**
 * @param houseId                       House whose sound to look up.
 * @param type                          Which of the house's sounds.
 * @return                              How long the sound plays. Zero if the house has no sounds.
 */
int64_t houseSoundLengthMs(HouseId houseId, HouseSoundType type);

void selectHouseNPCDialogueOption(DialogueId topic);

/**
 * @offset 0x4B4224
 */
void updateHouseNPCTopics(int npc);

/**
 * Type of NPC you can have dialogue with inside house.
 */
enum class HouseNpcType {
    HOUSE_PROPRIETOR, // default resident in non-simple houses (shop owner, temple priest etc.).
    HOUSE_NPC,        // regular NPC, have description in NPCs table, @npc field is points to it.
    HOUSE_TRANSITION  // transition point to different map, @targetMapID contains ID of target map.
};
using enum HouseNpcType;

struct HouseNpcDesc {
    HouseNpcType type = HOUSE_PROPRIETOR;
    std::string label = "";
    GraphicsImage *icon = nullptr;
    GUIButton *button = nullptr;
    MapId targetMapID = MAP_INVALID;
    NPCData *npc = nullptr;
};

class GUIWindow_House : public GUIWindow {
 public:
    explicit GUIWindow_House(HouseId houseId);
    virtual ~GUIWindow_House();

    virtual void Update() override;

    HouseType buildingType() const {
        return houseTable[houseId()].uType;
    }

    HouseId houseId() const {
        return _houseId;
    }

    /** Read-only concrete presentation identity; confers no NPC event or continuation authority. */
    uint64_t mm8ConversationGeneration() const noexcept { return _mm8ConversationGeneration; }

    DialogueId currentDialogue() const {
        return _currentDialogue;
    }

    void setCurrentDialogue(DialogueId dialogue) {
        _currentDialogue = dialogue;
    }

    void houseDialogManager();
    void houseNPCDialogue();
    void initializeProprietorDialogue();
    void initializeNPCDialogue(int npc);
    void initializeNPCDialogueButtons(std::vector<DialogueId> optionList);
    void learnSelectedSkill(Skill skill);
    void reinitDialogueWindow();
    bool checkIfPlayerCanInteract();

    void drawOptions(std::vector<std::string> &optionsText, Color selectColor,
                     int topOptionShift = 0, bool denseSpacing = false) const;

    virtual void houseDialogueOptionSelected(DialogueId option);
    virtual void onHouseEntered();
    virtual void houseSpecificDialogue();
    virtual std::vector<DialogueId> listDialogueOptions();
    virtual void updateDialogueOnEscape();
    virtual void houseScreenClick();
    virtual void playHouseGoodbyeSpeech();

 private:
    void drawNpcHouseNameAndTitle(NPCData *npcData);
    void drawNpcHouseGreetingMessage(NPCData *npcData);
    void drawNpcHouseDialogueOptions(NPCData *npcData) const;
    void drawNpcHouseDialogueResponse();

 protected:
    void learnSkillsDialogue(Color selectColor);

    /**
     * @return                          The skills this MM8 house teaches, as learning dialogues.
     */
    std::vector<DialogueId> mm8TaughtSkillDialogues() const;

    HouseId _houseId = HOUSE_INVALID;
    DialogueId _currentDialogue = DIALOGUE_NULL;
    GraphicsImage *_dialogueBackground = nullptr;
    GraphicsImage *_shopBackground = nullptr; // Only shops and guilds have one.
    int _savedButtonsNum = 0;
    bool _transactionPerformed = false;

 private:
    uint64_t _mm8ConversationGeneration = 0;
};

// Originally was a packed struct.
struct HouseAnimDescr {
    std::string video_name;
    int field_4 = 0;
    int house_npc_id = 0;
    HouseType uBuildingType = HOUSE_TYPE_INVALID; // Originally was 1 byte.
    uint8_t uRoomSoundId = 0;
    uint16_t padding_e = 0;
};

extern GraphicsImage *_591428_endcap;

/** House presentation metadata from the current title, with no MM7 fallback for MM8. */
HouseAnimDescr houseAnimation(int index);

extern const IndexedArray<int, HOUSE_TYPE_WEAPON_SHOP, HOUSE_TYPE_DARK_GUILD> itemAmountInShop;

extern std::vector<HouseNpcDesc> houseNpcs;
// TODO(captainurist): move into GUIWindow_House. Which NPC the party talks to is the house window's state.
extern int currentHouseNpc;
