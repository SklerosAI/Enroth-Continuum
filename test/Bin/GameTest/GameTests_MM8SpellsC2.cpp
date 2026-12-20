#include <string>
#include <algorithm>
#include <array>
#include <span>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/Timer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"

#include "Utility/Math/TrigLut.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);
static constexpr MonsterId MM8_MONSTER_VAMPIRE_MINION = static_cast<MonsterId>(52); // Undead to MM8.
static constexpr MonsterId MM8_MONSTER_CYCLOPS = static_cast<MonsterId>(91); // In MM7's lich ids, not undead to MM8.

static void createHero(EngineController &game) {
    // Creates the MM8 hero as a Vampire, who has spell points, and enters the first map.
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
    game.pressGuiButton("PartyCreation_Skill4");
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
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
}

static void giveSkill(int member, Skill skill, int level, Mastery mastery) {
    Character &character = pParty->pCharacters[member];
    character.setSkillValue(skill, CombinedSkillValue(level, mastery));
    character.mana = 200;
}

static Vec3f ahead(float distance) {
    return pParty->pos + Vec3f(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0) * distance;
}

static Vec3f aside(float forward, float side) {
    const int yaw = pParty->_viewYaw + TrigLUT.uIntegerHalfPi;
    return ahead(forward) + Vec3f(TrigLUT.cos(yaw), TrigLUT.sin(yaw), 0) * side;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    // Declared learned-spell fixture for this message-level effect control.
    pParty->pCharacters[0].setSpellKnown(spell);
    game.tick(); // The tapes' first frame, before the cast.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

static void castAtActor(EngineController &game, SpellId spell, int actor) {
    castFromSpellbook(game, spell);
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static auto remaining(const SpellBuff &buff) {
    return buff.Active() ? buff.expireTime - pParty->GetPlayingTime() : Duration();
}

GAME_TEST(MM8SpellsC2, TurnUndeadFearsMM8Undead) {
    // Turn Undead feared monsters by MM7's undead list, so MM8's vampires stood and its cyclopes fled. MM8 has no
    // spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_SPIRIT, 4, MASTERY_EXPERT);
    const int vampire = game.spawnMonster(aside(800, -150), MM8_MONSTER_VAMPIRE_MINION, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int cyclops = game.spawnMonster(aside(800, 150), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto vampireFearTape = actorTapes.custom(vampire, [](const Actor &actor) { return actor.buffs[ACTOR_BUFF_AFRAID].expireTime; });
    auto timeTape = tapes.time();
    auto vampireAggressorTape = actorTapes.custom(vampire, [](const Actor &actor) { return static_cast<bool>(actor.attributes & ACTOR_AGGRESSOR); });
    auto cyclopsFearTape = actorTapes.hasBuff(cyclops, ACTOR_BUFF_AFRAID);
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    castFromSpellbook(game, SPELL_SPIRIT_TURN_UNDEAD);

    EXPECT_EQ(vampireFearTape.back() - timeTape.front(), Duration::fromMinutes(3 + 4)); // Expert, 3 + 1 minute per skill level.
    EXPECT_EQ(vampireAggressorTape, tape(false, true));
    EXPECT_EQ(cyclopsFearTape, tape(false));
    EXPECT_LT(mpTape.delta(), 0);
}

GAME_TEST(MM8SpellsC2, MassFearMakesMonstersHostile) {
    // Mass Fear left the monsters it scared peaceful, MM8 makes them attack. MM8 has no spellbook page yet, so the cast
    // is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 4, MASTERY_MASTER);
    const int cyclops = game.spawnMonster(ahead(800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto fearTape = actorTapes.hasBuff(cyclops, ACTOR_BUFF_AFRAID);
    auto aggressorTape = actorTapes.custom(cyclops, [](const Actor &actor) { return static_cast<bool>(actor.attributes & ACTOR_AGGRESSOR); });
    test.startTaping();

    castFromSpellbook(game, SPELL_MIND_MASS_FEAR);

    EXPECT_EQ(fearTape, tape(false, true));
    EXPECT_EQ(aggressorTape, tape(false, true));
}

GAME_TEST(MM8SpellsC2, SpiritLashHitsEveryoneNearby) {
    // Spirit Lash hit only the monster it was cast at, MM8 hits every monster near the caster. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_SPIRIT, 5, MASTERY_EXPERT);
    const int left = game.spawnMonster(aside(200, -80), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int right = game.spawnMonster(aside(200, 80), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int far = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto leftTape = actorTapes.hp(left);
    auto rightTape = actorTapes.hp(right);
    auto farTape = actorTapes.hp(far);
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    castAtActor(game, SPELL_SPIRIT_SPIRIT_LASH, left);

    EXPECT_LT(leftTape.delta(), 0);
    EXPECT_LT(rightTape.delta(), 0);
    EXPECT_EQ(farTape.delta(), 0);
    EXPECT_EQ(mpTape.delta(), -15);
}

GAME_TEST(MM8SpellsC2, DestroyUndeadSparesLiving) {
    // Destroy Undead hit MM8's cyclopes, which are in MM7's lich ids. MM8 says "Spell failed" and takes the spell
    // points. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 4, MASTERY_EXPERT);
    const int cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto hpTape = actorTapes.hp(cyclops);
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_LIGHT_DESTROY_UNDEAD, cyclops);

    EXPECT_EQ(hpTape.delta(), 0);
    EXPECT_EQ(mpTape.delta(), -10);
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsC2, EnslaveUndeadFailsSilently) {
    // Enslave on an MM8 vampire enslaved it, MM8 counts vampires as undead and fails with no text or sound and the full
    // recovery. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 4, MASTERY_MASTER);
    const int vampire = game.spawnMonster(ahead(600), MM8_MONSTER_VAMPIRE_MINION, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto enslavedTape = actorTapes.hasBuff(vampire, ACTOR_BUFF_ENSLAVED);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_MIND_ENSLAVE, vampire);

    EXPECT_EQ(enslavedTape, tape(false));
    EXPECT_LT(mpTape.delta(), 0);
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_MISSES(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsC2, ControlUndeadOnLivingFailsSilently) {
    // Control Undead on a living monster said "Spell failed", MM8 fails with no text or sound and the full recovery. Its
    // cyclopes were undead by MM7's list and got enslaved. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_DARK, 4, MASTERY_EXPERT);
    const int cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto enslavedTape = actorTapes.hasBuff(cyclops, ACTOR_BUFF_ENSLAVED);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_DARK_CONTROL_UNDEAD, cyclops);

    EXPECT_EQ(enslavedTape, tape(false));
    EXPECT_LT(mpTape.delta(), 0);
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_MISSES(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsC2, PrismaticLightOutdoorsSetsNoRecovery) {
    // Prismatic Light cast outdoors set half the recovery, MM8 refuses it with no recovery. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 4, MASTERY_GRANDMASTER);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_PRISMATIC_LIGHT);

    EXPECT_EQ(mpTape.delta(), 0);
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_CONTAINS(statusTape, std::string("Can't cast Prismatic Light outdoors!"));
}

GAME_TEST(MM8SpellsC2, DivineInterventionLeavesCasterFull) {
    // Divine Intervention took its spell points after restoring them, MM8 takes them first and leaves the caster full.
    // MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 10, MASTERY_GRANDMASTER);
    pParty->pCharacters[0].conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    auto mpTape = charTapes.mp(0);
    auto weakTape = charTapes.custom(0, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_DIVINE_INTERVENTION);

    EXPECT_EQ(mpTape.back(), pParty->pCharacters[0].GetMaxMana());
    EXPECT_EQ(weakTape, tape(true, false));
}

GAME_TEST(MM8SpellsC2, CureDiseaseExpertCuresDays) {
    // Expert Cure Disease cured a disease up to an hour per skill level old, MM8 cures one up to a day per level. MM8
    // has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_BODY, 3, MASTERY_EXPERT);
    pParty->pCharacters[0].conditions.set(CONDITION_DISEASE_WEAK, pParty->GetPlayingTime() - Duration::fromHours(4));
    auto diseaseTape = charTapes.custom(0, [](const Character &character) { return character.conditions.has(CONDITION_DISEASE_WEAK); });
    test.startTaping();

    castFromSpellbook(game, SPELL_BODY_CURE_DISEASE);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(diseaseTape, tape(true, false));
}

GAME_TEST(MM8SpellsC2, FatePowerHasNoBase) {
    // Fate added 20 to its power, MM8's is the skill level alone at Novice. MM8 has no spellbook page yet, so the cast
    // is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_SPIRIT, 5, MASTERY_NOVICE);
    auto fateTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_FATE].power; });
    test.startTaping();

    castFromSpellbook(game, SPELL_SPIRIT_FATE);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(fateTape, tape(0, 5));
}

GAME_TEST(MM8SpellsC2, RegenerationPowerByMastery) {
    // Grandmaster Regeneration had power 10, MM8's is 4. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_BODY, 5, MASTERY_GRANDMASTER);
    auto regenerationTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].power; });
    test.startTaping();

    castFromSpellbook(game, SPELL_BODY_REGENERATION);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(regenerationTape, tape(0, 4));
}

GAME_TEST(MM8SpellsC2, HourOfPowerBuffsStartFromAMinute) {
    // Hour of Power's Bless, Heroism, Shield and Stoneskin lasted an hour more than in MM8, which starts them from a
    // minute. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 5, MASTERY_MASTER);
    auto blessTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime; });
    auto heroismTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HEROISM].expireTime; });
    auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime; });
    auto timeTape = tapes.time();
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_HOUR_OF_POWER);

    EXPECT_EQ(blessTape.back() - timeTape.front(), Duration::fromMinutes(1 + 60 * 5)); // Master, 1 minute + 1 hour per skill level.
    EXPECT_EQ(heroismTape.back() - timeTape.front(), Duration::fromMinutes(1 + 60 * 5));
    EXPECT_EQ(hasteTape.back() - timeTape.front(), Duration::fromHours(1) + Duration::fromMinutes(12 * 5));
}

GAME_TEST(MM8SpellsC2, BerserkGrandmasterLastsHoursPerLevel) {
    // Grandmaster Berserk lasted one hour, MM8's lasts an hour per skill level. MM8 has no spellbook page yet, so the
    // cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 3, MASTERY_GRANDMASTER);
    const int cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto berserkTape = actorTapes.custom(cyclops, [](const Actor &actor) { return remaining(actor.buffs[ACTOR_BUFF_BERSERK]); });
    test.startTaping();

    castAtActor(game, SPELL_MIND_BERSERK, cyclops);

    EXPECT_EQ(berserkTape.max(), Duration::fromHours(3));
}

GAME_TEST(MM8SpellsC2, TelepathyNamesFirstItem) {
    // Telepathy named the last of a monster's items, MM8 names the first. MM8 has no spellbook page yet, so the cast is
    // the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 1, MASTERY_NOVICE);
    Actor *cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY);
    cyclops->attributes |= ACTOR_HAS_ITEM;
    cyclops->items[0].itemId = static_cast<ItemId>(1);
    cyclops->items[2].itemId = static_cast<ItemId>(85);
    cyclops->items[0].SetIdentified();
    cyclops->items[2].SetIdentified();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_MIND_TELEPATHY, cyclops->id);

    ASSERT_NE(cyclops->items[0].GetDisplayName(), cyclops->items[2].GetDisplayName());
    EXPECT_CONTAINS(statusTape, fmt::format("({})", cyclops->items[0].GetDisplayName()));
}


namespace pet_contract_test {
constexpr std::array<size_t, 5> roster = {0, 7, 11, 28, 49};
std::vector<std::pair<int, AIState>> prerequisites;

void start(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    pack_test::setOrder(roster, 0); // Explicit original retained-body occupancy, not recruitment credit.
    for (auto &body : pParty->pCharacters) {
        body.classType = CLASS_MM8_PRIEST_OF_LIGHT;
        body.mm8ClassForm.reset();
        body.conditions.resetAll();
        body.health = 1000;
        body.mana = 1000;
        body.inventory.clear();
        body.setSpellKnown(SPELL_LIGHT_SUMMON_WISP);
    }
    game.goToGame();
}

void reset(EngineController &game) {
    game.goToGame();
    pParty->takeHoldingItem();
    pActors.clear(); // Declared independent actor-state rows, never a map-return or acquired-pet removal claim.
    prerequisites.clear();
    pSpriteObjects.clear();
    for (auto &body : pParty->pCharacters) {
        body.mana = 1000;
        body.timeToRecovery = 0_ticks;
    }
    gameTimer->setPaused(true);
}

bool counts(const Actor &actor, Pid owner) {
    return actor.aiState != Dead && actor.aiState != Removed && actor.aiState != Disabled && actor.summonerId == owner;
}

int count(Pid owner) {
    return std::ranges::count_if(pActors, [owner](const Actor &actor) { return counts(actor, owner); });
}

void fixture(EngineController &game, Pid owner, AIState state = Standing) {
    Actor *actor = game.spawnMonster(pParty->pos + Vec3f(0, 256, 0), static_cast<MonsterId>(97), SPAWN_DUMMY | SPAWN_FRIENDLY);
    actor->summonerId = owner;
    actor->aiState = Standing;
    prerequisites.emplace_back(actor->id, state); // Install only at the effect boundary, after the ordinary UI prefix.
}

class CastBoundary : public EngineCallObserver {
 public:
    CastBoundary(bool scroll, Pid owner) : _old(engine->callObserver), _message(scroll ? UIMSG_SpellScrollUse : UIMSG_CastSpellFromBook), _owner(owner) {
        engine->callObserver = this;
    }
    ~CastBoundary() override { engine->callObserver = _old; }
    int hits = 0;
    int beforeCount = 0;
    Time time;
    GameplayRandomState random;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call != CALL_PROCESS_UIMSG || type != typeid(UIMessageType) || *static_cast<const UIMessageType *>(data) != _message)
            return;
        ++hits;
        gameTimer->setPaused(true); // Freeze at the real effect source, after ordinary book/portrait input.
        for (const auto [actor, state] : prerequisites)
            pActors[actor].aiState = state;
        beforeCount = count(_owner);
        time = pParty->GetPlayingTime();
        random = application->component<EngineRandomComponent>()->captureGameplayState();
    }
    EngineCallObserver *_old;
    UIMessageType _message;
    Pid _owner;
};

void cast(EngineController &game, int caster, Mastery learned, bool allowed, bool scroll = false) {
    auto &body = pParty->pCharacters[caster];
    body.setSkillValue(SKILL_LIGHT, CombinedSkillValue(5, learned));
    body.mana = 1000;
    body.timeToRecovery = 0_ticks;
    pParty->setActiveCharacterIndex(caster);
    const Pid owner = mm8::worldCharacterSource(pParty->pCharacters, caster);
    const auto bags = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    CastBoundary boundary(scroll, owner);
    if (scroll) {
        Item item;
        mm8::setItemIdIntoNull(&item, static_cast<ItemId>(381), 0x80000005u);
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xE1);
        pParty->setHoldingItem(item);
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(caster) + Pointi(31, 40));
        game.tick(3);
    } else {
        game.castSpell(caster, SPELL_LIGHT_SUMMON_WISP);
        game.tick();
    }
    ASSERT_EQ(boundary.hits, 1);
    const Mastery sourceMastery = scroll ? MASTERY_MASTER : learned;
    EXPECT_EQ(count(owner), boundary.beforeCount + allowed);
    EXPECT_EQ(body.mana, scroll || !allowed ? 1000 : 975);
    EXPECT_EQ(body.timeToRecovery > 0_ticks, allowed);
    EXPECT_EQ(ore_test::ownedItems(*pParty), bags);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL); // An admitted cap-refused scroll is consumed, unlike queue rejection.
    if (!allowed) {
        EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), boundary.random);
        return;
    }
    auto &pet = pActors.back();
    EXPECT_EQ(pet.summonerId, owner);
    EXPECT_EQ(std::to_underlying(pet.monsterInfo.id), sourceMastery == MASTERY_GRANDMASTER ? 99 : sourceMastery == MASTERY_MASTER ? 98 : 97);
    EXPECT_EQ(pet.aiState, Summoned);
    EXPECT_EQ(pet.monsterInfo.goldDiceRolls, 0);
    EXPECT_EQ(pet.monsterInfo.exp, 0u);
    EXPECT_EQ(pet.group, 0u);
    EXPECT_EQ(pet.hostilityGroup, MONSTER_TYPE_INVALID);
    EXPECT_EQ(pet.GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    const auto &buff = pet.buffs[ACTOR_BUFF_SUMMONED];
    EXPECT_EQ(buff.skillMastery, sourceMastery);
    EXPECT_EQ(buff.power, owner.id());
    EXPECT_EQ(buff.caster, -1); // External runtime source maps to native caster byte0.
    EXPECT_EQ(buff.expireTime, boundary.time + Duration::fromMinutes((sourceMastery >= MASTERY_MASTER ? 15 : 5) * 5));
}
} // namespace pet_contract_test

GAME_TEST(MM8SpellsC2, ActualWispCapsCountNativeStatesAndRetainedOwnersAcrossSourceAndMembershipChanges) {
    namespace pc = pet_contract_test;
    ASSERT_NO_FATAL_FAILURE(pc::start(game));
    int rows = 0;
    for (Mastery mastery : {MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        const int cap = mastery == MASTERY_EXPERT ? 1 : mastery == MASTERY_MASTER ? 3 : 5;
        for (int caster : {0, 4}) {
            ASSERT_NO_FATAL_FAILURE(pc::reset(game));
            for (int existing = 0; existing <= cap; ++existing) {
                SCOPED_TRACE(fmt::format("cap mastery{} caster{} existing{}", std::to_underlying(mastery), caster, existing));
                ASSERT_NO_FATAL_FAILURE(pc::cast(game, caster, mastery, existing < cap));
                ++rows;
            }
        }
    }
    for (int state = 0; state < 20; ++state) {
        SCOPED_TRACE(fmt::format("nativeAIstate{}", state));
        ASSERT_NO_FATAL_FAILURE(pc::reset(game));
        pc::fixture(game, mm8::worldCharacterSource(pParty->pCharacters, 0), static_cast<AIState>(state));
        ASSERT_NO_FATAL_FAILURE(pc::cast(game, 0, MASTERY_EXPERT, state == 5 || state == 11 || state == 19));
        ++rows;
    }
    for (Pid source : {Pid(OBJECT_Character, 49), Pid::character(0), Pid::actor(0), Pid()}) {
        SCOPED_TRACE(fmt::format("candidateOwner{}", source.packed()));
        ASSERT_NO_FATAL_FAILURE(pc::reset(game));
        pc::fixture(game, Pid(OBJECT_Character, 49));
        pc::fixture(game, Pid(OBJECT_Character, 49));
        pc::fixture(game, source);
        ASSERT_NO_FATAL_FAILURE(pc::cast(game, 4, MASTERY_MASTER, source != Pid(OBJECT_Character, 49)));
        ++rows;
    }
    ASSERT_NO_FATAL_FAILURE(pc::reset(game));
    for (int index = 0; index < 3; ++index)
        pc::fixture(game, Pid(OBJECT_Character, 49));
    const auto retained = *mm8::resolveNativeRecruitOffer(649);
    ASSERT_EQ(mm8::dismissRosterMember(*pParty, retained, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_DISMISSED); // Service-kernel fixture composes actual Inn input in INN10.
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(49));
    ASSERT_NO_FATAL_FAILURE(pc::cast(game, 3, MASTERY_MASTER, true));
    EXPECT_EQ(pc::count(Pid(OBJECT_Character, 49)), 3);
    EXPECT_EQ(pc::count(Pid(OBJECT_Character, 28)), 1);
    ASSERT_EQ(mm8::recruitRosterCharacter(*pParty, retained, mm8::RosterActionPolicy::ROSTER_ACTION_INN),
        mm8::RosterActionResult::ROSTER_ACTION_JOINED);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 49u);
    ASSERT_NO_FATAL_FAILURE(pc::cast(game, 4, MASTERY_MASTER, false));
    EXPECT_EQ(pc::count(Pid(OBJECT_Character, 49)), 3);
    rows += 2;
    for (Mastery learned : {MASTERY_EXPERT, MASTERY_GRANDMASTER}) {
        for (int caster : {0, 4}) {
            for (int existing : {2, 3}) {
                SCOPED_TRACE(fmt::format("scroll learned{} caster{} existing{}", std::to_underlying(learned), caster, existing));
                ASSERT_NO_FATAL_FAILURE(pc::reset(game));
                for (int index = 0; index < existing; ++index)
                    pc::fixture(game, mm8::worldCharacterSource(pParty->pCharacters, caster));
                ASSERT_NO_FATAL_FAILURE(pc::cast(game, caster, learned, existing < 3, true));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 58);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_wisp_cap_state_source_rows", rows);
}


namespace pet_profile_test {
constexpr uint32_t reanimatedGroup = 260212;
constexpr size_t summonBuff = std::to_underlying(ACTOR_BUFF_SUMMONED) - std::to_underlying(ACTOR_BUFF_FIRST);

void pointAtCorpse(EngineController &game, int actor) {
    try {
        game.pointMouseAtActor(actor);
        return;
    } catch (const Exception &) {
        // A native dead sprite lies below its standing center, so try its actual physical viewport pixels.
    }
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(viewport, pPrimaryWindow->vButtons.end());
    const Recti rect = (*viewport)->rect;
    for (int y = rect.y + rect.h - 3; y >= rect.y; y -= 4) {
        for (int x = rect.x + 2; x < rect.x + rect.w; x += 4) {
            if (engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), x, y, &vis_anything_filter, &vis_face_filter).pid != Pid::actor(actor))
                continue;
            game.moveMouse({x, y});
            game.tick();
            if (engine->PickMouseForTargeting().pid == Pid::actor(actor))
                return;
        }
    }
    throw Exception("No physical native corpse pixel for actor{}", actor);
}

std::pair<int, int> livePets() {
    int wisp = -1;
    int reanimated = -1;
    for (const auto &actor : pActors) {
        if (actor.monsterInfo.id == static_cast<MonsterId>(98) && actor.summonerId == Pid(OBJECT_Character, 49) && actor.aiState != Removed && wisp < 0)
            wisp = actor.id;
        if (actor.group == reanimatedGroup)
            reanimated = actor.id;
    }
    if (wisp < 0 || reanimated < 0)
        throw Exception("Missing paired native pets wisp{} reanimated{}", wisp, reanimated);
    return {wisp, reanimated};
}

std::array<Actor_MM7, 2> savedPets(const MM8StagedSession &session) {
    if (!session.outdoorDelta())
        throw Exception("Paired pet continuation needs its original outdoor delta");
    const auto &actors = session.outdoorDelta()->actors;
    const auto wisp = std::ranges::find_if(actors, [](const auto &actor) {
        return actor.monsterInfo.id == 98 && actor.summonerId == Pid(OBJECT_Character, 49).packed() && actor.aiState != std::to_underlying(Removed);
    });
    const auto reanimated = std::ranges::find(actors, reanimatedGroup, &Actor_MM7::group);
    if (wisp == actors.end() || reanimated == actors.end())
        throw Exception("Saved ordinary delta lost a paired native pet");
    return {*wisp, *reanimated};
}

void expectMembership(const Party &party) {
    ASSERT_EQ(party.pCharacters.size(), 4u);
    for (size_t slot = 0; slot < 4; ++slot)
        EXPECT_EQ(party.pCharacters.rosterIdAt(slot), pet_contract_test::roster[slot]);
    EXPECT_FALSE(party.pCharacters.activeIndexForRoster(49));
}

void expectLive(const std::array<Actor_MM7, 2> &saved) {
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, Pid(OBJECT_Character, 49)), &pParty->pCharacters.rosterAt(49));
    const auto [wispIndex, reanimatedIndex] = livePets();
    auto &wisp = pActors[wispIndex];
    auto &reanimated = pActors[reanimatedIndex];
    EXPECT_EQ(wisp.summonerId.packed(), saved[0].summonerId);
    EXPECT_EQ(wisp.buffs[ACTOR_BUFF_SUMMONED].power, 49);
    EXPECT_EQ(wisp.buffs[ACTOR_BUFF_SUMMONED].power, saved[0].buffs[summonBuff].power);
    EXPECT_EQ(wisp.buffs[ACTOR_BUFF_SUMMONED].skillMastery, MASTERY_MASTER);
    EXPECT_EQ(wisp.buffs[ACTOR_BUFF_SUMMONED].expireTime.ticks(), static_cast<int64_t>(saved[0].buffs[summonBuff].expireTime));
    EXPECT_TRUE(wisp.buffs[ACTOR_BUFF_SUMMONED].Active());
    EXPECT_EQ(wisp.GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    EXPECT_EQ(wisp.hostilityGroup, MONSTER_TYPE_INVALID);
    EXPECT_EQ(reanimated.monsterInfo.id, static_cast<MonsterId>(4));
    EXPECT_EQ(reanimated.summonerId.packed(), saved[1].summonerId); // Reanimate does not bind a new personal summoner.
    EXPECT_EQ(reanimated.summonerId, Pid());
    EXPECT_EQ(reanimated.group, reanimatedGroup);
    EXPECT_EQ(reanimated.hostilityGroup, MONSTER_TYPE_INVALID);
    EXPECT_EQ(reanimated.GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    EXPECT_EQ(reanimated.hp, saved[1].hp);
    EXPECT_GT(reanimated.hp, 0);
    EXPECT_EQ(reanimated.monsterInfo.treasureDropChance, 0);
    EXPECT_EQ(reanimated.monsterInfo.goldDiceRolls, 0);
}
} // namespace pet_profile_test

GAME_TEST(MM8PetProfile, DISABLED_WriteProfile) {
    namespace pc = pet_contract_test;
    namespace pp = pet_profile_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(pc::start(game));
    pc::prerequisites.clear();
    for (auto &actor : pActors)
        actor.aiState = Disabled; // Retain every original index and reference while isolating this actor-source scene.
    ASSERT_NO_FATAL_FAILURE(pc::cast(game, 4, MASTERY_MASTER, true));
    auto &caster = pParty->pCharacters.rosterAt(49);
    caster.classType = CLASS_MM8_LICH;
    caster.mm8ClassForm.reset();
    caster.setSkillValue(SKILL_DARK, CombinedSkillValue(5, MASTERY_MASTER));
    caster.setSpellKnown(SPELL_DARK_REANIMATE);
    caster.mana = 1000;
    caster.timeToRecovery = 0_ticks;
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int corpse = game.spawnMonster(pParty->pos + forward * 600, static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    pActors[corpse].hp = 0;
    pActors[corpse].aiState = Dead; // Declared original corpse prerequisite, not an earned combat/loot claim.
    pActors[corpse].UpdateAnimation();
    {
        pc::CastBoundary boundary(false, Pid(OBJECT_Character, 49));
        game.castSpell(4, SPELL_DARK_REANIMATE);
        game.tick();
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_NO_FATAL_FAILURE(pp::pointAtCorpse(game, corpse));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        ASSERT_EQ(boundary.hits, 1);
    }
    ASSERT_GT(pActors[corpse].hp, 0);
    ASSERT_EQ(pActors[corpse].hostilityGroup, MONSTER_TYPE_INVALID);
    ASSERT_EQ(pActors[corpse].summonerId, Pid());
    pActors[corpse].group = pp::reanimatedGroup; // Declared saved-row locator after the original effect succeeded.
    caster.timeToRecovery = 0_ticks;
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    game.pressGuiButton("Game_Character5");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pp::expectMembership(*pParty));
    const auto pets = pp::livePets();
    EXPECT_EQ(pActors[pets.first].summonerId, Pid(OBJECT_Character, 49));
    EXPECT_EQ(pActors[pets.second].hostilityGroup, MONSTER_TYPE_INVALID);
    game.goToGame();
    engine->config->debug.NoActors.setValue(false);
    gameTimer->setPaused(true);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(pp::expectMembership(saved->party()));
    const auto rows = pp::savedPets(*saved);
    EXPECT_EQ(rows[0].summonerId, Pid(OBJECT_Character, 49).packed());
    EXPECT_EQ(rows[1].summonerId, 0u);
    EXPECT_EQ(rows[0].hostilityGroup, 9999u);
    EXPECT_EQ(rows[1].hostilityGroup, 9999u);
    EXPECT_EQ(rows[0].buffs[pp::summonBuff].power, 49);
    EXPECT_GT(static_cast<int64_t>(rows[0].buffs[pp::summonBuff].expireTime), saved->party().playing_time.ticks());
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_pet_types_written_after_actual_owner_dismissal", 2);
}

GAME_TEST(MM8PetProfile, DISABLED_LoadProfile) {
    namespace pc = pet_contract_test;
    namespace pp = pet_profile_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto saved = fortune_test::saved("save000.mm8");
    const auto rows = pp::savedPets(*saved);
    ASSERT_NO_FATAL_FAILURE(pp::expectMembership(saved->party()));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(pp::expectMembership(*pParty));
    ASSERT_NO_FATAL_FAILURE(pp::expectLive(rows));
    const auto originalPets = pp::livePets();
    const auto originalWispExpiry = pActors[originalPets.first].buffs[ACTOR_BUFF_SUMMONED].expireTime;
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, pParty->pCharacters.rosterAt(49).name));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 49u);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(pp::expectLive(rows));
    EXPECT_EQ(pc::count(Pid(OBJECT_Character, 49)), 1);
    ASSERT_NO_FATAL_FAILURE(pc::cast(game, 4, MASTERY_MASTER, true, true));
    ASSERT_NO_FATAL_FAILURE(pc::cast(game, 4, MASTERY_MASTER, true, true));
    ASSERT_NO_FATAL_FAILURE(pc::cast(game, 4, MASTERY_MASTER, false, true));
    EXPECT_EQ(pc::count(Pid(OBJECT_Character, 49)), 3);
    EXPECT_EQ(pActors[originalPets.first].buffs[ACTOR_BUFF_SUMMONED].expireTime, originalWispExpiry);
    EXPECT_EQ(pActors[originalPets.second].hostilityGroup, MONSTER_TYPE_INVALID);
    EXPECT_EQ(pActors[originalPets.second].summonerId, Pid());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), before.str());
    EXPECT_FALSE(ufs->exists("saves/save000.mm8.bak"));
    testing::Test::RecordProperty("initialized_games", 0);
    testing::Test::RecordProperty("native_pet_types_restored_after_owner_dismissal", 2);
}
