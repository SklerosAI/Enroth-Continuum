#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "Engine/Evt/EvtEnums.h"
#include "Engine/Objects/CharacterEnums.h"

class Character;

namespace mm8 {

/** Unsigned native WORD semantics in existing signed16 storage. No layout change or global title lookup. */
uint16_t resistanceWord(int16_t storage);
int16_t resistanceStorage(uint16_t word);

struct ResistanceStorageBinding {
    size_t nativeIndex;
    EvtVariable baseVariable;
    EvtVariable bonusVariable;
    int16_t Character::*base;
    int16_t Character::*bonus;
};

/** Ten numeric EVT storage bindings; index4 remains raw-only, independently of combat meanings. */
std::span<const ResistanceStorageBinding> resistanceStorageBindings();

struct ResistanceEventBinding {
    int16_t Character::*storage = nullptr; // Null means the native unused Physical selector.
    bool bonus = false;
};

std::optional<ResistanceEventBinding> resistanceEventBinding(EvtVariable variable);
/** Compare uses a zero-extended WORD and a signed32 threshold; Physical's native default value is -1. */
bool compareResistanceWord(uint16_t word, int32_t threshold);
/** Set takes low8; Add wraps16 before unsigned cap255; Subtract wraps16. Other opcodes refuse. */
uint16_t changeResistanceWord(uint16_t word, EvtOpcode opcode, int32_t operand);

struct ResistanceStatBinding {
    int16_t Character::*base;
    int classBonus;
    bool immune;
};

/** Seven native combat attributes only. The runtime GrayFace option separately enables their stored bonus words. */
ResistanceStatBinding resistanceStatBinding(Class classType, Attribute attribute);

} // namespace mm8
