#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/ActorEnums.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ObjectTable.h"

#include "Utility/Exception.h"

static MM8MapEntityBindings referenceBindings() {
    MM8MapEntityBindings result;
    result.monsters = {{1, {}}, {149, {}}};
    result.frames = {{false, 0, 0}, {true, 8, 16}, {false, 8, 0}};
    result.objects = {{0, 0, true, false}, {1010, 1, false, true}, {2020, 0, true, false}};
    result.spells = {0, 1, 2};
    result.hostilityGroups = {0, 1, 50};
    result.uniqueNameCount = 131;
    result.npcCount = 551;
    return result;
}

static Actor_MM7 referenceActor() {
    Actor_MM7 actor{};
    actor.monsterInfo.id = 1;
    actor.hp = 100;
    actor.monsterInfo.hp = 100;
    actor.aiState = std::to_underlying(Standing);
    actor.monsterInfo.spell1SkillMastery = 1;
    actor.monsterInfo.spell2SkillMastery = 0x82;
    return actor;
}

static SpriteObject_MM7 referenceSprite() {
    SpriteObject_MM7 sprite{};
    sprite.spriteId = 1010;
    sprite.objectDescId = 1;
    sprite.spell_caster_pid = Pid(OBJECT_Character, 49).packed();
    sprite.spell_target_pid = Pid::actor(0).packed();
    sprite.uSpellID = 2;
    sprite.spell_skill = std::to_underlying(MASTERY_MASTER);
    return sprite;
}

static MM8MapEntityShape referenceShape() {
    MM8MapEntityShape shape;
    shape.indoor = true;
    shape.sectorCount = 1;
    shape.doorCount = 1;
    shape.decorationCount = 1;
    shape.indoorFaceCount = 1;
    shape.occupiedCharacterCount = 1;
    return shape;
}

UNIT_TEST(MM8MapEntityReferences, CopiedBindingsStableRosterSourcesAndRawDormantPayloads) {
    auto bindings = referenceBindings();
    const MM8MapEntityContext context(GameTitle::MM8, bindings);
    bindings.monsters.clear();
    bindings.frames.clear();
    bindings.objects.clear();
    std::array actors = {referenceActor(), referenceActor()};
    actors[1].aiState = std::to_underlying(Removed);
    actors[1].currentActionAnimation = UINT16_MAX;
    actors[1].monsterInfo.spell1Id = 255;
    actors[1].summonerId = UINT32_MAX;
    std::array sprites = {referenceSprite(), SpriteObject_MM7{}};
    sprites[1].spriteId = UINT16_MAX;
    sprites[1].uSpellID = INT32_MIN;
    sprites[1].spell_skill = INT32_MAX;
    sprites[1].spell_target_pid = UINT32_MAX;
    sprites[1].spell_caster_pid = UINT32_MAX;
    const auto originalActors = actors;
    const auto originalSprites = sprites;
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, sprites, context, referenceShape()));
    EXPECT_EQ(std::memcmp(actors.data(), originalActors.data(), sizeof(actors)), 0);
    EXPECT_EQ(std::memcmp(sprites.data(), originalSprites.data(), sizeof(sprites)), 0);
}

UNIT_TEST(MM8MapEntityReferences, LateActorResourceEnumAndJoinedSkillRefusalsDoNotConstructOrMutate) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    const std::vector<std::function<void(Actor_MM7 &)>> invalid = {
        [](auto &actor) { actor.monsterInfo.id = 2; },
        [](auto &actor) { actor.monsterId = 2; },
        [](auto &actor) { actor.npcId = 551; },
        [](auto &actor) { actor.npcId = -1; },
        [](auto &actor) { actor.uniqueNameIndex = 131; },
        [](auto &actor) { actor.uniqueNameIndex = -1; },
        [](auto &actor) { actor.hostilityGroup = 51; },
        [](auto &actor) { actor.hostilityGroup = UINT32_MAX; },
        [](auto &actor) { actor.aiState = 20; },
        [](auto &actor) { actor.currentActionAnimation = 8; },
        [](auto &actor) { actor.monsterInfo.spell1SkillMastery = 0x40; },
        [](auto &actor) { actor.monsterInfo.spell2SkillMastery = 0x8001; },
        [](auto &actor) { actor.monsterInfo.spell2SkillMastery = 0x1C1; },
        [](auto &actor) { actor.monsterInfo.movementType = 6; },
        [](auto &actor) { actor.monsterInfo.aiType = 4; },
        [](auto &actor) { actor.monsterInfo.hostilityType = 5; },
        [](auto &actor) { actor.monsterInfo.attack1Type = 11; },
        [](auto &actor) { actor.monsterInfo.attack2MissileType = 12; },
        [](auto &actor) { actor.monsterInfo.specialAttackType = 24; },
        [](auto &actor) { actor.monsterInfo.specialAbilityType = 4; },
        [](auto &actor) { actor.monsterInfo.treasureLevel = 7; },
        [](auto &actor) { actor.monsterInfo.treasureLevel = 1; actor.monsterInfo.treasureType = 48; },
        [](auto &actor) { actor.monsterInfo.specialAbilityType = 2; actor.monsterInfo.field_3C_some_special_attack = 1; },
        [](auto &actor) { actor.monsterInfo.spell1UseChance = 1; actor.monsterInfo.spell1Id = 1; },
        [](auto &actor) { actor.monsterInfo.spell1UseChance = 1; actor.monsterInfo.spell1Id = 3; },
        [](auto &actor) { actor.summonerId = Pid(OBJECT_Character, 50).packed(); },
        [](auto &actor) { actor.lastCharacterIdToHit = Pid::actor(2).packed(); },
    };
    for (const auto &mutate : invalid) {
        std::array actors = {referenceActor(), referenceActor()};
        mutate(actors[1]);
        const auto original = actors;
        EXPECT_THROW(validateMM8MapEntityReferences(actors, {}, context, referenceShape()), Exception);
        EXPECT_EQ(std::memcmp(actors.data(), original.data(), sizeof(actors)), 0);
    }
}

UNIT_TEST(MM8MapEntityReferences, SpriteResourceAndConsumedRoleFailuresAreCheckedBeforePublication) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    const std::array actors = {referenceActor()};
    const std::vector<std::function<void(SpriteObject_MM7 &)>> invalid = {
        [](auto &sprite) { sprite.objectDescId = 3; },
        [](auto &sprite) { sprite.spriteId = 1011; },
        [](auto &sprite) { sprite.uSpellID = 3; },
        [](auto &sprite) { sprite.spell_skill = 5; },
        [](auto &sprite) { sprite.spell_skill = -1; },
        [](auto &sprite) { sprite.spellCasterAbility = 5; },
        [](auto &sprite) { sprite.spell_caster_pid = Pid::actor(1).packed(); },
        [](auto &sprite) { sprite.spell_caster_pid = Pid(OBJECT_Character, 50).packed(); },
        [](auto &sprite) { sprite.spell_caster_pid |= 0x10000; },
        [](auto &sprite) { sprite.spell_target_pid = Pid(OBJECT_Character, 1).packed(); },
        [](auto &sprite) { sprite.spell_target_pid = Pid::actor(1).packed(); },
        [](auto &sprite) { sprite.spell_target_pid = Pid::sprite(2).packed(); },
        [](auto &sprite) { sprite.spell_target_pid = Pid::decoration(1).packed(); },
        [](auto &sprite) { sprite.spell_target_pid = Pid::face(1).packed(); },
        [](auto &sprite) { sprite.spell_target_pid = Pid::door(1).packed(); },
        [](auto &sprite) { sprite.uSectorID = 1; },
        [](auto &sprite) { sprite.uSectorID = -1; },
    };
    for (const auto &mutate : invalid) {
        std::array sprites = {referenceSprite(), referenceSprite()};
        mutate(sprites[1]);
        const auto original = sprites;
        EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, referenceShape()), Exception);
        EXPECT_EQ(std::memcmp(sprites.data(), original.data(), sizeof(sprites)), 0);
    }
}

UNIT_TEST(MM8MapEntityReferences, AttachedDescriptorZeroStillRequiresStrictActorTarget) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    const std::array actors = {referenceActor()};
    std::array<SpriteObject_MM7, 1> sprites{};
    sprites[0].uAttributes = std::to_underlying(SPRITE_ATTACHED_TO_HEAD);
    sprites[0].spell_target_pid = Pid::actor(0).packed();
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, sprites, context, referenceShape()));
    sprites[0].spell_target_pid = Pid::actor(1).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, referenceShape()), Exception);
    sprites[0].spell_target_pid = Pid(OBJECT_Character, 0).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, referenceShape()), Exception);
}

UNIT_TEST(MM8MapEntityReferences, OutdoorPackedFacesSourceSentinelAndFiveTargetsKeepDistinctDomains) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    const std::array actors = {referenceActor()};
    std::array sprites = {referenceSprite()};
    auto shape = referenceShape();
    shape.indoor = false;
    shape.modelFaceCounts = {1, 2};
    shape.occupiedCharacterCount = 5;
    sprites[0].spell_caster_pid = Pid::sprite(1000).packed();
    sprites[0].spell_target_pid = Pid::face((1 << 6) | 1).packed();
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape));
    sprites[0].spell_target_pid = Pid(OBJECT_Character, 4).packed();
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape));
    sprites[0].spell_target_pid = Pid(OBJECT_Character, 5).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape), Exception);
    sprites[0].spell_target_pid = Pid::face((1 << 6) | 2).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape), Exception);
    sprites[0].spell_target_pid = Pid::face(2 << 6).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape), Exception);
}

UNIT_TEST(MM8MapEntityReferences, ConsumedAnimationRootsCheckTerminalFramesAndOutdoorDeadSavedFrame) {
    const std::array sprites = {referenceSprite()};
    std::array actors = {referenceActor()};
    auto shape = referenceShape();
    auto bindings = referenceBindings();
    bindings.frames[2].hasMore = true;
    const MM8MapEntityContext unterminated(GameTitle::MM8, bindings);
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, unterminated, shape), Exception);
    bindings = referenceBindings();
    bindings.objects[1].frame = 3;
    const MM8MapEntityContext badObjectFrame(GameTitle::MM8, bindings);
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, badObjectFrame, shape), Exception);
    bindings = referenceBindings();
    bindings.monsters[0].preparedFrames[7] = 3;
    const MM8MapEntityContext badMonsterFrame(GameTitle::MM8, bindings);
    EXPECT_THROW(validateMM8MapEntityReferences(actors, {}, badMonsterFrame, shape), Exception);
    const MM8MapEntityContext valid(GameTitle::MM8, referenceBindings());
    actors[0].aiState = std::to_underlying(Dead);
    actors[0].spriteIds[std::to_underlying(ANIM_Dead)] = 3;
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, {}, valid, shape));
    shape.indoor = false;
    EXPECT_THROW(validateMM8MapEntityReferences(actors, {}, valid, shape), Exception);
    actors[0].aiState = std::to_underlying(Stoned);
    EXPECT_THROW(validateMM8MapEntityReferences(actors, {}, valid, shape), Exception);
}

UNIT_TEST(MM8MapEntityReferences, ProductionFactoryCopiesPopulatedRowsAndPreparedNameResolution) {
    auto stats = std::make_unique<MonsterStats>();
    auto monsters = std::make_unique<MonsterList>();
    auto spells = std::make_unique<SpellStats>();
    auto hostility = std::make_unique<HostilityTable>();
    stats->infos[static_cast<MonsterId>(1)].name = "synthetic populated monster";
    monsters->monsters[static_cast<MonsterId>(1)].internalMonsterName = "synthetic description";
    monsters->monsters[static_cast<MonsterId>(1)].spriteNames[ANIM_Standing] = "fixture";
    stats->infos[static_cast<MonsterId>(2)].name = "missing description";
    SpriteFrameTable frames;
    frames.pSpriteSFrames.resize(2);
    frames.pSpriteSFrames[1].spriteName = "fixture";
    frames.pSpriteEFrames = {1};
    ObjectTable objects;
    objects.pObjects.resize(1);
    const auto context = makeMM8MapEntityContext(GameTitle::MM8, *stats, *monsters, objects, frames, *spells, *hostility, 551);
    EXPECT_EQ(context.bindings().monsters.size(), 1);
    EXPECT_TRUE(std::ranges::contains(context.bindings().spells, std::to_underlying(SPELL_BOW_ARROW)));
    EXPECT_EQ(context.bindings().monsters[0].preparedFrames[0], 1);
    EXPECT_EQ(context.bindings().monsters[0].preparedFrames[7], 0);
    frames.pSpriteSFrames.clear();
    stats->infos[static_cast<MonsterId>(1)].name.clear();
    const std::array actors = {referenceActor()};
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, {}, context, referenceShape()));
    auto otherActors = actors;
    otherActors[0].monsterInfo.id = 2;
    EXPECT_THROW(validateMM8MapEntityReferences(otherActors, {}, context, referenceShape()), Exception);
    EXPECT_THROW(makeMM8MapEntityContext(GameTitle::MM7, *stats, *monsters, objects, frames, *spells, *hostility, 551), Exception);
}

UNIT_TEST(MM8MapEntityReferences, RejectsForeignTitleAmbiguousBindingsAndForeignPartyShape) {
    auto bindings = referenceBindings();
    EXPECT_THROW(MM8MapEntityContext(GameTitle::MM7, bindings), Exception);
    bindings.monsters.push_back(bindings.monsters.front());
    EXPECT_THROW(MM8MapEntityContext(GameTitle::MM8, bindings), Exception);
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    auto shape = referenceShape();
    shape.nativeRosterCount = 51;
    EXPECT_THROW(validateMM8MapEntityReferences({}, {}, context, shape), Exception);
    shape = referenceShape();
    shape.occupiedCharacterCount = 6;
    EXPECT_THROW(validateMM8MapEntityReferences({}, {}, context, shape), Exception);
}

UNIT_TEST(MM8MapEntityReferences, NoneSpellWithNonzeroChanceHasNoReachedMonsterCastConsumer) {
    MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    auto actor = referenceActor();
    actor.monsterInfo.spell1Id = std::to_underlying(SPELL_NONE);
    actor.monsterInfo.spell1UseChance = 100;
    actor.monsterInfo.spell2Id = std::to_underlying(SPELL_NONE);
    actor.monsterInfo.spell2UseChance = 100;
    EXPECT_NO_THROW(validateMM8MapEntityReferences(std::span(&actor, 1), {}, context, referenceShape()));
}

UNIT_TEST(MM8MapEntityReferences, DirectRestoreChecksEveryConsumedSavedFrameAndKeepsRemovedPayloadsOpaque) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    std::array actors = {referenceActor(), referenceActor()};
    auto shape = referenceShape();
    shape.preserveSavedActorFrames = true;
    actors[1].aiState = std::to_underlying(Removed);
    std::fill(std::begin(actors[1].spriteIds), std::end(actors[1].spriteIds), UINT16_MAX);
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, {}, context, shape));
    actors[0].spriteIds[std::to_underlying(ANIM_GotHit)] = UINT16_MAX;
    EXPECT_THROW(validateMM8MapEntityReferences(actors, {}, context, shape), Exception);
}

UNIT_TEST(MM8MapEntityReferences, AdditionalCharacterSourcesRequireAnExplicitValidatedBankAndPidBounds) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    auto shape = referenceShape();
    shape.nativeRosterCount = 52;
    std::array actors = {referenceActor()};
    actors[0].summonerId = Pid(OBJECT_Character, 51).packed();
    std::array sprites = {referenceSprite()};
    sprites[0].spell_caster_pid = Pid(OBJECT_Character, 50).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape), Exception);
    shape.allowExtendedRoster = true;
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape));
    actors[0].lastCharacterIdToHit = Pid(OBJECT_Character, 52).packed();
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape), Exception);
    actors[0].lastCharacterIdToHit = 0;
    shape.nativeRosterCount = size_t{Pid::ID_MAX} + 2;
    EXPECT_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape), Exception);
    shape.nativeRosterCount = size_t{Pid::ID_MAX} + 1;
    actors[0].summonerId = Pid(OBJECT_Character, Pid::ID_MAX).packed();
    EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, sprites, context, shape));
    shape.nativeRosterCount = 49;
    EXPECT_THROW(validateMM8MapEntityReferences({}, {}, context, shape), Exception);
}

UNIT_TEST(MM8MapEntityReferences, ActiveCannonRequiresItsOwnedEventPacketAndFirstDescriptor) {
    auto bindings = referenceBindings();
    bindings.objects = {{0, 0, true, false}, {560, 1, false, true}, {560, 2, false, true}, {561, 1, false, false}};
    bindings.spells.push_back(std::to_underlying(SPELL_MM8_CANNONBALL));
    const MM8MapEntityContext context(GameTitle::MM8, bindings);
    SpriteObject_MM7 cannon{};
    cannon.spriteId = 560;
    cannon.objectDescId = 1;
    cannon.uAttributes = std::to_underlying(SPRITE_IGNORE_RANGE);
    cannon.uSpellID = std::to_underlying(SPELL_MM8_CANNONBALL);
    cannon.spell_level = 1;
    cannon.spell_skill = std::to_underlying(MASTERY_EXPERT);
    cannon.spell_caster_pid = Pid::sprite(1000).packed();
    const auto check = [&](const SpriteObject_MM7 &sprite) {
        const std::array sprites = {sprite};
        validateMM8MapEntityReferences({}, sprites, context, referenceShape());
    };
    EXPECT_NO_THROW(check(cannon));
    const std::vector<std::function<void(SpriteObject_MM7 &)>> invalid = {
        [](auto &s) { s.spell_caster_pid = Pid(OBJECT_Character, 0).packed(); },
        [](auto &s) { s.spell_caster_pid = Pid::sprite(0).packed(); },
        [](auto &s) { s.spell_target_pid = Pid(OBJECT_Character, 0).packed(); },
        [](auto &s) { s.spriteId = 1010; },
        [](auto &s) { s.objectDescId = 2; }, // A later duplicate has different native object properties.
        [](auto &s) { s.containing_item.itemId = 1; },
        [](auto &s) { s.uAttributes = 0; },
        [](auto &s) { s.spell_level = -1; },
        [](auto &s) { s.spell_level = 256; },
        [](auto &s) { s.spell_skill = 0; },
        [](auto &s) { s.spell_skill = 5; },
    };
    for (const auto &mutate : invalid) {
        auto changed = cannon;
        mutate(changed);
        const auto before = changed;
        EXPECT_THROW(check(changed), Exception);
        EXPECT_EQ(std::memcmp(&before, &changed, sizeof(changed)), 0);
    }
    cannon.spriteId = 561;
    cannon.objectDescId = 3;
    EXPECT_NO_THROW(check(cannon)); // A defined impact visual can remain after its queue has been consumed.
    for (int ability : {-1, 5}) {
        auto invalidImpact = cannon;
        invalidImpact.spellCasterAbility = ability;
        EXPECT_THROW(check(invalidImpact), Exception); // Active visuals must match the runtime cannon packet contract.
    }
    bindings.spells.pop_back();
    const MM8MapEntityContext missingSpell(GameTitle::MM8, bindings);
    const std::array unbound = {cannon};
    EXPECT_THROW(validateMM8MapEntityReferences({}, unbound, missingSpell, referenceShape()), Exception);
    cannon.objectDescId = 0;
    cannon.spell_level = INT32_MIN;
    cannon.spell_skill = INT32_MAX;
    cannon.spell_caster_pid = -1;
    EXPECT_NO_THROW(check(cannon)); // Removed dormant payloads are still retained, not consumed as live packets.
}

UNIT_TEST(MM8MapEntityReferences, NativeSecondGemSelectorRemainsAnActiveActorConsumerThroughEveryTier) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    for (int tier = 1; tier <= 6; ++tier) {
        auto actor = referenceActor();
        actor.monsterInfo.treasureLevel = tier;
        actor.monsterInfo.treasureType = 47;
        const std::array actors = {actor};
        EXPECT_NO_THROW(validateMM8MapEntityReferences(actors, {}, context, referenceShape()));
        EXPECT_EQ(actors[0].monsterInfo.treasureType, 47);
        EXPECT_EQ(actors[0].monsterInfo.treasureLevel, tier);
    }
}


UNIT_TEST(MM8MapEntityReferences, NativeLevelSevenScrollTupleRetainsItsMetadataWithoutAdmittingOtherSeventhTierKinds) {
    const MM8MapEntityContext context(GameTitle::MM8, referenceBindings());
    auto actor = referenceActor();
    actor.monsterInfo.treasureLevel = 7;
    actor.monsterInfo.treasureType = 43;
    const auto original = actor;
    EXPECT_NO_THROW(validateMM8MapEntityReferences(std::array{actor}, {}, context, referenceShape()));
    EXPECT_EQ(std::memcmp(&actor, &original, sizeof(actor)), 0);
    for (int type : {0, 1, 42, 44, 47}) {
        actor.monsterInfo.treasureType = type;
        EXPECT_THROW(validateMM8MapEntityReferences(std::array{actor}, {}, context, referenceShape()), Exception);
    }
    actor.monsterInfo.treasureType = 43;
    actor.monsterInfo.treasureLevel = 8;
    EXPECT_THROW(validateMM8MapEntityReferences(std::array{actor}, {}, context, referenceShape()), Exception);
}
