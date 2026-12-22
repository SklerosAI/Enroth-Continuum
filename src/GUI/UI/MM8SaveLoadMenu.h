#pragma once

#include <string_view>
#include <vector>

#include "GUI/UI/UISaveLoad.h"

/** Title-owned native MM8 profile listing, including valid backup-only slots. Never uses legacy save snapshots. */
std::vector<SavegameSlot> mm8LoadMenuSlots(bool quarantineDamaged = false);
bool isMM8AutoOrQuickSaveSlot(std::string_view name);
void mm8SaveFromMenu(std::string_view fileName, std::string_view title);
