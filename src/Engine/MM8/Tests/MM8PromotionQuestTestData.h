#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8PromotionBindings.h"

namespace { // NOLINT(build/namespaces_headers) - Test fixture types stay local to each translation unit.

// Typed synthetic contract fixtures: no native bytecode, resource text, live NPC/provider or game session.
struct QuestScripts {
    std::array<EvtInstruction, 62> initial;
    std::array<EvtInstruction, 31> followup;

    QuestScripts() {
        for (auto route : {std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode opcode, EvtVariable type, int value, int target = 0) {
            route[step].opcode = opcode;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jmp = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 73, 3);
        for (int step : {1, 3}) {
            initial[step].opcode = EVENT_SetCanShowDialogItem;
            initial[step].data.can_show_npc_dialogue = step == 3;
            initial[step + 1].opcode = EVENT_EndCanShowDialogItem;
        }
        who(initial, 5, CHOOSE_PARTY);
        var(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 539, 9);
        text(initial, 7, 101);
        var(initial, 9, EVENT_Compare, VAR_QBits_QuestsDone, 22, 12);
        text(initial, 10, 102);
        jmp(initial, 11, 13);
        text(initial, 12, 103);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 13 + 9 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 24);
            jmp(initial, start + 4, start + 9);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 50000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 23);
            var(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 539);
        }
        var(initial, 58, EVENT_Subtract, VAR_QBits_QuestsDone, 70);
        for (int step : {59, 60}) {
            initial[step].opcode = EVENT_SetNPCTopic;
            initial[step].data.npc_topic_descr = {step == 59 ? 19 : 65, 2, 735};
        }
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 23, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 24, 5);
        text(followup, 3, 201);
        text(followup, 5, 202);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 24);
            jmp(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION));
            var(followup, start + 5, EVENT_Add, VAR_Award, 23);
        }
    }

    EvtProgram program() const {
        EvtProgram result;
        for (const auto &ir : initial)
            result.add(58, ir);
        for (const auto &ir : followup)
            result.add(735, ir);
        return result;
    }
};

// Independently assembled Cleric contract. Its three-step bootstrap and item-based visibility prelude deliberately
// differ from the Knight fixture. Text IDs below are synthetic references, not copied native dialogue content.
struct ClericQuestScripts {
    std::array<EvtInstruction, 3> bootstrap;
    std::array<EvtInstruction, 57> initial;
    std::array<EvtInstruction, 31> followup;

    ClericQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(bootstrap), std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        text(bootstrap, 0, 301);
        var(bootstrap, 1, EVENT_Add, VAR_QBits_QuestsDone, 78);
        bootstrap[2].opcode = EVENT_SetNPCTopic;
        bootstrap[2].data.npc_topic_descr = {72, 2, 81}; // No Exit follows this authored shape.
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_PlayerItemInHands, 626, 3);
        initial[1].opcode = EVENT_SetCanShowDialogItem;
        initial[1].data.can_show_npc_dialogue = false;
        initial[2].opcode = EVENT_EndCanShowDialogItem;
        initial[3].opcode = EVENT_SetCanShowDialogItem;
        initial[3].data.can_show_npc_dialogue = true;
        who(initial, 4, CHOOSE_PARTY); // No success-side EndCanShow precedes this selector.
        var(initial, 5, EVENT_Compare, VAR_PlayerItemInHands, 626, 8);
        text(initial, 6, 302);
        text(initial, 8, 303);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 9 + 9 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_CLERIC), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 31);
            jump(initial, start + 4, start + 9);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_PRIEST_OF_LIGHT));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 30);
            var(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 626);
        }
        var(initial, 54, EVENT_Subtract, VAR_QBits_QuestsDone, 78);
        initial[55].opcode = EVENT_SetNPCTopic;
        initial[55].data.npc_topic_descr = {72, 2, 737};
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 30, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 31, 5);
        text(followup, 3, 304);
        text(followup, 5, 305);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_CLERIC), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 31);
            jump(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_PRIEST_OF_LIGHT));
            var(followup, start + 5, EVENT_Add, VAR_Award, 30);
        }
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &ir : bootstrap)
            result.add(78, ir);
        for (const auto &ir : initial)
            result.add(81, ir);
        for (const auto &ir : followup)
            result.add(737, ir);
    }

    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

// Independently assembled Troll contract: no item gate/removal and distinct initial/follow-up NPC topic addresses.
struct TrollQuestScripts {
    std::array<EvtInstruction, 49> initial;
    std::array<EvtInstruction, 31> followup;

    TrollQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 69, 3);
        for (int step : {1, 3}) {
            initial[step].opcode = EVENT_SetCanShowDialogItem;
            initial[step].data.can_show_npc_dialogue = step == 3;
            initial[step + 1].opcode = EVENT_EndCanShowDialogItem;
        }
        text(initial, 5, 401);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 6 + 8 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_TROLL), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 22);
            jump(initial, start + 4, start + 8);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_WAR_TROLL));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 21);
        }
        var(initial, 46, EVENT_Subtract, VAR_QBits_QuestsDone, 68);
        initial[47].opcode = EVENT_SetNPCTopic;
        initial[47].data.npc_topic_descr = {56, 1, 612}; // A recruit offer, not the separate NPC80 follow-up734.
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 21, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 22, 5);
        text(followup, 3, 402);
        text(followup, 5, 403);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_TROLL), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 22);
            jump(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_WAR_TROLL));
            var(followup, start + 5, EVENT_Add, VAR_Award, 21);
        }
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &ir : initial)
            result.add(36, ir);
        for (const auto &ir : followup)
            result.add(734, ir);
    }

    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

// Synthetic dual-item contract. The fifth honorary jump deliberately skips Party63; no native text/bytes are copied.
struct MinotaurQuestScripts {
    std::array<EvtInstruction, 3> bootstrap;
    std::array<EvtInstruction, 70> initial;
    std::array<EvtInstruction, 31> followup;

    MinotaurQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(bootstrap), std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        text(bootstrap, 0, 501);
        var(bootstrap, 1, EVENT_Add, VAR_QBits_QuestsDone, 76);
        bootstrap[2].opcode = EVENT_SetNPCTopic;
        bootstrap[2].data.npc_topic_descr = {71, 0, 71};
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_PlayerItemInHands, 732, 3);
        for (int step : {1, 3}) {
            initial[step].opcode = EVENT_SetCanShowDialogItem;
            initial[step].data.can_show_npc_dialogue = step == 3;
            initial[step + 1].opcode = EVENT_EndCanShowDialogItem;
        }
        who(initial, 5, CHOOSE_PARTY);
        var(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 541, 9);
        text(initial, 7, 502);
        var(initial, 9, EVENT_Compare, VAR_PlayerItemInHands, 732, 12);
        text(initial, 10, 503);
        text(initial, 12, 504);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 13 + 10 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_MINOTAUR), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 29);
            jump(initial, start + 4, slot == 4 ? 64 : start + 10);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_MINOTAUR_LORD));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 28);
            var(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 541);
            var(initial, start + 9, EVENT_Subtract, VAR_PlayerItemInHands, 732);
        }
        who(initial, 63, CHOOSE_PARTY);
        var(initial, 64, EVENT_Subtract, VAR_QBits_QuestsDone, 76);
        var(initial, 65, EVENT_Add, VAR_QBits_QuestsDone, 87);
        var(initial, 66, EVENT_Subtract, VAR_PlayerItemInHands, 541);
        var(initial, 67, EVENT_Subtract, VAR_PlayerItemInHands, 732);
        initial[68].opcode = EVENT_SetNPCTopic;
        initial[68].data.npc_topic_descr = {71, 0, 740};
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 28, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 29, 5);
        text(followup, 3, 505);
        text(followup, 5, 506);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_MINOTAUR), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 29);
            jump(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_MINOTAUR_LORD));
            var(followup, start + 5, EVENT_Add, VAR_Award, 28);
        }
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &ir : bootstrap)
            result.add(69, ir);
        for (const auto &ir : initial)
            result.add(71, ir);
        for (const auto &ir : followup)
            result.add(740, ir);
    }

    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

// Synthetic Vampire grammar: four presence branches, four-step bootstrap, and cleanup Party selector AFTER Q80.
struct VampireQuestScripts {
    std::array<EvtInstruction, 4> bootstrap;
    std::array<EvtInstruction, 72> initial;
    std::array<EvtInstruction, 31> followup;

    VampireQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(bootstrap), std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        text(bootstrap, 0, 601);
        var(bootstrap, 1, EVENT_Add, VAR_QBits_QuestsDone, 80);
        bootstrap[2].opcode = EVENT_SetNPCTopic;
        bootstrap[2].data.npc_topic_descr = {75, 1, 90}; // Exit3 is intentionally present, unlike the three-step bootstraps.
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 80, 3);
        for (int step : {1, 3}) {
            initial[step].opcode = EVENT_SetCanShowDialogItem;
            initial[step].data.can_show_npc_dialogue = step == 3;
            initial[step + 1].opcode = EVENT_EndCanShowDialogItem;
        }
        who(initial, 5, CHOOSE_PARTY);
        var(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 627, 12);
        var(initial, 7, EVENT_Compare, VAR_PlayerItemInHands, 612, 10);
        text(initial, 8, 602); // Neither.
        text(initial, 10, 604); // Second612 only.
        var(initial, 12, EVENT_Compare, VAR_PlayerItemInHands, 612, 15);
        text(initial, 13, 603); // First627 only.
        text(initial, 15, 605);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 16 + 10 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_VAMPIRE), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 33);
            jump(initial, start + 4, start + 10);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_NOSFERATU));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 32);
            var(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 627);
            var(initial, start + 9, EVENT_Subtract, VAR_PlayerItemInHands, 612);
        }
        var(initial, 66, EVENT_Subtract, VAR_QBits_QuestsDone, 80);
        who(initial, 67, CHOOSE_PARTY);
        var(initial, 68, EVENT_Subtract, VAR_PlayerItemInHands, 627);
        var(initial, 69, EVENT_Subtract, VAR_PlayerItemInHands, 612);
        initial[70].opcode = EVENT_SetNPCTopic;
        initial[70].data.npc_topic_descr = {75, 1, 739};
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 32, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 33, 5);
        text(followup, 3, 606);
        text(followup, 5, 607);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_VAMPIRE), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 33);
            jump(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_NOSFERATU));
            var(followup, start + 5, EVENT_Add, VAR_Award, 32);
        }
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &ir : bootstrap)
            result.add(83, ir);
        for (const auto &ir : initial)
            result.add(90, ir);
        for (const auto &ir : followup)
            result.add(739, ir);
    }

    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

// Synthetic Dragon reward contract only. Native relocation and actual room entry are separate live invocations.
struct DragonQuestScripts {
    std::array<EvtInstruction, 65> initial;
    std::array<EvtInstruction, 31> followup;

    DragonQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 75, 3);
        for (int step : {1, 3}) {
            initial[step].opcode = EVENT_SetCanShowDialogItem;
            initial[step].data.can_show_npc_dialogue = step == 3;
            initial[step + 1].opcode = EVENT_EndCanShowDialogItem;
        }
        who(initial, 5, CHOOSE_PARTY);
        var(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 540, 9);
        text(initial, 7, 701);
        var(initial, 9, EVENT_Compare, VAR_QBits_QuestsDone, 22, 11);
        var(initial, 10, EVENT_Compare, VAR_QBits_QuestsDone, 21, 13);
        text(initial, 11, 702);
        jump(initial, 12, 15);
        text(initial, 13, 703);
        jump(initial, 14, 15);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 15 + 9 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_DRAGON), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 27);
            jump(initial, start + 4, start + 9);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_GREAT_WYRM));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 26);
            var(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 540);
        }
        who(initial, 60, CHOOSE_PARTY); // Both fifth branches reach this selector.
        var(initial, 61, EVENT_Subtract, VAR_QBits_QuestsDone, 74);
        for (int step : {62, 63}) {
            initial[step].opcode = EVENT_SetNPCTopic;
            initial[step].data.npc_topic_descr = {step == 62 ? 21 : 66, 2, 736};
        }
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 26, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 27, 5);
        text(followup, 3, 704);
        text(followup, 5, 705);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_DRAGON), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 27);
            jump(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_GREAT_WYRM));
            var(followup, start + 5, EVENT_Add, VAR_Award, 26);
        }
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &ir : initial)
            result.add(62, ir);
        for (const auto &ir : followup)
            result.add(736, ir);
    }

    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

// Dark Elf's rescue dialogue and separate house follow-up have different selectors and terminal flag writes.
struct DarkElfQuestScripts {
    std::array<EvtInstruction, 46> initial;
    std::array<EvtInstruction, 32> followup;

    DarkElfQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        text(initial, 0, 801);
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 1 + 8 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_DARK_ELF), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 20);
            jump(initial, start + 4, start + 8);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_PATRIARCH));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 19);
        }
        var(initial, 41, EVENT_Subtract, VAR_QBits_QuestsDone, 39);
        var(initial, 42, EVENT_Add, VAR_QBits_QuestsDone, 40);
        var(initial, 43, EVENT_Add, VAR_QBits_QuestsDone, 430);
        initial[44].opcode = EVENT_SetNPCTopic;
        initial[44].data.npc_topic_descr = {55, 1, 38};
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 19, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 20, 5);
        text(followup, 3, 802);
        text(followup, 5, 803);
        var(followup, 6, EVENT_Subtract, VAR_QBits_QuestsDone, 39);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 7 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_DARK_ELF), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 20);
            jump(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_PATRIARCH));
            var(followup, start + 5, EVENT_Add, VAR_Award, 19);
        }
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &ir : initial)
            result.add(25, ir);
        for (const auto &ir : followup)
            result.add(733, ir);
    }

    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

// Independent typed GF-D3 grammar; copied synthetic original blocks, not native script bytes or text.
EvtProgram repairedDarkElfProgram() {
    auto native = DarkElfQuestScripts();
    EvtProgram result;
    native.initial[0].data.text_id = 27;
    for (size_t i = 0; i < 45; ++i)
        result.add(25, native.initial[i]);
    EvtInstruction move(EVENT_MoveNPC);
    move.gameTitle = GameTitle::MM8;
    move.step = 45;
    move.data.npc_move_descr = {55, static_cast<HouseId>(0)};
    result.add(25, move);
    auto end = native.initial[45];
    end.step = 46;
    result.add(25, end);
    native.followup[3].opcode = EVENT_Jmp;
    native.followup[3].target_step = 32;
    native.followup[5].data.text_id = 920;
    for (const auto &ir : native.followup)
        result.add(733, ir);
    for (int step = 32; step <= 36; ++step) {
        EvtInstruction ir(EVENT_Exit);
        ir.gameTitle = GameTitle::MM8;
        ir.step = step;
        if (step == 32) {
            ir.opcode = EVENT_Compare;
            ir.data.variable_descr = {VAR_QBits_QuestsDone, 40};
            ir.target_step = 35;
        } else if (step == 33 || step == 35) {
            ir.opcode = EVENT_ShowMessage;
            ir.data.text_id = step == 33 ? 919 : 920;
        }
        result.add(733, ir);
    }
    return result;
}

// Independent typed Lich grammar. Synthetic reply IDs deliberately differ from the selected native resources.
struct LichQuestScripts {
    std::array<EvtInstruction, 4> bootstrap;
    std::array<EvtInstruction, 81> initial;
    std::array<EvtInstruction, 56> followup;

    LichQuestScripts() {
        for (auto route : {std::span<EvtInstruction>(bootstrap), std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        const auto var = [](auto &route, int step, EvtOpcode op, EvtVariable type, int value, int target = 0) {
            route[step].opcode = op;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        const auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        const auto jump = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        const auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        text(bootstrap, 0, 901);
        var(bootstrap, 1, EVENT_Add, VAR_QBits_QuestsDone, 82);
        bootstrap[2].opcode = EVENT_SetNPCTopic;
        bootstrap[2].data.npc_topic_descr = {74, 0, 89};
        who(initial, 0, CHOOSE_PARTY);
        var(initial, 1, EVENT_Compare, VAR_PlayerItemInHands, 611, 4);
        text(initial, 2, 902);
        for (int slot = 0; slot < 5; ++slot) {
            const int check = 4 + 5 * slot;
            who(initial, check, targets[slot]);
            var(initial, check + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_NECROMANCER), check + 3);
            jump(initial, check + 2, slot == 4 ? 30 : check + 5);
            var(initial, check + 3, EVENT_Compare, VAR_PlayerItemInHands, 628, slot == 3 ? 27 : slot == 4 ? 30 : check + 5);
            if (slot < 4)
                jump(initial, check + 4, 28);
            const int reward = 31 + 9 * slot;
            who(initial, reward, targets[slot]);
            var(initial, reward + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_NECROMANCER), reward + 5);
            var(initial, reward + 2, EVENT_Add, VAR_Experience, 25000);
            var(initial, reward + 3, EVENT_Add, VAR_Award, 35);
            jump(initial, reward + 4, reward + 9);
            var(initial, reward + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_LICH));
            var(initial, reward + 6, EVENT_Add, VAR_Experience, 35000);
            var(initial, reward + 7, EVENT_Add, VAR_Award, 34);
            var(initial, reward + 8, EVENT_Subtract, VAR_PlayerItemInHands, 628);
        }
        text(initial, 28, 903);
        text(initial, 30, 904);
        who(initial, 76, CHOOSE_PARTY);
        var(initial, 77, EVENT_Subtract, VAR_PlayerItemInHands, 611);
        var(initial, 78, EVENT_Subtract, VAR_QBits_QuestsDone, 82);
        initial[79].opcode = EVENT_SetNPCTopic;
        initial[79].data.npc_topic_descr = {74, 0, 742};
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 34, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 35, 5);
        text(followup, 3, 905);
        text(followup, 5, 906);
        for (int slot = 1; slot < 5; ++slot) {
            const int check = 6 + 5 * (slot - 1);
            who(followup, check, targets[slot]);
            var(followup, check + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_NECROMANCER), check + 3);
            jump(followup, check + 2, slot == 4 ? 25 : check + 5);
            var(followup, check + 3, EVENT_Compare, VAR_PlayerItemInHands, 628, slot == 3 ? 24 : slot == 4 ? 27 : check + 5);
            if (slot < 4)
                jump(followup, check + 4, 25);
            const int reward = 27 + 7 * (slot - 1);
            who(followup, reward, targets[slot]);
            var(followup, reward + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_NECROMANCER), reward + 4);
            var(followup, reward + 2, EVENT_Add, VAR_Award, 35);
            jump(followup, reward + 3, reward + 7);
            var(followup, reward + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_LICH));
            var(followup, reward + 5, EVENT_Add, VAR_Award, 34);
            var(followup, reward + 6, EVENT_Subtract, VAR_PlayerItemInHands, 628);
        }
        text(followup, 25, 903);
    }

    void appendTo(EvtProgram &result) const {
        for (const auto &[event, route] : {std::pair{86, std::span<const EvtInstruction>(bootstrap)},
                                        {89, std::span<const EvtInstruction>(initial)}, {738, std::span<const EvtInstruction>(followup)}})
            for (const auto &ir : route)
                result.add(event, ir);
    }
    EvtProgram program() const {
        EvtProgram result;
        appendTo(result);
        return result;
    }
};

mm8::ClassFormNativeContext nativeContext() {
    mm8::ClassFormNativeContext result;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        result.names[cls] = "Synthetic native";
        result.classes.manaAttribute[cls] = mm8::ManaAttribute::None;
        for (auto &stat : result.classes.startingStats[cls])
            stat = {13, 25, 1, 1};
    }
    return result;
}

const mm8::ClassFormIdentity source{4, mm8::ClassFormRef{"example:dragoon", 1}};
const mm8::ClassFormIdentity target{7, mm8::ClassFormRef{"example:promoted", 2}};
const mm8::ClassFormIdentity honorary{4, mm8::ClassFormRef{"example:scholar", 3}};

mm8::ClassFormCatalog forms(bool edges = true) {
    const auto context = nativeContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    std::vector<mm8::ClassFormDefinition> definitions;
    for (const auto &identity : {source, target, honorary})
        definitions.push_back({identity, native.resolve(identity.nativeShadow).rules, {}});
    definitions[0].promotions = {{target}, {{5, std::nullopt}}};
    if (!edges)
        definitions[0].promotions.clear();
    return mm8::ClassFormCatalog(GameTitle::MM8, context, definitions);
}

mm8::PromotionQuestScope scope(int eventId = 58) {
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 19, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 2, "d16.blv"};
}

std::vector<mm8::PromotionQuestBindingDefinition> bindings() {
    using enum mm8::PromotionQuestRole;
    return {{scope(), {{source, PROMOTION_QUEST_ROLE_PROMOTE, target}, {honorary, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
                      {target, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}}},
        {scope(735), {{target, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}, {source, PROMOTION_QUEST_ROLE_PROMOTE, target},
                      {honorary, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}}}};
}

mm8::PromotionQuestScope clericScope(int eventId = 81) {
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 72, MM8NpcTopicSurface::HOUSE, 390, 390, 7, 2, "out07.odm"};
}

std::vector<mm8::PromotionQuestBindingDefinition> clericBindings() {
    auto result = bindings();
    result[0].scope = clericScope(81);
    result[1].scope = clericScope(737);
    return result;
}

mm8::PromotionQuestScope trollScope(int eventId = 36) {
    const bool followup = eventId == 734;
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, followup ? 80 : 56, MM8NpcTopicSurface::HOUSE,
        339, 339, 4, followup ? 0 : 1, "out04.odm"};
}

std::vector<mm8::PromotionQuestBindingDefinition> trollBindings() {
    auto result = bindings();
    result[0].scope = trollScope(36);
    result[1].scope = trollScope(734);
    return result;
}

mm8::PromotionQuestScope minotaurScope(int eventId = 71) {
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 71, MM8NpcTopicSurface::HOUSE, 418, 418, 35, 0, "d24.blv"};
}

std::vector<mm8::PromotionQuestBindingDefinition> minotaurBindings() {
    auto result = bindings();
    result[0].scope = minotaurScope(71);
    result[1].scope = minotaurScope(740);
    return result;
}

mm8::PromotionQuestScope vampireScope(int eventId = 90) {
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 75, MM8NpcTopicSurface::HOUSE, 360, 360, 6, 1, "out06.odm"};
}

std::vector<mm8::PromotionQuestBindingDefinition> vampireBindings() {
    auto result = bindings();
    result[0].scope = vampireScope(90);
    result[1].scope = vampireScope(739);
    return result;
}

mm8::PromotionQuestScope dragonScope(int eventId = 62, size_t site = 0) {
    const std::array<mm8::PromotionQuestScope, 3> sites = {
        mm8::PromotionQuestScope{GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 21, MM8NpcTopicSurface::HOUSE, 178, 178, 28, 2, "d17.blv"},
        mm8::PromotionQuestScope{GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 66, MM8NpcTopicSurface::HOUSE, 175, 175, 20, 2, "d09.blv"},
        mm8::PromotionQuestScope{GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 66, MM8NpcTopicSurface::HOUSE, 178, 178, 28, 2, "d17.blv"}};
    return sites.at(site);
}

std::vector<mm8::PromotionQuestBindingDefinition> dragonBindings() {
    std::vector<mm8::PromotionQuestBindingDefinition> result;
    for (size_t site = 0; site < 3; ++site) {
        auto pair = bindings();
        pair[0].scope = dragonScope(62, site);
        pair[1].scope = dragonScope(736, site);
        result.insert(result.end(), pair.begin(), pair.end());
    }
    return result;
}

mm8::PromotionQuestScope darkElfScope(int eventId = 25) {
    if (eventId == 25)
        return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 55, MM8NpcTopicSurface::STREET, 0, 0, 7, 1, "out07.odm"};
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 52, MM8NpcTopicSurface::HOUSE, 304, 304, 3, 2, "out03.odm"};
}

std::vector<mm8::PromotionQuestBindingDefinition> darkElfBindings() {
    auto result = bindings();
    result[0].scope = darkElfScope(25);
    result[1].scope = darkElfScope(733);
    return result;
}

mm8::PromotionQuestScope lichScope(int event = 89) {
    const bool followup = event == 738;
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, event, followup ? 75 : 74, MM8NpcTopicSurface::HOUSE,
        followup ? 360 : 355, followup ? 360 : 355, 6, followup ? 2 : 0, "out06.odm"};
}

std::vector<mm8::PromotionQuestBindingDefinition> lichBindings() {
    auto result = bindings();
    result[0].scope = lichScope(89);
    result[1].scope = lichScope(738);
    return result;
}

mm8::PromotionQuestScope relocatedKnightScope(int event, size_t site) {
    if (site == 0)
        return scope(event);
    if (site == 1)
        return {GameTitle::MM8, EVT_SOURCE_GLOBAL, event, 65, MM8NpcTopicSurface::HOUSE, 175, 175, 20, 2, "d09.blv"};
    if (site == 2)
        return {GameTitle::MM8, EVT_SOURCE_GLOBAL, event, 65, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 2, "d16.blv"};
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, event, 64, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 0, "d16.blv"};
}

std::vector<mm8::PromotionQuestBindingDefinition> relocatedKnightBindings() {
    std::vector<mm8::PromotionQuestBindingDefinition> result;
    for (size_t site = 0; site < 4; ++site) {
        for (const auto &definition : bindings()) {
            if (site == 3 && definition.scope.eventId == 58)
                continue; // The independently placed substitute authors only follow-up735 in its first column.
            auto copied = definition;
            copied.scope = relocatedKnightScope(copied.scope.eventId, site);
            result.push_back(std::move(copied));
        }
    }
    return result;
}

} // namespace
