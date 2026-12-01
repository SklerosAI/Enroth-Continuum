#pragma once

#include <optional>
#include <vector>

#include "Engine/MM8/MM8RecruitCatalog.h"
#include "GUI/UI/UIHouses.h"

/** Native Inn view; queued actions resolve copied stable identities again before changing membership. */
class GUIWindow_MM8AdventurersInn : public GUIWindow_House {
 public:
    explicit GUIWindow_MM8AdventurersInn(HouseId houseId);
    virtual void Update() override;
    static bool isAction(DialogueId option);
    void selectOption(DialogueId option);
    bool goBack();

 private:
    void rebuild();
    void reloadPortraits();

    mm8::RecruitCatalog _catalog;
    std::vector<mm8::RecruitIdentity> _offers;
    std::optional<mm8::RecruitIdentity> _selected;
    std::optional<mm8::RecruitIdentity> _dismissConfirmation;
    std::optional<mm8::RecruitIdentity> _displayedActive;
    size_t _page = 0;
};
