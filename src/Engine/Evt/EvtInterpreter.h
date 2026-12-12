#pragma once

#include <optional>
#include <vector>

#include <tl/generator.hpp>

#include "Engine/Evt/EvtContext.h"
#include "Engine/Evt/EvtContinuation.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"

#include "Library/Geometry/Vec.h"

class Character;
class RandomEngine;

/**
 * What an instruction tells the interpreter to do next.
 */
enum class EvtFlowType {
    EVT_FLOW_NEXT,  // Go on with the next step.
    EVT_FLOW_JUMP,  // Go on with the step in `EvtFlow::target`.
    EVT_FLOW_STOP,  // End the event.
    EVT_FLOW_YIELD, // The event pauses here, and the dialogue it opened resumes it at the next step if the player goes on.
};
using enum EvtFlowType;

/**
 * Where an event goes after one of its instructions ran.
 */
struct EvtFlow {
    EvtFlowType type = EVT_FLOW_NEXT;
    int target = 0; // Step to go on with, for `EVT_FLOW_JUMP`.
};

/**
 * Whether an event started a map transition.
 */
enum class EvtTransition {
    EVT_TRANSITION_NONE,    // The party stays on this map.
    EVT_TRANSITION_STARTED, // The map's leave events are due once the event ends.
};
using enum EvtTransition;

// EvtInterpreter
class EvtInterpreter {
 public:
     /**
      * @param context                  Event to run, and what it runs for.
      */
     void prepare(EvtContext context);

     /**
      * @param startStep                Step to start from.
      * @return                         Whether the event started a map transition.
      */
     [[nodiscard]] EvtTransition execute(int startStep);

     /**
      * Runs only the commands that decide whether an NPC's scripted topic is listed, `OnCanShowDialogItemCmp`,
      * `SetCanShowDialogItem` and `EndCanShowDialogItem`, and skips the rest.
      *
      * @return                         Whether the topic is listed. A script that never decides lists it.
      */
     [[nodiscard]] bool canShowTopic();

     [[nodiscard]] bool isValid();

     /**
      * @param ir                       Instruction to run.
      * @return                         Where the event goes after this instruction.
      */
     [[nodiscard]] EvtFlow executeInstruction(EvtInstruction ir);

 private:
     /**
      * @param step                     Step to run.
      * @return                         Step to run next, or -1 when the event is done.
      */
     [[nodiscard]] int executeStep(int step);

     /**
      * @param step                     Step to check.
      * @return                         Step to check next, or -1 once the script has decided.
      */
     [[nodiscard]] int checkTopicStep(int step);

     /**
      * @param step                     Step to resume from.
      * @return                         Continuation for the dialogue the current instruction opens.
      */
     [[nodiscard]] EvtContinuation continuation(int step) const;

     /** MM8 native class assignment validates the whole selected instruction before any identity or feedback. */
     [[nodiscard]] EvtFlow executeMM8ClassAssignment(const EvtInstruction &ir);

     /**
      * Logs an error naming the event and step when the command's value is out of range for its variable.
      *
      * @param ir                       A compare, set, add or subtract command.
      * @return                         Whether the value is in range.
      */
     [[nodiscard]] bool validateVariableValue(const EvtInstruction &ir) const;

     /**
      * @param step                     Step to look up.
      * @return                         Instruction at that step, or `nullptr` if the event has none.
      */
     [[nodiscard]] const EvtInstruction *instructionAt(int step) const;

     /** Capture an authored bookshelf choice while leaving its common event continuation to execute once. */
     [[nodiscard]] std::optional<EvtFlow> captureBookshelfReward(const EvtInstruction &ir);

     /** Resolve an MM7 Telekinesis active target without changing explicit fixed, party or random targets. */
     [[nodiscard]] EvtTargetCharacter resolveTarget(EvtTargetCharacter who) const;

     /**
      * @return                         Index of the character the event runs for as the active one. With nobody
      *                                 active an MM6 event uses its stand-in, see `iterateCharacters`, and otherwise
      *                                 this is -1.
      */
     int activeMemberIndex();

     /**
      * @return                         The member an MM6/MM8 event runs for while nobody is active. MM8 picks on uninterrupted entry; MM6 on first use.
      */
     EvtTargetCharacter activeStandIn();

     /**
      * @param who                      Characters that a command targets.
      * @param rng                      Random engine for `CHOOSE_RANDOM`.
      * @return                         Characters to run the command for. When an MM6/MM8 event runs with nobody active,
      *                                 the active character is one member who can act, picked on first use and kept
      *                                 for the rest of the run.
      */
     tl::generator<Character &> iterateCharacters(EvtTargetCharacter who, RandomEngine *rng);

     /**
      * @param who                      Characters that a variable command targets.
      * @param variable                 Variable of the command.
      * @param rng                      Random engine for `CHOOSE_RANDOM`.
      * @return                         Characters to run the command for. For a party variable this is just the first
      *                                 targeted character, since the whole party shares one value.
      */
     tl::generator<Character &> iterateCharacters(EvtTargetCharacter who, EvtVariable variable, RandomEngine *rng);

 private:
     EvtContext _context;
     std::vector<EvtInstruction> _events;
     bool _canShowTopic = true;
     EvtTransition _transition = EVT_TRANSITION_NONE;
     EvtTargetCharacter _who = CHOOSE_PARTY;
     bool _pickActiveStandIn = false;
     std::optional<EvtTargetCharacter> _activeStandIn;
};

void spawnMonsters(int16_t typeindex, int16_t level, int count,
    Vec3f pos, int group, int uUniqueName);
