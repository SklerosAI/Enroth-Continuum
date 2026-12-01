#include "Engine/Graphics/Overlays.h"

#include <algorithm>
#include <bit>
#include <cstdint>

#include "Utility/Exception.h"

#include "Engine/Engine.h"

#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/TurnEngine/TurnEngine.h"


#include "Sprites.h"


ActiveOverlayList *pActiveOverlayList = new ActiveOverlayList;  // idb

// inlined
//----- (mm6c::0045BD50) --------------------------------------------------
void ActiveOverlayList::Reset() {
    for (unsigned int i = 0; i < 50; ++i) pOverlays[i].Reset();
}

//----- (004418B6) --------------------------------------------------------
int ActiveOverlayList::_4418B6(int uOverlayID, Pid pid, Duration animLength, int fpDamageMod, int16_t projSize) {
    if (engine && engine->gameTitle() == GameTitle::MM8) {
        auto slot = std::ranges::find_if(pOverlays, [](const ActiveOverlay &record) { return record.animLength <= 0; });
        if (slot == pOverlays.end())
            return 0;
        if (pOverlayTable->overlays.empty())
            throw Exception("MM8 overlay allocation has no definition-zero fallback");
        size_t index = 0;
        for (size_t candidate = 0; candidate < pOverlayTable->overlays.size(); ++candidate) {
            const int id = std::bit_cast<int16_t>(pOverlayTable->overlays[candidate].uOverlayID);
            if (id == uOverlayID) {
                index = candidate;
                break;
            }
        }
        if (index > INT16_MAX || animLength.ticks() < INT32_MIN || animLength.ticks() > INT32_MAX)
            throw Exception("MM8 overlay allocation exceeds its native scalar widths");
        int64_t ticks = animLength.ticks();
        if (ticks == 0) {
            const int frame = std::bit_cast<int16_t>(pOverlayTable->overlays[index].uSpriteFramesetID);
            if (frame < 0 || static_cast<size_t>(frame) >= pSpriteFrameTable->pSpriteSFrames.size())
                throw Exception("MM8 overlay definition has no bound sprite frame");
            ticks = pSpriteFrameTable->pSpriteSFrames[frame].animationLength.ticks();
        }
        ActiveOverlay staged = *slot;
        staged.mm8OpaqueWord = 0; // Native allocation differs from record Reset, which preserves this word.
        staged.screenSpaceX = 0;
        staged.screenSpaceY = 0;
        staged.pid = pid;
        staged.indexToOverlayTable = static_cast<int16_t>(index);
        staged.spriteFrameTime = 0;
        staged.animLength = std::bit_cast<int16_t>(static_cast<uint16_t>(ticks));
        staged.fpDamageMod = fpDamageMod;
        staged.projSize = projSize;
        *slot = staged;
        mm8Redraw = 1;
        return 1; // Native allocation returns success, not its physical handle.
    }
    Duration v11;    // dx@11

    for (unsigned int i = 0; i < 50; ++i) {
        if (this->pOverlays[i].animLength <= 0) {
            this->pOverlays[i].screenSpaceY = 0;
            this->pOverlays[i].screenSpaceX = 0;
            this->pOverlays[i].pid = pid;
            int indexer = 0;
            for (; indexer < (signed int)pOverlayTable->overlays.size(); ++indexer) {
                if (uOverlayID == pOverlayTable->overlays[indexer].uOverlayID) break;
            }
            this->pOverlays[i].indexToOverlayTable = indexer;
            this->pOverlays[i].spriteFrameTime = 0;
            if (animLength) {
                v11 = animLength;
            } else {
                v11 = pSpriteFrameTable->pSpriteSFrames[pOverlayTable->overlays[indexer].uSpriteFramesetID].animationLength;
            }
            this->pOverlays[i].animLength = v11.ticks();
            this->pOverlays[i].fpDamageMod = fpDamageMod;
            this->pOverlays[i].projSize = projSize;
            return true;
        }
    }
    return 0;
}

//----- (0045855F) --------------------------------------------------------
void ActiveOverlay::Reset() {
    this->indexToOverlayTable = 0;
    this->spriteFrameTime = 0;
    this->animLength = 0;
    this->screenSpaceX = 0;
    this->screenSpaceY = 0;
    this->pid = Pid();
    this->projSize = 0;
    this->fpDamageMod = 65536;
}

//----- (004584B8) --------------------------------------------------------
ActiveOverlay::ActiveOverlay() { this->Reset(); }

void mm8::setTravelOverlayHidden(ActiveOverlayList *overlays, uint16_t handle, bool hidden) {
    if (handle == 0)
        return;
    if (handle > overlays->pOverlays.size())
        throw Exception("MM8 travel overlay handle exceeds the owned native bank");
    ActiveOverlay &record = overlays->pOverlays[handle - 1];
    uint16_t bits = std::bit_cast<uint16_t>(record.projSize);
    bits = hidden ? bits | 1u : bits & ~1u;
    record.projSize = std::bit_cast<int16_t>(bits);
}

void mm8::validateOverlayHandle(int handle) {
    if (handle < 0 || handle > 50)
        throw Exception("MM8 overlay handle is outside its owned native bank");
}

void mm8::releaseBuffOverlay(ActiveOverlayList *overlays, uint16_t handle) {
    // Some personal buffs use this WORD as metadata (Hammerhands uses skill level), not an allocated handle.
    // Release only an owned record rather than reproduce the native out-of-bank write for higher words.
    if (handle == 0 || handle > overlays->pOverlays.size())
        return;
    overlays->pOverlays[handle - 1].Reset();
    overlays->mm8Redraw = 1;
}
