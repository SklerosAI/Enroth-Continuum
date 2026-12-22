#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "GUI/UI/UIHouses.h"

/** Native stored faces are zero-based, while Inn bust resources start at one. */
std::string mm8NativeInnBustName(int face);

/** The Inn `house` on the currently loaded map. */
mm8::RecruitVenue mm8InnVenue(HouseId house);

/** Native Inn view; queued actions resolve copied stable identities again before changing membership. */
class GUIWindow_MM8AdventurersInn : public GUIWindow_House {
 public:
    explicit GUIWindow_MM8AdventurersInn(HouseId houseId);
    virtual ~GUIWindow_MM8AdventurersInn();
    virtual void Update() override;
    static bool isAction(DialogueId option);
    void selectOption(DialogueId option, bool doubleClick = false);
    bool goBack();

 private:
    void rebuild();
    void reloadPortraits();
    void drawConfiguredPreview(const mm8::CustomRecruitDefinition &definition);

    std::vector<mm8::RecruitOffer> _offers;
    std::optional<mm8::RecruitOffer> _selected;
    std::optional<mm8::RecruitOffer> _dismissConfirmation;
    std::optional<mm8::RecruitOffer> _displayedActive;
    size_t _scrollRow = 0;
    bool _admissionMode = false;
    std::vector<mm8::CustomRecruitInstance> _newOffers;
    std::set<std::string> _selectedAdmissions;
    std::optional<std::string> _previewAdmission;
};
