#include "MM8SpecialJump.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/ObjectTable.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr PartyFlag carrierFlag = static_cast<PartyFlag>(0x800);

void releaseSpriteCarrier(Party *party) {
    party->uFlags &= ~carrierFlag;
    party->mm8CarriedSpriteIndex = -1;
}

void validateSpriteCarrier(const Party &party, std::span<const SpriteObject> sprites, const ObjectTable &objects) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8)
        throw Exception("MM8 sprite carrier requires its title-owned Party");
    if (!(party.uFlags & carrierFlag))
        return;
    const int index = party.mm8CarriedSpriteIndex;
    if (index < 0 || static_cast<size_t>(index) >= sprites.size())
        throw Exception("MM8 active sprite carrier has no current-map sprite");
    const SpriteObject &sprite = sprites[index];
    if (sprite.spriteId != SPRITE_570 || !sprite.uObjectDescID || sprite.uObjectDescID >= objects.pObjects.size() ||
        objects.pObjects[sprite.uObjectDescID].uObjectID != SPRITE_570)
        throw Exception("MM8 active sprite carrier has an incompatible current-map descriptor");
}

void specialJump(int yaw, int pitch, int speed) {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        throw Exception("SpecialJump needs the MM8 runtime");
    if (pParty->uFlags & carrierFlag)
        return; // Native44AB60..6D ignores a second launch while already carried.
    SpriteObject sprite;
    sprite.spriteId = SPRITE_570;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(SPRITE_570);
    sprite.vPosition = pParty->pos + Vec3f(0, 0, pParty->mm8DefaultHeight / 2);
    sprite.field_22_glow_radius_multiplier = 0;
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition); // Native499F5F runs for both map types.
    const int index = sprite.Create(yaw, pitch, speed, 0);
    pParty->mm8CarriedSpriteIndex = index;
    if (index == -1)
        return;
    pParty->uFlags |= carrierFlag;
    pAudioPlayer->playSound(static_cast<SoundId>(11040), SOUND_MODE_UI);
}

void releaseSpriteCarrierFor(size_t spriteIndex) {
    if (engine && engine->gameTitle() == GameTitle::MM8 && pParty && (pParty->uFlags & carrierFlag) &&
        pParty->mm8CarriedSpriteIndex >= 0 && static_cast<size_t>(pParty->mm8CarriedSpriteIndex) == spriteIndex)
        releaseSpriteCarrier(pParty);
}

void followSpriteCarrier() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !(pParty->uFlags & carrierFlag))
        return;
    validateSpriteCarrier(*pParty, pSpriteObjects, *pObjectTable);
    pParty->pos = pSpriteObjects[pParty->mm8CarriedSpriteIndex].vPosition;
}

} // namespace mm8
