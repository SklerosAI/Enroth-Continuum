#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "MM8OreTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Timer.h"
#include "Engine/AttackList.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Random/Random.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/ItemGrid.h"
#include "Utility/ScopeGuard.h"
#include "Library/Random/RandomEngine.h"

#include "Testing/Game/GameTest.h"
#include "GameTestCommon.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);

static void createMindVampire(EngineController &game) {
    // Creates the MM8 hero as a Vampire who also takes Mind Magic, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 12; face++) { // Up to the first Vampire face.
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill4"); // Mind Magic, after Dagger, Axe, Shield and Leather.
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    ASSERT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_MIND_TELEPATHY));
    ASSERT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_VAMPIRE_LIFEDRAIN));
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

GAME_TEST(MM8Spells, SharedSpellPaysMM8Cost) {
    // MM8 Telepathy cost MM7's 4 spell points instead of MM8's 1, and played Mind Blast's sound. MM8 has no spellbook
    // page yet, so the cast is the message the spellbook's second click sends.
    createMindVampire(game);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int monster = game.spawnMonster(pParty->pos + ahead * 600, static_cast<MonsterId>(4), SPAWN_DUMMY)->id; // A Lizardman Soldier.
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_MIND_TELEPATHY);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(mpTape.delta(), -1);
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(15000));
    EXPECT_MISSES(soundsTape.flatten(), static_cast<SoundId>(15030));
}

GAME_TEST(MM8Spells, RacialSpellWithoutSpellPoints) {
    // A Vampire short of spell points for Lifedrain hit the cast switch's assert. MM8 plays the fail sound with no
    // text and spends nothing, and the recovery stays at what picking the target set. MM8 has no spellbook page yet, so
    // the cast is the message the spellbook's second click sends.
    createMindVampire(game);
    pParty->pCharacters[0].mana = 4; // Lifedrain costs 5.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int monster = game.spawnMonster(pParty->pos + ahead * 600, static_cast<MonsterId>(4), SPAWN_DUMMY)->id; // A Lizardman Soldier.
    auto monsterHpTape = actorTapes.hp(monster);
    auto mpTape = charTapes.mp(0);
    auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castFromSpellbook(game, SPELL_VAMPIRE_LIFEDRAIN);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(mpTape, tape(4));
    EXPECT_EQ(monsterHpTape.size(), 1);
    EXPECT_EQ(recoveryTape.max(), 300_ticks);
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_MISSES(soundsTape.flatten(), static_cast<SoundId>(20000));
    EXPECT_EQ(statusTape, tape(std::string("Select Target"), std::string("Lizardman Soldier"))); // The picker's text, then the monster under the cursor.
}

namespace water_earth_test {
constexpr std::array<size_t, 5> roster = {0, 7, 11, 28, 49};
int attempts = 0;
class UpperRolls : public RandomEngine {
 public:
    int random(int hi) override { return hi - 1; }
    float randomFloat() override { return 0.5f; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};
class Boundary : public EngineCallObserver {
 public:
    explicit Boundary(bool held) : old(engine->callObserver), message(held ? UIMSG_SpellScrollUse : UIMSG_CastSpellFromBook) {
        engine->callObserver = this;
    }
    ~Boundary() override { engine->callObserver = old; }
    int hits = 0;
    Time stamp;
 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) && *static_cast<const UIMessageType *>(data) == message) {
            ++hits;
            gameTimer->setPaused(true); // Actual source input, before ordinary effect publication.
            stamp = pParty->GetPlayingTime();
        }
        if (old)
            old->dispatch(call, type, data);
    }
    EngineCallObserver *old;
    UIMessageType message;
};
struct Cast {
    int parent = -1;
    SpriteId sprite = SPRITE_NULL;
    SpellId spell = SPELL_NONE;
    Pid owner;
    Time stamp;
};
void scene(EngineController &game, bool clearBuffs = true) {
    game.goToGame();
    pParty->takeHoldingItem();
    clearActorsForTest(); // Independent declared geometry, not corpse-removal or natural map-refill credit.
    pSpriteObjects.clear();
    attackList.clear();
    engine->config->debug.NoActors.setValue(true);
    if (clearBuffs)
        pParty->pPartyBuffs.fill(SpellBuff{});
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.health = body.mana = 1000;
        body.timeToRecovery = 0_ticks;
        body.inventory.clear();
    }
    gameTimer->setPaused(true);
    pParty->_viewYaw = 0;
    pParty->_viewPitch = 0;
}
int target(EngineController &game, float distance = 600, float side = 0) {
    Actor *a = game.spawnMonster(pParty->pos + Vec3f(distance, side, 0), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY);
    a->hp = a->monsterInfo.hp = 10000;
    a->monsterInfo.level = a->monsterInfo.ac = 0;
    a->monsterInfo.resWater = a->monsterInfo.resEarth = a->monsterInfo.resPhysical = 0;
    return a->id;
}
void begin(EngineController &game, int caster, int native, Mastery rank, bool held, Cast *out, int level = 5) {
    const SpellId spell = *mm8::engineSpell(native);
    auto &body = pParty->pCharacters[caster];
    body.classType = CLASS_MM8_LICH;
    body.mm8ClassForm.reset();
    body.conditions.resetAll();
    body.health = body.mana = 1000;
    body.timeToRecovery = 0_ticks;
    body.setSkillValue(skillForSpell(spell), CombinedSkillValue(level, rank));
    body.setSpellKnown(spell);
    pParty->setActiveCharacterIndex(caster);
    out->spell = spell;
    out->owner = mm8::worldCharacterSource(pParty->pCharacters, caster);
    Boundary boundary(held);
    if (held) {
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(299 + native), 0x80000005u);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xE4);
        ASSERT_EQ(mm8::spellForScroll(scroll.itemId), spell);
        pParty->setHoldingItem(scroll); // Explicit legal physical-source acquisition.
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(caster) + Pointi(31, 40));
        game.tick(3);
    } else {
        game.castSpell(caster, spell);
        game.tick();
    }
    ++attempts;
    ASSERT_EQ(boundary.hits, 1);
    out->stamp = boundary.stamp;
}
void paid(int caster, int native, Mastery rank, bool held, bool refused = false) {
    const auto &exe = mm8::executable();
    const int fee = exe.i16(0x4F6860 + 20 * native + 2 * (std::to_underlying(rank) - 1));
    EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - (held || refused ? 0 : fee));
    EXPECT_EQ(pParty->pCharacters[caster].timeToRecovery > 0_ticks, !refused);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL); // Effect refusals consume an admitted source, selector cancel is separate.
    EXPECT_TRUE(pParty->pCharacters[caster].knowsSpell(*mm8::engineSpell(native)));
}
void cast(EngineController &game, int caster, int native, Mastery rank, bool held, int actor, Cast *out, bool refused = false, int level = 5) {
    const auto bags = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(begin(game, caster, native, rank, held, out, level));
    if (pGUIWindow_CastTargetedSpell) {
        ASSERT_GE(actor, 0);
        game.pointMouseAtActor(actor);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    paid(caster, native, rank, held, refused);
    EXPECT_EQ(ore_test::ownedItems(*pParty), bags);
    EXPECT_EQ(pParty->GetGold(), gold);
    out->sprite = ::spriteForSpell(out->spell);
    for (size_t i = 0; i < pSpriteObjects.size(); ++i)
        if (pSpriteObjects[i].spriteId == out->sprite && pSpriteObjects[i].spell_caster_pid == out->owner) {
            out->parent = i;
            EXPECT_EQ(pSpriteObjects[i].uSpellID, out->spell);
            EXPECT_EQ(pSpriteObjects[i].spell_level, 5);
            EXPECT_EQ(pSpriteObjects[i].spell_skill, held ? MASTERY_MASTER : rank);
        }
}
void impact(EngineController &game, const Cast &cast, int frames = 600) {
    ASSERT_GE(cast.parent, 0);
    gameTimer->setPaused(false);
    for (int frame = 0; frame < frames && pSpriteObjects[cast.parent].uObjectDescID &&
            pSpriteObjects[cast.parent].spriteId == cast.sprite; ++frame)
        game.tick();
    gameTimer->setPaused(true);
    EXPECT_TRUE(!pSpriteObjects[cast.parent].uObjectDescID || pSpriteObjects[cast.parent].spriteId != cast.sprite);
}
void bolt(EngineController &game, int caster, int native, bool held, bool immune) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int hit = target(game);
    const int other = target(game, 900, 300);
    if (native == 26) {
        pActors[hit].monsterInfo.resWater = immune ? 200 : 0;
        pActors[hit].monsterInfo.resEarth = 200;
    } else {
        pActors[hit].monsterInfo.resEarth = immune ? 200 : 0;
        pActors[hit].monsterInfo.resPhysical = 200; // Original spells.txt37/39 use Earth, unrelated Physical immunity is inert.
    }
    game.tick(2);
    const Mastery rank = native == 39 ? MASTERY_EXPERT : MASTERY_NOVICE;
    Cast shot;
    ASSERT_NO_FATAL_FAILURE(cast(game, caster, native, rank, held, hit, &shot));
    ASSERT_GE(shot.parent, 0);
    EXPECT_EQ(pSpriteObjects[shot.parent].initialPosition.z, pParty->pos.z + pParty->height / (native == 39 ? 2 : 3));
    ASSERT_NO_FATAL_FAILURE(impact(game, shot));
    EXPECT_EQ(pActors[hit].hp < 10000, !immune);
    EXPECT_EQ(pActors[other].hp, 10000);
}
void poison(EngineController &game, int caster, Mastery rank, bool held) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int hit = target(game, 900);
    game.tick(2);
    Cast shot;
    ASSERT_NO_FATAL_FAILURE(cast(game, caster, 24, rank, held, hit, &shot));
    const int count = held ? 5 : 2 * std::to_underlying(rank) - 1;
    ASSERT_EQ(pSpriteObjects.size(), count);
    std::vector<int> yaw;
    for (const auto &s : pSpriteObjects) {
        EXPECT_EQ(s.spell_caster_pid, shot.owner);
        EXPECT_EQ(s.spriteId, SPRITE_SPELL_WATER_POISON_SPRAY);
        EXPECT_EQ(s.spell_level, 5);
        EXPECT_EQ(s.spell_skill, held ? MASTERY_MASTER : rank);
        const int angle = (TrigLUT.atan2(s.vVelocity.x, s.vVelocity.y) - s.uFacing) & TrigLUT.uDoublePiMask;
        yaw.push_back(angle > 1024 ? angle - 2048 : angle); // Fan offsets use the real retained caster's central aim.
    }
    std::ranges::sort(yaw);
    EXPECT_EQ(std::adjacent_find(yaw.begin(), yaw.end()), yaw.end());
    for (int index = 0; index < count; ++index) {
        const int expected = count == 1 ? 0 : -170 + index * (341 / (count - 1)); // Original60degree integer fan.
        EXPECT_LE(std::abs(yaw[index] - expected), 1);
    }
    ASSERT_NO_FATAL_FAILURE(impact(game, shot));
    // Every fan has a center projectile. Collision, not count alone, proves the real outgoing consumer.
    gameTimer->setPaused(false);
    game.tick(20);
    gameTimer->setPaused(true);
    EXPECT_LT(pActors[hit].hp, 10000);
}
void fragments(EngineController &game, int caster, int native, Mastery rank, bool held) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int hit = native == 32 ? target(game, 600) : -1;
    game.tick(2);
    Cast shot;
    ASSERT_NO_FATAL_FAILURE(cast(game, caster, native, rank, held, hit, &shot));
    ASSERT_GE(shot.parent, 0);
    if (native == 43) {
        EXPECT_GT(pSpriteObjects[shot.parent].vVelocity.z, 0);
        EXPECT_EQ(pSpriteObjects[shot.parent].uFacing, pParty->_viewYaw);
    }
    ASSERT_NO_FATAL_FAILURE(impact(game, shot));
    const SpriteId fallout = native == 32 ? SPRITE_SPELL_WATER_ICE_BLAST_FALLOUT : SPRITE_SPELL_EARTH_DEATH_BLOSSOM_FALLOUT;
    const int count = native == 32 ? (!held && rank == MASTERY_GRANDMASTER ? 9 : 7) : 7;
    int children = 0;
    for (size_t i = 0; i < pSpriteObjects.size(); ++i) {
        if (i == shot.parent)
            continue;
        const auto &s = pSpriteObjects[i];
        if (s.spell_caster_pid != shot.owner || s.uSpellID != shot.spell)
            continue;
        ++children;
        EXPECT_TRUE(s.spriteId == fallout || s.spriteId == static_cast<SpriteId>(std::to_underlying(fallout) - 1));
        EXPECT_EQ(s.spell_level, 5);
        EXPECT_EQ(s.spell_skill, held ? MASTERY_MASTER : rank);
    }
    // Count creation records after the real parent impact, including a child that already collided this frame.
    EXPECT_EQ(children, count);
    if (native == 32) {
        gameTimer->setPaused(false);
        game.tick(10);
        gameTimer->setPaused(true);
        EXPECT_LT(pActors[hit].hp, 10000);
    }
}
} // namespace water_earth_test

namespace water_earth_test {
void rock(EngineController &game, int caster, Mastery rank, bool held) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    // Native4070 is no-gravity/no-bounce. A real model wall reflects it, terrain must not invent a vertical bounce.
    const auto wall = std::ranges::find_if(pOutdoor->faces, [](const BLVFace &face) {
        return std::abs(face.facePlane.normal.z) < 0.1f && face.facePlane.normal.xy().length() > 0.5f &&
            face.boundingBox.z2 - face.boundingBox.z1 > 200 && face.vertexIds.size() >= 4 &&
            !(face.attributes & FACE_TriggerByObject);
    });
    ASSERT_NE(wall, pOutdoor->faces.end());
    const Vec3f center = wall->boundingBox.center();
    const Vec2f normal = wall->facePlane.normal.xy() / wall->facePlane.normal.xy().length();
    const Vec3f standing(center.x + normal.x * 300, center.y + normal.y * 300, center.z - pParty->height / 3);
    const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
    game.teleportTo(engine->_currentLoadedMapId, standing, yaw, 0); // Declared geometry, not travel credit.
    gameTimer->setPaused(true);
    Cast shot;
    ASSERT_NO_FATAL_FAILURE(cast(game, caster, 41, rank, held, -1, &shot));
    ASSERT_GE(shot.parent, 0);
    const auto flags = pObjectTable->pObjects[pSpriteObjects[shot.parent].uObjectDescID].uFlags;
    EXPECT_TRUE(flags & OBJECT_DESC_NO_GRAVITY);
    EXPECT_FALSE(flags & OBJECT_DESC_BOUNCE);
    ASSERT_LT(dot(pSpriteObjects[shot.parent].vVelocity.xy(), normal), 0);
    bool reflected = false;
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 100 && pSpriteObjects[shot.parent].uObjectDescID; ++frame) {
        game.tick();
        if (dot(pSpriteObjects[shot.parent].vVelocity.xy(), normal) > 0) {
            reflected = true;
            break;
        }
    }
    gameTimer->setPaused(true);
    const auto &final = pSpriteObjects[shot.parent];
    ASSERT_TRUE(reflected) << fmt::format("position({},{},{}) velocity({},{},{}) descriptor{}",
        final.vPosition.x, final.vPosition.y, final.vPosition.z, final.vVelocity.x, final.vVelocity.y, final.vVelocity.z, final.uObjectDescID);
    ASSERT_EQ(pSpriteObjects[shot.parent].spriteId, SPRITE_SPELL_EARTH_ROCK_BLAST);
    const auto &rock = pSpriteObjects[shot.parent];
    Vec3f direction = rock.vVelocity;
    direction.normalize();
    const Vec3f contact = rock.vPosition + direction * 200;
    const Vec3f sideways(-direction.y, direction.x, 0);
    const int hit = target(game);
    const int near = target(game);
    const int far = target(game);
    for (auto [id, side] : {std::pair{hit, 0}, std::pair{near, 100}, std::pair{far, 1200}})
        pActors[id].pos = contact + side * sideways - Vec3f(0, 0, pActors[id].height / 2);
    // Independent static cylinders in the admitted rock's future path isolate the post-wall real collision.
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(impact(game, shot));
    gameTimer->setPaused(false);
    game.tick(4); // The ordinary attack list consumes the published explosion.
    gameTimer->setPaused(true);
    EXPECT_LT(pActors[hit].hp, 10000);
    EXPECT_LT(pActors[near].hp, 10000);
    EXPECT_EQ(pActors[far].hp, 10000);
}
void distortion(EngineController &game, int caster, int save) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int hit = target(game);
    const int other = target(game, 900, 300);
    pActors[hit].hp = 1000;
    pActors[hit].monsterInfo.resEarth = save == 0 ? 0 : save == 1 ? 199 : 200;
    game.tick(2);
    Cast shot;
    ASSERT_NO_FATAL_FAILURE(cast(game, caster, 44, MASTERY_GRANDMASTER, false, hit, &shot));
    EXPECT_EQ(pActors[hit].hp, save == 0 ? 650 : 1000); // Original43962C: currentHP*(25+2*rank)/100 at rank5.
    EXPECT_EQ(pActors[other].hp, 10000);
    EXPECT_EQ(pActors[hit].massDistortionTime != 0_ticks, save == 0);
}
using Buff = std::tuple<Time, Mastery, uint16_t, uint16_t, int, bool>;
Buff state(PartyBuff key) {
    const auto &b = pParty->pPartyBuffs[key];
    return {b.expireTime, b.skillMastery, b.power, b.overlayId, b.caster, b.isGM};
}
void buff(EngineController &game, int caster, int native, Mastery rank) {
    ASSERT_NO_FATAL_FAILURE(scene(game, false));
    const PartyBuff key = native == 25 ? PARTY_BUFF_RESIST_WATER : native == 36 ? PARTY_BUFF_RESIST_EARTH : PARTY_BUFF_STONE_SKIN;
    pParty->pPartyBuffs[key].Reset();
    const Attribute resistance = native == 25 ? ATTRIBUTE_RESIST_WATER : ATTRIBUTE_RESIST_EARTH;
    std::array<int, 5> base;
    for (int slot = 0; slot < 5; ++slot) {
        const auto &body = pParty->pCharacters[slot];
        // Preserve unclamped terms. A negative Speed bonus hidden by baseline AC0 still precedes the spell and final clamp.
        base[slot] = native == 38 ? body.sACModifier + body.GetMagicalBonus(ATTRIBUTE_AC_BONUS) +
            body.GetItemsBonus(ATTRIBUTE_AC_BONUS) + body.GetParameterBonus(body.GetActualSpeed()) + body.GetSkillBonus(ATTRIBUTE_AC_BONUS) :
            body.GetActualResistance(resistance);
    }
    Cast castResult;
    ASSERT_NO_FATAL_FAILURE(cast(game, caster, native, rank, false, -1, &castResult));
    const auto &b = pParty->pPartyBuffs[key];
    const int power = native == 38 ? 10 : 20;
    const Duration duration = native != 38 ? Duration::fromHours(5) : rank == MASTERY_EXPERT ? Duration::fromMinutes(85) :
        rank == MASTERY_MASTER ? Duration::fromMinutes(135) : Duration::fromHours(6);
    EXPECT_EQ(b.expireTime, castResult.stamp + duration);
    EXPECT_EQ(b.power, power);
    EXPECT_EQ(b.skillMastery, rank);
    EXPECT_EQ(b.overlayId, pParty->pCharacters.rosterIdAt(caster) + 1);
    EXPECT_EQ(b.caster, -1);
    EXPECT_FALSE(b.isGM);
    for (int slot = 0; slot < 5; ++slot)
        EXPECT_EQ(native == 38 ? pParty->pCharacters[slot].GetActualAC() : pParty->pCharacters[slot].GetActualResistance(resistance),
            native == 38 ? std::max(0, base[slot] + power) : base[slot] + power);
}
void weakerAndExpiry(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(scene(game, false));
    for (int native : {25, 36, 38}) {
        const PartyBuff key = native == 25 ? PARTY_BUFF_RESIST_WATER : native == 36 ? PARTY_BUFF_RESIST_EARTH : PARTY_BUFF_STONE_SKIN;
        // Retain the prior actual first/fifth GM casts, never assign their effect or expiration.
        ASSERT_TRUE(pParty->pPartyBuffs[key].Active());
        const auto before = state(key);
        Cast castResult;
        ASSERT_NO_FATAL_FAILURE(cast(game, 0, native, native == 38 ? MASTERY_EXPERT : MASTERY_NOVICE, false, -1, &castResult, false, 1));
        EXPECT_EQ(state(key), before);
    }
    // All three buffs came from the preceding actual cast inputs. Expiration uses ordinary elapsed waits.
    const Time deadline = pParty->pPartyBuffs[PARTY_BUFF_STONE_SKIN].expireTime;
    gameTimer->setPaused(false);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 8 && pParty->GetPlayingTime() <= deadline; ++hour) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
    }
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.goToGame();
    game.tick(2);
    for (PartyBuff key : {PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_EARTH, PARTY_BUFF_STONE_SKIN})
        EXPECT_FALSE(pParty->pPartyBuffs[key].Active());
    for (const auto &body : pParty->pCharacters) {
        EXPECT_EQ(body.GetActualResistance(ATTRIBUTE_RESIST_WATER), body.GetBaseResistance(ATTRIBUTE_RESIST_WATER));
        EXPECT_EQ(body.GetActualResistance(ATTRIBUTE_RESIST_EARTH), body.GetBaseResistance(ATTRIBUTE_RESIST_EARTH));
        EXPECT_EQ(body.GetActualAC(), body.GetBaseAC());
    }
    gameTimer->setPaused(true);
}
void telekinesis(EngineController &game, int caster, int kind) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    if (kind == 2)
        for (auto &body : pParty->pCharacters)
            while (mm8::addItemById(&body.inventory, static_cast<ItemId>(200), std::to_underlying(ITEM_IDENTIFIED))) {}
    const auto before = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    int spriteId = -1;
    MM8ItemRecord expected;
    if (kind != 3) {
        Item item;
        mm8::setItemIdIntoNull(&item, static_cast<ItemId>(kind == 0 ? 187 : 2), 0x80000005u);
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xE4);
        if (kind == 0)
            item.goldAmount = 123;
        expected = ore_test::nativeItem(item);
        SpriteObject object;
        object.spriteId = pItemTable->items[item.itemId].spriteId;
        object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
        object.vPosition = pParty->pos + Vec3f(600, 0, 40);
        object.containing_item = item;
        spriteId = object.Create(0, 0, 0, 0); // Declared visible ground-item acquisition, not a native producer claim.
        ASSERT_GE(spriteId, 0);
        game.tick(2);
    }
    Cast result;
    ASSERT_NO_FATAL_FAILURE(begin(game, caster, 42, MASTERY_MASTER, false, &result));
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    if (kind == 3) {
        game.moveMouse({320, 50}); // Empty sky cannot satisfy native interactive-target admission.
        ASSERT_EQ(engine->PickMouseForTargeting().pid.type(), OBJECT_None);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_EQ(pParty->pCharacters[caster].mana, 1000);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_EQ(ore_test::ownedItems(*pParty), before);
        EXPECT_EQ(pParty->GetGold(), gold);
        return;
    }
    game.pointMouseAtSprite(spriteId);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid(OBJECT_Sprite, spriteId));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(pParty->pCharacters[caster].mana, 980);
    EXPECT_GT(pParty->pCharacters[caster].timeToRecovery, 0_ticks);
    EXPECT_EQ(pSpriteObjects[spriteId].uObjectDescID, 0);
    if (kind == 0) {
        EXPECT_EQ(pParty->GetGold(), gold + 123);
        EXPECT_EQ(ore_test::ownedItems(*pParty), before);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    } else if (kind == 2) {
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(ore_test::ownedItems(*pParty), before);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), expected);
    } else {
        EXPECT_EQ(pParty->GetGold(), gold);
        auto owned = ore_test::ownedItems(*pParty);
        const auto owner = std::ranges::find_if(owned, [&](const auto &bag) { return std::ranges::find(bag, expected) != bag.end(); });
        ASSERT_NE(owner, owned.end());
        const auto record = std::ranges::find(*owner, expected);
        owner->erase(record);
        EXPECT_EQ(owned, before);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
}
} // namespace water_earth_test


namespace water_utility_test {
namespace we = water_earth_test;
using Draw = std::pair<int, int>;
class Rolls : public RandomEngine {
 public:
    explicit Rolls(std::vector<Draw> draws) : draws(std::move(draws)) {}
    int random(int hi) override {
        if (used >= draws.size()) {
            ADD_FAILURE() << "Unexpected gameplay draw bound " << hi;
            return hi - 1;
        }
        const auto [bound, value] = draws[used++];
        EXPECT_EQ(hi, bound);
        EXPECT_GE(value, 0);
        EXPECT_LT(value, hi);
        return std::clamp(value, 0, hi - 1);
    }
    float randomFloat() override { return 0.5f; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
    std::vector<Draw> draws;
    size_t used = 0;
};
Item physical(int native) {
    Item item;
    mm8::setItemIdIntoNull(&item, static_cast<ItemId>(native), 0x80000001u);
    item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
    item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xE8);
    return item;
}
void supply(EngineController &game, int caster, const Item &item) {
    ASSERT_NO_FATAL_FAILURE(we::scene(game));
    for (auto &body : pParty->pCharacters)
        ASSERT_TRUE(body.inventory.tryAdd(physical(200)));
    auto &absent = pParty->pCharacters.rosterAt(42);
    absent.inventory.clear();
    ASSERT_TRUE(absent.inventory.tryAdd(physical(201))); // Retained unavailable owner must conserve its entire record too.
    ASSERT_TRUE(pParty->pCharacters[caster].inventory.tryAdd(item));
}
void apply(EngineController &game, int caster, int native, Mastery mastery, int level, ItemId item,
           const MM8ItemRecord &expected, std::vector<Draw> draws) {
    auto &body = pParty->pCharacters[caster];
    const auto entry = body.inventory.find(item);
    ASSERT_TRUE(entry);
    const auto before = ore_test::nativeItem(*entry);
    auto owners = ore_test::ownedItems(*pParty);
    const auto owner = we::roster[caster];
    ASSERT_EQ(std::ranges::count(owners[owner], before), 1);
    std::ranges::replace(owners[owner], before, expected);
    const auto cursor = ore_test::nativeItem(pParty->pPickedItem);
    const int gold = pParty->GetGold();
    we::Cast source;
    ASSERT_NO_FATAL_FAILURE(we::begin(game, caster, native, mastery, false, &source, level));
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(body.mana, 1000); // Native payment follows the real inventory target commit.
    RandomEngine *old = grng;
    Rolls scripted(std::move(draws));
    MM_AT_SCOPE_EXIT(grng = old);
    grng = &scripted;
    game.pressAndReleaseButton(BUTTON_LEFT,
        characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick(2);
    EXPECT_EQ(scripted.used, scripted.draws.size());
    we::paid(caster, native, mastery, false);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owners);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), cursor);
    EXPECT_EQ(pParty->GetGold(), gold);
    for (int slot = 0; slot < 5; ++slot)
        if (slot != caster) {
            EXPECT_EQ(pParty->pCharacters[slot].mana, 1000);
            EXPECT_EQ(pParty->pCharacters[slot].timeToRecovery, 0_ticks);
        }
    // Inventory enchantment feedback retains its window until the ordinary aura/escape timeout.
    for (int frame = 0; frame < 600 && ItemEnchantmentTimer > 0_ticks; ++frame)
        game.tick();
    EXPECT_EQ(ItemEnchantmentTimer, 0_ticks);
    game.goToGame();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}
void recharge(EngineController &game) {
    const auto &exe = mm8::executable();
    const double slope = std::bit_cast<float>(exe.u32(0x4EA554));
    int row = 0;
    for (auto [mastery, address, levels] : std::array<std::tuple<Mastery, uint32_t, std::array<int, 4>>, 3>{{
            {MASTERY_EXPERT, 0x4EA508, {1, 49, 50, 51}},
            {MASTERY_MASTER, 0x4EA498, {1, 29, 30, 31}},
            {MASTERY_GRANDMASTER, 0x4EA550, {1, 19, 20, 21}}}})
        for (int level : levels) {
            SCOPED_TRACE(fmt::format("Recharge mastery{} level{}", std::to_underlying(mastery), level));
            Item item = physical(152);
            item.maxCharges = item.numCharges = 19;
            const int caster = row++ % 2 ? 4 : 0;
            ASSERT_NO_FATAL_FAILURE(supply(game, caster, item));
            auto expected = ore_test::nativeItem(*pParty->pCharacters[caster].inventory.find(item.itemId));
            // 4295AE..429609 reads binary32 operands then4DC4BC temporarily selects x87 chop rounding.
            const double factor = std::min(1.0, level * slope + std::bit_cast<float>(exe.u32(address)));
            const int charges = static_cast<int>(19 * factor);
            expected.setRawDword(MM8ItemDword::CHARGES, charges);
            expected.setRawByte(MM8ItemByte::MAX_CHARGES, charges);
            expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) | 64);
            ASSERT_NO_FATAL_FAILURE(apply(game, caster, 28, mastery, level, item.itemId, expected, {}));
        }
    EXPECT_EQ(row, 12);
}
void enchant(EngineController &game) {
    // Native items86/89 are armor450/400 and24/36 are weapon250/225. No table/value mutation.
    EXPECT_EQ(pItemTable->items[static_cast<ItemId>(86)].baseValue, 450);
    EXPECT_EQ(pItemTable->items[static_cast<ItemId>(89)].baseValue, 400);
    EXPECT_EQ(pItemTable->items[static_cast<ItemId>(24)].baseValue, 250);
    EXPECT_EQ(pItemTable->items[static_cast<ItemId>(36)].baseValue, 225);
    int row = 0;
    auto one = [&](Mastery mastery, int kind, bool high = false) {
        const int caster = row++ % 2 ? 4 : 0;
        SCOPED_TRACE(fmt::format("Enchant mastery{} kind{} high{}", std::to_underlying(mastery), kind, high));
        Item item = physical(kind == 3 ? 24 : kind == 5 ? 36 : kind == 6 ? 89 : kind == 7 ? 152 : 86);
        if (kind == 4)
            item.flags |= ITEM_HARDENED;
        if (kind == 8)
            item.specialEnchantment = ITEM_ENCHANTMENT_OF_PROTECTION;
        if (kind == 9)
            item.standardEnchantment = ATTRIBUTE_MIGHT;
        if (kind == 10)
            item.standardEnchantmentStrength = 3;
        if (kind == 11)
            item.SetBroken();
        ASSERT_NO_FATAL_FAILURE(supply(game, caster, item));
        auto expected = ore_test::nativeItem(*pParty->pCharacters[caster].inventory.find(item.itemId));
        std::vector<Draw> draws;
        int level = kind == 3 || kind == 4 ? 1 : 10;
        if (kind <= 6) {
            draws.emplace_back(100, kind == 3 ? (high ? 10 : 9) : kind == 4 ? 10 : 0);
            const bool failed = (kind == 3 && high) || kind == 4 || kind == 5 || kind == 6;
            if (failed) {
                if (kind != 4)
                    expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) | 2);
            } else {
                const bool standard = kind == 0;
                draws.emplace_back(100, standard ? 79 : 80);
                if (standard) {
                    // Native armor weights sum145. The original >= comparison admits roll0 as bonus1.
                    draws.emplace_back(145, high ? 144 : 0);
                    const int low = mastery == MASTERY_MASTER ? 6 : 10;
                    const int top = mastery == MASTERY_MASTER ? 12 : 17;
                    draws.emplace_back(top - low + 1, high ? top - low : 0);
                    expected.setRawDword(MM8ItemDword::ENCHANTMENT, high ? 22 : 1);
                    expected.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, high ? top : low);
                } else {
                    const int sum = kind == 3 ? 245 : 130;
                    draws.emplace_back(sum, high ? sum - 1 : 0);
                    expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, kind == 3 ? 4 : high ? 72 : 1);
                }
                expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) | 32);
            }
        }
        ASSERT_NO_FATAL_FAILURE(apply(game, caster, 30, mastery, level, item.itemId, expected, std::move(draws)));
    };
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (bool high : {false, true})
            ASSERT_NO_FATAL_FAILURE(one(mastery, 0, high));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_MASTER, 1));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_GRANDMASTER, 1, true));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_MASTER, 3));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_GRANDMASTER, 3, true));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_MASTER, 4));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_MASTER, 5));
    ASSERT_NO_FATAL_FAILURE(one(MASTERY_GRANDMASTER, 6));
    for (int kind : {7, 8, 9, 10, 11})
        ASSERT_NO_FATAL_FAILURE(one(kind % 2 ? MASTERY_MASTER : MASTERY_GRANDMASTER, kind));
    EXPECT_EQ(row, 16);
}
void decorations(EngineController &game) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {3744, 14332, 544}, 90);
    ASSERT_NO_FATAL_FAILURE(we::scene(game));
    const int barrel = decorationAt({3744, 14632, 544});
    auto &decoration = pLevelDecorations[barrel];
    ASSERT_TRUE(decoration.IsInteractive());
    for (bool local : {false, true}) {
        SCOPED_TRACE(fmt::format("Telekinesis decoration local{}", local));
        ASSERT_NO_FATAL_FAILURE(we::scene(game));
        ASSERT_FALSE(engine->_localEventMap.function(102).empty());
        decoration.uEventID = local ? 102 : 0; // Original Luck-well program on a declared event-field fixture.
        decoration.uFlags &= ~LEVEL_DECORATION_INVISIBLE;
        engine->_persistentVariables.decorVars[decoration.eventVarId] = decorationEventState(269);
        for (auto &body : pParty->pCharacters) {
            body._stats[ATTRIBUTE_MIGHT] = 14;
            body._stats[ATTRIBUTE_LUCK] = 14;
        }
        bool visible = false;
        for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
            const Vec3f pos = decoration.vPosition;
            game.teleportTo(engine->_currentLoadedMapId, pos + Vec3f(side.x * 300, side.y * 300, 0),
                std::lround(std::atan2(-side.y, -side.x) * 180 / std::numbers::pi));
            try {
                game.pointMouseAtDecoration(barrel);
                visible = true;
                break;
            } catch (const Exception &) {}
        }
        ASSERT_TRUE(visible);
        const auto owners = ore_test::ownedItems(*pParty);
        const auto gold = pParty->GetGold();
        we::Cast source;
        const int caster = local ? 4 : 0;
        const int recipient = local ? 0 : 1;
        // Native4314FC confirmation recovers the caster before the event's ordinary active selector runs.
        // Make the other ready member unique, independent of prior picked history or equal speed bonuses.
        for (int slot = 0; slot < 5; ++slot)
            pParty->pCharacters[slot].timeToRecovery = slot == recipient ? 0_ticks : 1000_ticks;
        std::vector<decltype(pParty->pCharacters[0]._stats)> expectedStats;
        for (size_t id = 0; id < pParty->pCharacters.rosterSize(); ++id)
            expectedStats.push_back(pParty->pCharacters.rosterAt(id)._stats);
        expectedStats[we::roster[recipient]][local ? ATTRIBUTE_LUCK : ATTRIBUTE_MIGHT] += 2;
        ASSERT_NO_FATAL_FAILURE(we::begin(game, caster, 42, MASTERY_MASTER, false, &source));
        ASSERT_EQ(pParty->activeCharacterIndex(), caster);
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        game.pointMouseAtDecoration(barrel);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        we::paid(caster, 42, MASTERY_MASTER, false);
        ASSERT_EQ(pParty->activeCharacterIndex(), recipient);
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(recipient), local ? 0u : 7u);
        for (size_t id = 0; id < expectedStats.size(); ++id) {
            SCOPED_TRACE(fmt::format("retained reward owner{}", id));
            EXPECT_EQ(pParty->pCharacters.rosterAt(id)._stats, expectedStats[id]);
        }
        EXPECT_EQ(decorationEvent(barrel), local ? 269 : 268);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owners);
        EXPECT_EQ(pParty->GetGold(), gold);
    }
}
} // namespace water_utility_test

GAME_TEST(MM8WaterEarthConsumers, ActualGeometryFragmentsBuffsAndRemotePickupUseOneInitializedGame) {
    namespace we = water_earth_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const Character prototype = pParty->pCharacters[0];
    for (size_t id : we::roster)
        pParty->pCharacters.rosterAt(id) = prototype;
    pack_test::setOrder(we::roster, 0); // Explicit original occupied-body fixture, no recruitment claim.
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    we::attempts = 0;
    RandomEngine *oldRandom = grng;
    we::UpperRolls rolls;
    MM_AT_SCOPE_EXIT(grng = oldRandom);
    grng = &rolls;
    for (int native : {26, 37, 39})
        for (int caster : {0, 4})
            for (bool held : {false, true})
                for (bool immune : {false, true}) {
                    SCOPED_TRACE(fmt::format("bolt{} caster{} held{} immune{}", native, caster, held, immune));
                    ASSERT_NO_FATAL_FAILURE(we::bolt(game, caster, native, held, immune));
                }
    for (Mastery rank : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (int caster : {0, 4}) {
            SCOPED_TRACE(fmt::format("poison rank{} caster{}", std::to_underlying(rank), caster));
            ASSERT_NO_FATAL_FAILURE(we::poison(game, caster, rank, false));
        }
    for (int caster : {0, 4})
        ASSERT_NO_FATAL_FAILURE(we::poison(game, caster, MASTERY_GRANDMASTER, true));
    for (int native : {32, 41, 43}) {
        for (Mastery rank : {MASTERY_MASTER, MASTERY_GRANDMASTER})
            for (int caster : {0, 4}) {
                SCOPED_TRACE(fmt::format("fragments{} rank{} caster{}", native, std::to_underlying(rank), caster));
                if (native == 41)
                    ASSERT_NO_FATAL_FAILURE(we::rock(game, caster, rank, false));
                else
                    ASSERT_NO_FATAL_FAILURE(we::fragments(game, caster, native, rank, false));
            }
        for (int caster : {0, 4}) {
            SCOPED_TRACE(fmt::format("heldfragments{} caster{}", native, caster));
            if (native == 41)
                ASSERT_NO_FATAL_FAILURE(we::rock(game, caster, MASTERY_GRANDMASTER, true));
            else
                ASSERT_NO_FATAL_FAILURE(we::fragments(game, caster, native, MASTERY_GRANDMASTER, true));
        }
    }
    for (int caster : {0, 4})
        for (int save : {0, 1, 2}) {
            SCOPED_TRACE(fmt::format("distortion caster{} save{}", caster, save));
            ASSERT_NO_FATAL_FAILURE(we::distortion(game, caster, save));
        }
    for (int native : {25, 36, 38})
        for (Mastery rank : {MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            if (native != 38 && rank != MASTERY_GRANDMASTER)
                continue;
            for (int caster : {0, 4}) {
                SCOPED_TRACE(fmt::format("buff{} rank{} caster{}", native, std::to_underlying(rank), caster));
                ASSERT_NO_FATAL_FAILURE(we::buff(game, caster, native, rank));
            }
        }
    ASSERT_NO_FATAL_FAILURE(we::weakerAndExpiry(game));
    for (int caster : {0, 4})
        for (int kind : {0, 1, 2, 3}) {
            SCOPED_TRACE(fmt::format("telekinesis caster{} kind{}", caster, kind));
            ASSERT_NO_FATAL_FAILURE(we::telekinesis(game, caster, kind));
        }
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("d05.blv"), {0, 0, 1000}, 0); // Declared original dungeon restriction fixture, not journey credit.
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    for (int caster : {0, 4})
        for (bool held : {false, true}) {
            SCOPED_TRACE(fmt::format("indoor blossom caster{} held{}", caster, held));
            ASSERT_NO_FATAL_FAILURE(we::scene(game));
            we::Cast shot;
            ASSERT_NO_FATAL_FAILURE(we::cast(game, caster, 43, MASTERY_MASTER, held, -1, &shot, true));
            EXPECT_EQ(shot.parent, -1);
        }
    EXPECT_EQ(we::attempts, 83);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Water_Earth_input_attempts", we::attempts);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    ASSERT_NO_FATAL_FAILURE(water_utility_test::recharge(game));
    ASSERT_NO_FATAL_FAILURE(water_utility_test::enchant(game));
    ASSERT_NO_FATAL_FAILURE(water_utility_test::decorations(game));
    EXPECT_EQ(we::attempts, 113);
    testing::Test::RecordProperty("actual_utility_appendix_attempts", we::attempts - 83);
    testing::Test::RecordProperty("actual_total_input_attempts", we::attempts);
}
