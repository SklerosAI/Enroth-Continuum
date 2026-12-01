#include <array>
#include <memory>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8SpecialJump.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/ObjectTable.h"

#include "Utility/Exception.h"

UNIT_TEST(MM8SpecialJump, CurrentSpriteOwnershipRequiresLiveMatchingNativeDescriptor) {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    ObjectTable objects;
    objects.pObjects.resize(2);
    objects.pObjects[1].uObjectID = SPRITE_570;
    std::array<SpriteObject, 2> sprites;
    sprites[1].spriteId = SPRITE_570;
    sprites[1].uObjectDescID = 1;
    party->uFlags |= static_cast<PartyFlag>(0x800);
    party->mm8CarriedSpriteIndex = 1;
    EXPECT_NO_THROW(mm8::validateSpriteCarrier(*party, sprites, objects));
    for (int index : {-1, 0, 2, INT32_MAX}) {
        party->mm8CarriedSpriteIndex = index;
        EXPECT_THROW(mm8::validateSpriteCarrier(*party, sprites, objects), Exception);
    }
    party->mm8CarriedSpriteIndex = 1;
    sprites[1].uObjectDescID = 0;
    EXPECT_THROW(mm8::validateSpriteCarrier(*party, sprites, objects), Exception);
    sprites[1].uObjectDescID = 2;
    EXPECT_THROW(mm8::validateSpriteCarrier(*party, sprites, objects), Exception);
    sprites[1].uObjectDescID = 1;
    objects.pObjects[1].uObjectID = SPRITE_NULL;
    EXPECT_THROW(mm8::validateSpriteCarrier(*party, sprites, objects), Exception);
    objects.pObjects[1].uObjectID = SPRITE_570;
    sprites[1].spriteId = SPRITE_NULL;
    EXPECT_THROW(mm8::validateSpriteCarrier(*party, sprites, objects), Exception);
}

UNIT_TEST(MM8SpecialJump, ReleaseClearsOnlyCarrierOwnershipAndNeverReplacesCharacterStorage) {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    party->pCharacters.setActiveRosterIds(std::array<size_t, 5>{49, 7, 0, 12, 28});
    Character *body = &party->pCharacters[4];
    party->pos = Vec3f(10, 20, 30);
    party->velocity = Vec3f(40, 50, 60);
    party->uFlags = PARTY_FLAG_AIRBORNE | PARTY_FLAG_JUMPING | static_cast<PartyFlag>(0x800);
    party->mm8CarriedSpriteIndex = 17;
    mm8::releaseSpriteCarrier(party.get());
    EXPECT_EQ(party->uFlags, PARTY_FLAG_AIRBORNE | PARTY_FLAG_JUMPING);
    EXPECT_EQ(party->mm8CarriedSpriteIndex, -1);
    EXPECT_EQ(party->pos, Vec3f(10, 20, 30));
    EXPECT_EQ(party->velocity, Vec3f(40, 50, 60));
    EXPECT_EQ(&party->pCharacters[4], body);
    EXPECT_EQ(party->pCharacters.rosterIdAt(0), 49u);
    party->mm8CarriedSpriteIndex = INT32_MIN;
    ObjectTable empty;
    EXPECT_NO_THROW(mm8::validateSpriteCarrier(*party, {}, empty)); // Inactive bits are not source references.
    party->pCharacters.configureForTitle(GameTitle::MM7);
    EXPECT_THROW(mm8::validateSpriteCarrier(*party, {}, empty), Exception);
}
