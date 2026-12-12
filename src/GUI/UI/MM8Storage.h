#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Engine/MM8/MM8ItemRecord.h"
#include "GUI/GUIWindow.h"

/** Paused menu view. Input tokens belong to one exact source/session/revision snapshot. */
class GUIWindow_MM8Storage : public GUIWindow {
 public:
    GUIWindow_MM8Storage();
    void Update() override;
    void handleInput(int token);

 private:
    struct Row {
        int physicalRecord;
        MM8ItemRecord raw;
        std::string label;
    };
    enum class Action { Deposit, Withdraw, Held, InventoryPrevious, InventoryNext, StashPrevious, StashNext };
    struct Control { int token; Action action; size_t index; };
    bool currentSource() const;
    void rebuild();
    void button(std::string id, Recti rect, std::string label, Action action, size_t index = 0);
    std::string _recipient;
    uint64_t _session = 0;
    uint64_t _revision = 0;
    std::vector<Row> _inventory;
    std::vector<Row> _stash;
    std::vector<Control> _controls;
    std::optional<MM8ItemRecord> _held;
    size_t _inventoryPage = 0;
    size_t _stashPage = 0;
    std::string _status;
    std::string _name;
};
