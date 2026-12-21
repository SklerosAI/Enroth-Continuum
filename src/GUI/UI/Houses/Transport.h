#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIHouseEnums.h"

class GUIWindow_Transport : public GUIWindow_House {
 public:
    explicit GUIWindow_Transport(HouseId houseId) : GUIWindow_House(houseId) {}
    virtual ~GUIWindow_Transport() {}

    virtual void houseDialogueOptionSelected(DialogueId option) override;
    virtual void houseSpecificDialogue() override;
    virtual std::vector<DialogueId> listDialogueOptions() override;
    virtual void updateDialogueOnEscape() override;

 protected:
    void mainDialogue();
    void transportDialogue();

    /**
     * Sends the paid party on its way. False means a leave callback replaced the source; its UI tail must stop.
     */
    bool depart();

 private:
    /**
     * @brief                               New function.
     *
     * @param schedule_id                   Index to transport_schedule.
     *
     * @return                              Number of days travel by transport will take with hireling modifiers.
     */
    int getTravelTimeTransportDays(int schedule_id);

    std::optional<int64_t> _departureTime; // Platform tick count at which the paid party leaves.
    int _routeId = 0; // Index into the transport schedule of the route the party paid for.
    std::optional<int> _unpaidFare; // A chosen cross-map fare that leaves after the departure autosave.
};

bool isTravelAvailable(HouseId houseId);
