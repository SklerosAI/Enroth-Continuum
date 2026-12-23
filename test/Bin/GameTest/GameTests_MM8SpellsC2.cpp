#include <string>
#include <algorithm>
#include <array>
#include <span>
#include <utility>
#include <vector>
#include <functional>
#include <tuple>
#include <cstdint>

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
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Random/Random.h"
#include "Engine/MM8/MM8Spells.h"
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
#include "Engine/Spells/MM8SharedSpells2.h"
#include "Engine/Spells/MM8SpellData.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Library/Random/RandomEngine.h"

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
    render->uNumBillboardsToDraw = 0; // Mouse picks read the last frame's billboards, which name the cleared actors.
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

namespace protected_control_test {
enum class Source { Learned, Scroll, Wand };
constexpr std::array<int, 12> nativeUndead = {49, 50, 51, 52, 53, 54, 163, 164, 165, 172, 173, 174};
constexpr std::array<AIState, 5> noncolliding = {Dying, Dead, Removed, Summoned, Disabled};
int attempts = 0;
bool forceQuick = false;
std::vector<std::pair<int, AIState>> stagedStates;
std::function<void()> stagedEffects;
std::vector<int> visible;

bool undead(int ordinal) {
    return std::ranges::find(nativeUndead, ordinal) != nativeUndead.end();
}

class Rolls : public RandomEngine {
 public:
    int random(int hi) override { return high ? hi - 1 : 0; }
    float randomFloat() override { return 0.5f; }
    int peek(int hi) const override { return high ? hi - 1 : 0; }
    void seed(int) override {}
    bool high = true;
};

using Bank = std::vector<std::tuple<Time, Mastery, uint16_t, uint16_t, int, bool>>;
Bank bank(const Actor &actor) {
    Bank result;
    const auto append = [&](const auto &buffs) {
        for (const auto &buff : buffs)
            result.emplace_back(buff.expireTime, buff.skillMastery, buff.power, buff.overlayId, buff.caster, buff.isGM);
    };
    append(actor.buffs);
    append(actor.mm8Buffs);
    return result;
}

void scene(EngineController &game) {
    game.goToGame();
    pParty->takeHoldingItem();
    pActors.clear(); // Independent declared control scenes, not acquired corpse removal or refill credit.
    pSpriteObjects.clear();
    render->uNumBillboardsToDraw = 0; // Mouse picks read the last frame's billboards, which name the cleared actors.
    stagedStates.clear();
    stagedEffects = {};
    visible.clear();
    forceQuick = false;
    engine->config->debug.NoActors.setValue(true);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.health = 1000;
        body.mana = 1000;
        body.timeToRecovery = 0_ticks;
        body.inventory.clear();
        for (auto &buff : body.pCharacterBuffs)
            buff.Reset();
        for (auto &buff : body.mm8CharacterBuffs)
            buff.Reset();
    }
    gameTimer->setPaused(true);
}

int actor(EngineController &game, int ordinal = 4, int distance = 600, int side = 0) {
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f right(-forward.y, forward.x, 0);
    Actor *a = game.spawnMonster(pParty->pos + distance * forward + side * right, static_cast<MonsterId>(ordinal), SPAWN_DUMMY | SPAWN_FRIENDLY);
    a->hp = a->monsterInfo.hp = 10000;
    a->monsterInfo.ac = 0;
    a->monsterInfo.level = 0;
    a->monsterInfo.resMind = a->monsterInfo.resDark = a->monsterInfo.resEarth = a->monsterInfo.resSpirit = 0;
    a->attributes &= ~ACTOR_AGGRESSOR;
    return a->id;
}

class Boundary : public EngineCallObserver {
 public:
    explicit Boundary(UIMessageType message) : old(engine->callObserver), message(message) { engine->callObserver = this; }
    ~Boundary() override { engine->callObserver = old; }
    int hits = 0;
    Time time;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) && *static_cast<const UIMessageType *>(data) == message) {
            ++hits;
            gameTimer->setPaused(true); // Freeze after ordinary source input and before the admitted effect.
            for (const auto &[id, state] : stagedStates)
                pActors[id].aiState = state;
            if (stagedEffects)
                stagedEffects();
            visible.clear();
            for (const Actor *a : render->getActorsInViewport(4096))
                visible.push_back(a->id);
            time = pParty->GetPlayingTime();
        }
        if (old)
            old->dispatch(call, type, data);
    }
    EngineCallObserver *old;
    UIMessageType message;
};

struct Cast {
    int projectile = -1;
    SpriteId sprite = SPRITE_NULL;
    Time time;
};

void launch(EngineController &game, int caster, int native, Mastery rank, Source source, int target, Cast *result) {
    const SpellId spell = *mm8::engineSpell(native);
    auto &body = pParty->pCharacters[caster];
    body.classType = native == 102 ? CLASS_MM8_PATRIARCH : native == 113 ? CLASS_MM8_NOSFERATU :
                     native == 122 ? CLASS_MM8_GREAT_WYRM : native == 48 || native == 63 ? CLASS_MM8_PRIEST_OF_LIGHT : CLASS_MM8_LICH;
    body.mm8ClassForm.reset();
    body.conditions.resetAll();
    body.health = 1000;
    body.mana = 1000;
    body.timeToRecovery = 0_ticks;
    body.setSkillValue(skillForSpell(spell), CombinedSkillValue(5, rank));
    body.setSpellKnown(spell);
    pParty->setActiveCharacterIndex(caster);
    const Pid owner = mm8::worldCharacterSource(pParty->pCharacters, caster);
    const bool quick = forceQuick || (native == 122 && rank < MASTERY_MASTER);
    UIMessageType message = source == Source::Wand ? UIMSG_Attack : source == Source::Scroll ? UIMSG_SpellScrollUse :
                            quick ? UIMSG_CastQuickSpell : UIMSG_CastSpellFromBook;
    if (source == Source::Wand) {
        Item wand;
        mm8::setItemIdIntoNull(&wand, static_cast<ItemId>(native == 34 ? 155 : 175), 0x80000005u);
        wand.numCharges = wand.maxCharges = 5;
        wand.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        wand.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xC2);
        ASSERT_TRUE(body.inventory.equip(ITEM_SLOT_MAIN_HAND, wand)); // Declared physical source prerequisite.
    } else if (source == Source::Scroll) {
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(299 + native), 0x80000005u);
        ASSERT_EQ(mm8::spellForScroll(scroll.itemId), spell);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xC2);
        pParty->setHoldingItem(scroll);
    }
    auto expectedItems = ore_test::ownedItems(*pParty);
    if (source == Source::Wand) {
        auto &wand = expectedItems[pParty->pCharacters.rosterIdAt(caster)];
        ASSERT_EQ(wand.size(), 1u);
        wand[0].setRawDword(MM8ItemDword::CHARGES, 4);
    }
    const auto gold = pParty->GetGold();
    Boundary boundary(message);
    if (source == Source::Wand || quick) {
        if (target >= 0) {
            ASSERT_NO_THROW(game.pointMouseAtActor(target));
        } else {
            ASSERT_TRUE(forceQuick);
            game.moveMouse({320, 174}); // Ordinary center-aimed quick input for a close collision prerequisite.
            game.tick();
        }
        gameTimer->setPaused(false); // Real attack/quick keys are deliberately ignored while paused.
        if (quick) {
            game.castQuickSpell(caster, spell);
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick(2);
        }
    } else if (source == Source::Scroll) {
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(caster) + Pointi(31, 40));
        game.tick(3);
    } else {
        game.castSpell(caster, spell);
        game.tick();
    }
    if (pGUIWindow_CastTargetedSpell) {
        ASSERT_GE(target, 0);
        ASSERT_NO_THROW(game.pointMouseAtActor(target));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ++attempts;
    ASSERT_EQ(boundary.hits, 1);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), expectedItems);
    EXPECT_EQ(pParty->GetGold(), gold);
    // Independent original4F6860 fees. Held sources have no caster fee, including resisted impacts.
    const int fee = native == 34 ? 1 : native == 48 ? 4 : native == 122 ? 5 : native == 96 ? 45 : native == 92 ? 25 : 15;
    EXPECT_EQ(body.mana, source == Source::Learned ? 1000 - fee : 1000);
    EXPECT_GT(body.timeToRecovery, 0_ticks);
    result->time = boundary.time;
    for (size_t id = 0; id < pSpriteObjects.size(); ++id) {
        const auto &s = pSpriteObjects[id];
        if (s.uObjectDescID && s.spell_caster_pid == owner && s.spriteId == ::spriteForSpell(spell)) {
            result->projectile = id;
            result->sprite = s.spriteId;
            EXPECT_EQ(s.uSpellID, native == 92 ? SPELL_FIRE_PROTECTION_FROM_FIRE : spell); // Native Shrink uses payload3.
            break;
        }
    }
    stagedStates.clear();
    stagedEffects = {};
}

void impact(EngineController &game, const Cast &cast) {
    ASSERT_GE(cast.projectile, 0);
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 100; ++frame) {
        if (!pSpriteObjects[cast.projectile].uObjectDescID || pSpriteObjects[cast.projectile].spriteId != cast.sprite) {
            gameTimer->setPaused(true);
            return;
        }
        game.tick();
    }
    gameTimer->setPaused(true);
    FAIL() << "Actual control projectile did not complete its collision";
}

void prior(Actor &a) {
    const Time end = pParty->GetPlayingTime() + Duration::fromDays(1);
    a.buffs[ACTOR_BUFF_SHIELD].Apply(end, MASTERY_EXPERT, 7, 0, -1);
    a.buffs[ACTOR_BUFF_BERSERK].Apply(end, MASTERY_EXPERT, 7, 0, -1);
    a.buffs[ACTOR_BUFF_ENSLAVED].Apply(end, MASTERY_EXPERT, 7, 0, -1);
    a.mm8Buffs[ACTOR_BUFF_MM8_DAMAGE_HALVED].Apply(end, MASTERY_EXPERT, 7, 0, -1);
}
} // namespace protected_control_test

namespace protected_control_test {
void areaFear(EngineController &game, int caster, int native, Mastery rank, Source source) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    if (native == 48) {
        std::vector<int> states;
        for (int state = 0; state < 20; ++state) {
            const int id = actor(game, 52, 600, (state - 10) * 20);
            states.push_back(id);
            stagedStates.emplace_back(id, static_cast<AIState>(state));
        }
        const int living = actor(game, 4, 700, 200);
        const int foreignUndead = actor(game, 91, 700, -200); // Native living, despite MM7's lich ordinal.
        const int immune = actor(game, 52, 600, 220);
        pActors[immune].monsterInfo.resSpirit = 200; // Turn Undead deliberately has no Spirit effect-save gate.
        const int stone = actor(game, 52, 600, -220);
        const int paralyzed = actor(game, 52, 650, -200);
        stagedEffects = [stone, paralyzed] {
            const Time end = pParty->GetPlayingTime() + Duration::fromDays(1);
            pActors[stone].buffs[ACTOR_BUFF_STONED].Apply(end, MASTERY_MASTER, 0, 0, -1);
            pActors[paralyzed].buffs[ACTOR_BUFF_PARALYZED].Apply(end, MASTERY_MASTER, 0, 0, -1);
        };
        game.tick(2); // Actual billboards before the declared source-boundary state changes.
        Cast cast;
        ASSERT_NO_FATAL_FAILURE(launch(game, caster, native, rank, source, -1, &cast));
        for (int state = 0; state < 20; ++state) {
            const bool excluded = std::ranges::find(noncolliding, static_cast<AIState>(state)) != noncolliding.end();
            EXPECT_EQ(pActors[states[state]].buffs[ACTOR_BUFF_AFRAID].Active(), !excluded) << state;
            EXPECT_EQ(std::ranges::find(visible, states[state]) != visible.end(), !excluded) << state;
        }
        EXPECT_FALSE(pActors[living].buffs[ACTOR_BUFF_AFRAID].Active());
        EXPECT_FALSE(pActors[foreignUndead].buffs[ACTOR_BUFF_AFRAID].Active());
        for (int id : {immune, stone, paralyzed})
            EXPECT_TRUE(pActors[id].buffs[ACTOR_BUFF_AFRAID].Active()) << id;
        return;
    }
    if (native == 122 && rank < MASTERY_MASTER) {
        const int target = actor(game);
        const int untouched = actor(game, 4, 600, 300);
        pActors[target].monsterInfo.resMind = caster == 4 ? 200 : 0;
        game.tick(2);
        Cast cast;
        ASSERT_NO_FATAL_FAILURE(launch(game, caster, native, rank, source, target, &cast));
        ASSERT_NO_FATAL_FAILURE(impact(game, cast));
        EXPECT_EQ(pActors[target].buffs[ACTOR_BUFF_AFRAID].Active(), caster == 0);
        EXPECT_FALSE(pActors[untouched].buffs[ACTOR_BUFF_AFRAID].Active());
        return;
    }
    if (native == 122 && rank == MASTERY_MASTER) {
        const int within = actor(game, 4, 511);
        const int edge = actor(game, 4, 512);
        const int outside = actor(game, 4, 513);
        const int immune = actor(game, 4, 300);
        pActors[immune].monsterInfo.resMind = 200;
        const int stop = actor(game, 52, 400);
        const int after = actor(game, 4, 300);
        game.tick(2);
        Cast cast;
        ASSERT_NO_FATAL_FAILURE(launch(game, caster, native, rank, source, -1, &cast));
        for (int id : {within, edge})
            EXPECT_TRUE(pActors[id].buffs[ACTOR_BUFF_AFRAID].Active());
        for (int id : {outside, immune, stop, after})
            EXPECT_FALSE(pActors[id].buffs[ACTOR_BUFF_AFRAID].Active());
        return;
    }
    std::vector<int> ids;
    for (int distance : {600, 700, 800, 900, 1000})
        ids.push_back(actor(game, distance == 900 ? 52 : 4, distance));
    pActors[ids[1]].monsterInfo.resMind = 200;
    stagedEffects = [immune = ids[1]] { prior(pActors[immune]); };
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, caster, native, rank, source, -1, &cast));
    ASSERT_EQ(visible.size(), ids.size());
    bool stopped = false;
    int beforeStop = 0;
    int afterStop = 0;
    for (int id : visible) {
        if (undead(std::to_underlying(pActors[id].monsterInfo.id)))
            stopped = true;
        const bool allowed = !stopped && pActors[id].monsterInfo.resMind < 200;
        EXPECT_EQ(pActors[id].buffs[ACTOR_BUFF_AFRAID].Active(), allowed) << id;
        beforeStop += !stopped;
        afterStop += stopped;
    }
    EXPECT_GT(beforeStop, 0);
    EXPECT_GT(afterStop, 1);
    EXPECT_TRUE(pActors[ids[1]].buffs[ACTOR_BUFF_BERSERK].Active());
    EXPECT_TRUE(pActors[ids[1]].buffs[ACTOR_BUFF_ENSLAVED].Active());
}
} // namespace protected_control_test


namespace protected_control_test {
void vampire(EngineController &game, int caster, Mastery rank) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int target = actor(game);
    const int within = actor(game, 4, 600, 255);
    const int edge = actor(game, 4, 600, 256);
    const int outside = actor(game, 4, 600, 257);
    const int immune = actor(game, 4, 600, -100);
    const int resisted = actor(game, 4, 600, -150);
    const int nativeUndeadActor = actor(game, 52, 600, -200);
    pActors[immune].monsterInfo.resMind = 200;
    pActors[resisted].monsterInfo.resMind = 199;
    std::vector<int> excluded;
    for (AIState state : noncolliding) {
        const int id = actor(game, 4, 600, 100 + 5 * excluded.size());
        excluded.push_back(id);
        stagedStates.emplace_back(id, state);
    }
    const int stone = actor(game, 4, 600, 200);
    const int paralyzed = actor(game, 4, 600, -240);
    stagedEffects = [=] {
        prior(pActors[immune]);
        prior(pActors[resisted]);
        const Time end = pParty->GetPlayingTime() + Duration::fromDays(1);
        pActors[stone].buffs[ACTOR_BUFF_STONED].Apply(end, MASTERY_MASTER, 0, 0, -1);
        pActors[paralyzed].buffs[ACTOR_BUFF_PARALYZED].Apply(end, MASTERY_MASTER, 0, 0, -1);
    };
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, caster, 113, rank, Source::Learned, target, &cast));
    const auto immuneBefore = bank(pActors[immune]);
    const auto resistedBefore = bank(pActors[resisted]);
    ASSERT_NO_FATAL_FAILURE(impact(game, cast));
    for (int id : {target, within, edge, nativeUndeadActor, stone, paralyzed})
        EXPECT_TRUE(pActors[id].buffs[ACTOR_BUFF_CHARM].Active()) << id;
    EXPECT_FALSE(pActors[outside].buffs[ACTOR_BUFF_CHARM].Active());
    for (int id : excluded)
        EXPECT_FALSE(pActors[id].buffs[ACTOR_BUFF_CHARM].Active()) << id;
    EXPECT_EQ(bank(pActors[immune]), immuneBefore);
    EXPECT_EQ(bank(pActors[resisted]), resistedBefore);
}

void vampireCap(EngineController &game, int count) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    for (int id = 0; id < count; ++id) {
        ASSERT_EQ(actor(game), id);
        pActors[id].monsterInfo.resMind = id < 98 ? 200 : 0;
    }
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, 0, 113, MASTERY_MASTER, Source::Learned, 0, &cast));
    ASSERT_NO_FATAL_FAILURE(impact(game, cast));
    for (int id = 0; id < count; ++id)
        EXPECT_EQ(pActors[id].buffs[ACTOR_BUFF_CHARM].Active(), id == 98) << id;
}

void projectileProtection(EngineController &game, int caster, int native, Source source, int save, bool stone = false) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int target = actor(game);
    const int bystander = actor(game, 4, 600, 350);
    auto &resistance = native == 102 ? pActors[target].monsterInfo.resMind : pActors[target].monsterInfo.resDark;
    resistance = save == 0 ? 0 : save == 1 ? 199 : 200;
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, caster, native, MASTERY_MASTER, source, target, &cast));
    if (save)
        prior(pActors[target]);
    if (stone)
        pActors[target].buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 0, 0, -1);
    const auto before = bank(pActors[target]);
    const auto otherBefore = bank(pActors[bystander]);
    ASSERT_NO_FATAL_FAILURE(impact(game, cast));
    if (save) {
        EXPECT_EQ(bank(pActors[target]), before);
    } else {
        EXPECT_TRUE(pActors[target].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Active());
        if (native == 102) {
            EXPECT_TRUE(pActors[target].mm8Buffs[ACTOR_BUFF_MM8_WANDER].Active());
        } else {
            EXPECT_TRUE(pActors[target].buffs[ACTOR_BUFF_SLOWED].Active());
            EXPECT_EQ(pActors[target].buffs[ACTOR_BUFF_SLOWED].power, 4);
            EXPECT_TRUE(pActors[target].buffs[ACTOR_BUFF_HALVED_ARMOR].Active());
            EXPECT_TRUE(pActors[target].mm8Buffs[ACTOR_BUFF_MM8_DAMAGE_HALVED].Active());
        }
        if (stone)
            EXPECT_TRUE(pActors[target].buffs[ACTOR_BUFF_STONED].Active());
    }
    EXPECT_EQ(bank(pActors[bystander]), otherBefore);
    EXPECT_EQ(pActors[target].hp, 10000);
}

void excludedCollision(EngineController &game, AIState state) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int target = actor(game);
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, 0, 102, MASTERY_MASTER, Source::Learned, target, &cast));
    ASSERT_GE(cast.projectile, 0);
    pActors[target].aiState = state; // Declared state change while the actual admitted bolt is still in flight.
    pActors[target].UpdateAnimation();
    const auto before = bank(pActors[target]);
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 40 && pSpriteObjects[cast.projectile].vPosition.x <= pActors[target].pos.x + 100; ++frame)
        game.tick();
    gameTimer->setPaused(true);
    EXPECT_GT(pSpriteObjects[cast.projectile].vPosition.x, pActors[target].pos.x + 100);
    EXPECT_EQ(bank(pActors[target]), before);
    EXPECT_EQ(pActors[target].hp, 10000); // No kill, corpse claim or natural condition-acquisition credit.
}
} // namespace protected_control_test

namespace protected_control_test {
void shrinkProtection(EngineController &game, int caster, Mastery rank, Source source, int save, bool stone = false) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int target = actor(game);
    pActors[target].monsterInfo.resDark = save == 0 ? 0 : save == 1 ? 199 : 200;
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, caster, 92, rank, source, target, &cast));
    if (save)
        prior(pActors[target]);
    if (stone)
        pActors[target].buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 0, 0, -1);
    const auto before = bank(pActors[target]);
    ASSERT_NO_FATAL_FAILURE(impact(game, cast));
    const bool gm = source == Source::Learned && rank == MASTERY_GRANDMASTER;
    const bool allowed = save == 0 && (!stone || !gm);
    EXPECT_EQ(pActors[target].buffs[ACTOR_BUFF_SHRINK].Active(), allowed);
    if (allowed)
        EXPECT_EQ(pActors[target].buffs[ACTOR_BUFF_SHRINK].power, source == Source::Wand ? 2 : 4); // Native wand Novice8, scroll Master5.
    else
        EXPECT_EQ(bank(pActors[target]), before);
    EXPECT_EQ(pActors[target].hp, 10000);
}

void stun(EngineController &game, int caster, Source source, int outcome, bool stone = false) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int target = actor(game);
    pActors[target].monsterInfo.resEarth = outcome == 2 ? 200 : 0;
    pActors[target].monsterInfo.ac = outcome == 1 ? 10000 : 0;
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, caster, 34, MASTERY_MASTER, source, target, &cast));
    if (stone)
        pActors[target].buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 0, 0, -1);
    ASSERT_TRUE(pActors[target].buffs[ACTOR_BUFF_PARALYZED].Apply(
        pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1)); // Isolate AI, retain ordinary physical motion.
    ASSERT_GT(pActors[target].moveSpeed, 0);
    ASSERT_FALSE(pOutdoor->pTerrain.isSlopeTooHighByPos(pActors[target].pos));
    const auto before = bank(pActors[target]);
    const auto recovery = pActors[target].monsterInfo.recoveryTime;
    const auto position = pActors[target].pos.xy();
    engine->config->debug.NoActors.setValue(false);
    ASSERT_NO_FATAL_FAILURE(impact(game, cast));
    const bool allowed = outcome == 0 && !stone;
    EXPECT_EQ(pActors[target].hp, 10000);
    EXPECT_EQ(bank(pActors[target]), before);
    EXPECT_EQ(pActors[target].monsterInfo.recoveryTime > recovery, allowed);
    EXPECT_EQ(pActors[target].velocity.length() > 20, allowed);
    float distance = (pActors[target].pos.xy() - position).length();
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 8; ++frame) {
        game.tick(); // Sample elapsed outdoor physics independently of the zero-damage effect-save decision.
        distance = std::max(distance, (pActors[target].pos.xy() - position).length());
    }
    gameTimer->setPaused(true);
    EXPECT_EQ(distance > 1, allowed);
    engine->config->debug.NoActors.setValue(true);
}

void viewportCapacity(EngineController &game, int native) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    for (int id = 0; id < 100; ++id)
        ASSERT_EQ(actor(game, native == 48 ? 52 : 4), id);
    game.tick(2);
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, 0, native, MASTERY_GRANDMASTER, Source::Learned, -1, &cast));
    ASSERT_EQ(visible.size(), 100u);
    EXPECT_EQ(std::ranges::count_if(pActors, [](const Actor &a) { return a.buffs[ACTOR_BUFF_AFRAID].Active(); }), 100);
    // Native collector46A123/46A269 admits99. The shared viewport deliberately removed that capacity before this round.
    // This is the accepted existing port policy observation, never native99 parity or a capacity repair requirement.
}
} // namespace protected_control_test

namespace protected_control_test {
void shrinkSphere(EngineController &game, int caster) {
    ASSERT_NO_FATAL_FAILURE(scene(game));
    const int primary = actor(game, 4, 32); // An actual launch inside the near actor's physical cylinder.
    std::array<int, 3> edgeActors;
    for (int &id : edgeActors)
        id = actor(game, 4, 1000, 500);
    game.tick(2);
    forceQuick = true;
    Cast cast;
    ASSERT_NO_FATAL_FAILURE(launch(game, caster, 92, MASTERY_GRANDMASTER, Source::Learned, -1, &cast));
    forceQuick = false;
    ASSERT_GE(cast.projectile, 0);
    const Vec3f center = pSpriteObjects[cast.projectile].vPosition;
    ASSERT_LT((pActors[primary].pos.xy() - center.xy()).length(), pActors[primary].radius);
    for (int edge = -1; edge <= 1; ++edge) {
        auto &a = pActors[edgeActors[edge + 1]];
        // Declared static geometry at the actual effect consumer, not authored walkable placement credit.
        a.pos = center + Vec3f(0, 256 + a.radius + edge, -static_cast<int>(a.height / 2));
    }
    ASSERT_NO_FATAL_FAILURE(impact(game, cast));
    ASSERT_EQ(pSpriteObjects[cast.projectile].vPosition, center) << "Equality proof requires this actual unmoved impact center";
    for (int edge = -1; edge <= 1; ++edge)
        EXPECT_EQ(pActors[edgeActors[edge + 1]].buffs[ACTOR_BUFF_SHRINK].Active(), edge < 0) << edge;
}
} // namespace protected_control_test
GAME_TEST(MM8SpellsC2, ActualControlKindsProtectedStatesAndRadiusConsumersUseOneInitializedGame) {
    namespace cc = protected_control_test;
    ASSERT_NO_FATAL_FAILURE(pet_contract_test::start(game));
    cc::attempts = 0;
    pParty->_viewYaw = 0;
    pParty->_viewPitch = 0;
    game.tick(2);
    cc::Rolls rolls;
    RandomEngine *oldRandom = grng;
    MM_AT_SCOPE_EXIT(grng = oldRandom);
    grng = &rolls;
    int classifications = 0;
    for (int ordinal = 1; ordinal <= 198; ++ordinal) {
        EXPECT_EQ(mm8::isUndeadMonster(static_cast<MonsterId>(ordinal)), cc::undead(ordinal)) << ordinal;
        ++classifications;
    }
    for (int native : {48, 63})
        for (int caster : {0, 4})
            for (cc::Source source : {cc::Source::Learned, cc::Source::Scroll}) {
                SCOPED_TRACE(fmt::format("area native{} caster{} source{}", native, caster, static_cast<int>(source)));
                ASSERT_NO_FATAL_FAILURE(cc::areaFear(game, caster, native, MASTERY_MASTER, source));
            }
    for (Mastery rank : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (int caster : {0, 4}) {
            SCOPED_TRACE(fmt::format("DragonFear rank{} caster{}", std::to_underlying(rank), caster));
            ASSERT_NO_FATAL_FAILURE(cc::areaFear(game, caster, 122, rank, cc::Source::Learned));
        }
    for (Mastery rank : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (int caster : {0, 4}) {
            SCOPED_TRACE(fmt::format("VampireCharm rank{} caster{}", std::to_underlying(rank), caster));
            ASSERT_NO_FATAL_FAILURE(cc::vampire(game, caster, rank));
        }
    for (int count : {99, 100}) {
        SCOPED_TRACE(fmt::format("VampireCharm candidates{}", count));
        ASSERT_NO_FATAL_FAILURE(cc::vampireCap(game, count));
    }
    for (int native : {102, 96})
        for (cc::Source source : {cc::Source::Learned, cc::Source::Scroll}) {
            if (native == 102 && source == cc::Source::Scroll)
                continue; // Native racial Blind has no scroll, book or wand source.
            for (int caster : {0, 4}) {
                for (int save : {0, 1, 2}) {
                    SCOPED_TRACE(fmt::format("projectile native{} source{} caster{} save{}", native, static_cast<int>(source), caster, save));
                    ASSERT_NO_FATAL_FAILURE(cc::projectileProtection(game, caster, native, source, save));
                }
                SCOPED_TRACE(fmt::format("stone allowed native{} source{} caster{}", native, static_cast<int>(source), caster));
                ASSERT_NO_FATAL_FAILURE(cc::projectileProtection(game, caster, native, source, 0, true));
            }
        }
    for (AIState state : cc::noncolliding) {
        SCOPED_TRACE(fmt::format("noncolliding state{}", std::to_underlying(state)));
        ASSERT_NO_FATAL_FAILURE(cc::excludedCollision(game, state));
    }
    for (cc::Source source : {cc::Source::Learned, cc::Source::Scroll, cc::Source::Wand})
        for (Mastery rank : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            if (rank == MASTERY_GRANDMASTER && source != cc::Source::Learned)
                continue; // Native physical sources override to Master5, never the GM sphere.
            for (int caster : {0, 4})
                for (int save : {0, 1, 2}) {
                    SCOPED_TRACE(fmt::format("Shrink source{} rank{} caster{} save{}", static_cast<int>(source), std::to_underlying(rank), caster, save));
                    ASSERT_NO_FATAL_FAILURE(cc::shrinkProtection(game, caster, rank, source, save));
                }
        }
    for (Mastery rank : {MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (int caster : {0, 4}) {
            SCOPED_TRACE(fmt::format("Shrink stone rank{} caster{}", std::to_underlying(rank), caster));
            ASSERT_NO_FATAL_FAILURE(cc::shrinkProtection(game, caster, rank, cc::Source::Learned, 0, true));
        }
    for (int caster : {0, 4}) {
        SCOPED_TRACE(fmt::format("Shrink exact sphere caster{}", caster));
        ASSERT_NO_FATAL_FAILURE(cc::shrinkSphere(game, caster));
    }
    for (cc::Source source : {cc::Source::Learned, cc::Source::Scroll, cc::Source::Wand})
        for (int caster : {0, 4})
            for (int outcome : {0, 1, 2}) {
                SCOPED_TRACE(fmt::format("Stun source{} caster{} outcome{}", static_cast<int>(source), caster, outcome));
                rolls.high = outcome != 1;
                ASSERT_NO_FATAL_FAILURE(cc::stun(game, caster, source, outcome));
            }
    rolls.high = true;
    for (int caster : {0, 4}) {
        SCOPED_TRACE(fmt::format("Stun protected stone caster{}", caster));
        ASSERT_NO_FATAL_FAILURE(cc::stun(game, caster, cc::Source::Learned, 0, true));
    }
    for (int native : {48, 63, 122}) {
        SCOPED_TRACE(fmt::format("existing uncapped viewport policy native{}", native));
        ASSERT_NO_FATAL_FAILURE(cc::viewportCapacity(game, native));
    }
    EXPECT_EQ(classifications, 198);
    EXPECT_EQ(cc::attempts, 108);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_ordinal_method_observations", classifications);
    testing::Test::RecordProperty("actual_control_cast_attempts", cc::attempts);
    testing::Test::RecordProperty("original_viewport_capacity", 99);
    testing::Test::RecordProperty("existing_port_viewport_policy_observed", 100);
}
