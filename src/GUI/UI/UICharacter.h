#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include <string>

#include "Engine/HitMap.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Objects/CharacterEnums.h"

#include "GUI/GUIWindow.h"

class GUIWindow_CharacterRecord : public GUIWindow {
 public:
    explicit GUIWindow_CharacterRecord(ScreenType screen, std::optional<mm8::RecruitOffer> inspection = std::nullopt);
    virtual ~GUIWindow_CharacterRecord();

    virtual void Update() override;

    void ShowStatsTab();
    void ShowSkillsTab();
    void ShowInventoryTab();
    void ShowAwardsTab();
    void ToggleRingsOverlay();
    void clickMM8Dismiss(uint32_t token);

    void clickAwardsUp();
    void clickAwardsDown();
    void clickAwardsScroll(int yPos);

    void createAwardsScrollBar();
    void releaseAwardsScrollBar();

    bool isMM8Inspection() const;
    bool inspectionSpellbookOpen() const;
    Character *displayedCharacter() const;
    int displayedCharacterId() const;
    uint32_t inspectionControlMessage(int control) const;
    void inspectionControl(int control);
    void showInspectionHint(Pointi position);
    void writeInspectionStatus(Pointi position);

 protected:
    void CharacterUI_StatsTab_Draw(Character *);
    void CharacterUI_SkillsTab_Draw(Character *);

    /**
     * @offset 0x41A000
     */
    void CharacterUI_AwardsTab_Draw(Character *);

    void CharacterUI_SkillsTab_CreateButtons();

    /**
     * @offset 0x419100
     */
    void fillAwardsData();

    std::string getAchievedAwardsString(int idx);

 private:
    void updateMM8DismissButton();
    void createInspectionControls();
    void drawInspectionBiography();

 private:
    struct NativeCanvas;

    std::shared_ptr<NativeCanvas> _nativeCanvas;
    GUIButton *_dismissButton = nullptr;
    std::optional<mm8::RecruitOffer> _displayedDismissMember;
    std::optional<mm8::RecruitOffer> _dismissConfirmation;
    uint32_t _dismissToken = 0;
    bool _awardsScrollBarCreated = false;
    Skill _focusedSkill = SKILL_INVALID; // MM6 highlights this skill row, the last one the mouse was over.
    std::vector<Skill> _skillRows; // Rows the skill buttons were made for. A ring put on or taken off changes them.
    int _awardsCharacterId = -1;
    int _startAwardElem = 0;
    int _scrollableAwardSteps = 0;
    bool _awardLimitReached = false;
    std::vector<AwardId> _achievedAwardsList;
    std::optional<mm8::RecruitOffer> _inspection;
    std::unique_ptr<Character> _inspectionPreview;
    Party *_inspectionParty = nullptr;
    GUIWindow *_inspectionInn = nullptr;
    uint64_t _inspectionSession = 0;
    uint64_t _inspectionResources = 0;
    uint32_t _inspectionControlToken = 0;
    int _inspectionTab = 0; // Native character tabs, biography, or the native spellbook.
    int _biographyStart = 0;
    std::vector<std::string> _biographyLines;
};

/** Resolve display state without substituting or selecting an inactive record in the occupied party. */
Character *characterScreenCharacter();
/** Intercept inspection input before ordinary party, inventory, spell and save actions can run. */
bool handleMM8InspectionMessage(UIMessageType message, int parameter);

bool ringscreenactive();

class GraphicsImage;
extern GraphicsImage *ui_character_skills_background;
extern GraphicsImage *ui_character_awards_background;
extern GraphicsImage *ui_character_stats_background;
extern GraphicsImage *ui_character_inventory_background;
extern GraphicsImage *ui_character_inventory_background_strip;
extern GraphicsImage *ui_character_inventory_paperdoll_background;

extern std::array<GraphicsImage *, 16> paperdoll_dbrds;

extern HitMap<int> equipmentHitMap;
