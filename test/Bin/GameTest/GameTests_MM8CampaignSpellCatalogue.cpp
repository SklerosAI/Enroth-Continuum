#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Timer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Random/Random.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/MM8SpellData.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/mm7_data.h"
#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UISpell.h"
#include "MM8ChestTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Testing/Game/GameTest.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

namespace spell_catalogue_test {
// Aim through the native ray picker. A corpse retains its standing height while its art is near the floor,
// beyond pointMouseAtActor's narrow center probe. No source/actor/target state is substituted.
void pointAtPhysicalActor(EngineController &game, int actor) {
    try {
        game.pointMouseAtActor(actor);
        return;
    } catch (const Exception &) {
        // Try visible physical pixels inside the actual viewport before refusing this declared scene fixture.
    }
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(viewport, pPrimaryWindow->vButtons.end());
    const Recti rect = (*viewport)->rect;
    for (int y = rect.y + rect.h - 3; y >= rect.y; y -= 4) {
        for (int x = rect.x + 2; x < rect.x + rect.w; x += 4) {
            const auto picked = engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), x, y, &vis_anything_filter, &vis_face_filter);
            if (picked.pid != Pid::actor(actor))
                continue;
            game.moveMouse({x, y});
            game.tick();  // Publish the real queued mouse move before confirming its native ray.
            if (engine->PickMouseForTargeting().pid == Pid::actor(actor))
                return;
        }
    }
    throw Exception("Native physical viewport has no pickable pixel for actor {} in state {} at ({},{},{})", actor, std::to_underlying(pActors[actor].aiState), pActors[actor].pos.x,
                    pActors[actor].pos.y, pActors[actor].pos.z);
}

enum class Effect {
    Damage,
    PartyBuff,
    PersonalBuff,
    Cure,
    Heal,
    ActorBuff,
    RacialBuff,
    ActorExtraBuff,
    FireAura,
    Mine,
    Jump,
    Recharge,
    Enchant,
    Portal,
    Beacon,
    Stun,
    Telekinesis,
    Telepathy,
    Dispel,
    Summon,
    Reanimate,
    Vampiric,
    Armageddon,
    Boon,
    Wing,
    Projectile,
    Divine
};
struct Row {
    int native;
    Effect effect;
    int parameter;
};
constexpr std::array<Row, 111> rows = {{
    {1, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_TORCHLIGHT)},
    {2, Effect::Damage, static_cast<int>(0)},
    {3, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_FIRE)},
    {4, Effect::FireAura, static_cast<int>(0)},
    {5, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_HASTE)},
    {6, Effect::Damage, static_cast<int>(0)},
    {7, Effect::Mine, static_cast<int>(0)},
    {8, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_IMMOLATION)},
    {9, Effect::Damage, static_cast<int>(0)},
    {10, Effect::Damage, static_cast<int>(0)},
    {11, Effect::Damage, static_cast<int>(0)},
    {12, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_WIZARD_EYE)},
    {13, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_FEATHER_FALL)},
    {14, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_AIR)},
    {15, Effect::Damage, static_cast<int>(0)},
    {16, Effect::Jump, static_cast<int>(0)},
    {17, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_SHIELD)},
    {18, Effect::Damage, static_cast<int>(0)},
    {19, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_INVISIBILITY)},
    {20, Effect::Damage, static_cast<int>(0)},
    {21, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_FLY)},
    {22, Effect::Damage, static_cast<int>(0)},
    {23, Effect::Cure, static_cast<int>(CONDITION_SLEEP)},
    {24, Effect::Damage, static_cast<int>(0)},
    {25, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_WATER)},
    {26, Effect::Damage, static_cast<int>(0)},
    {27, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_WATER_WALK)},
    {28, Effect::Recharge, static_cast<int>(0)},
    {29, Effect::Damage, static_cast<int>(0)},
    {30, Effect::Enchant, static_cast<int>(0)},
    {31, Effect::Portal, static_cast<int>(0)},
    {32, Effect::Damage, static_cast<int>(0)},
    {33, Effect::Beacon, static_cast<int>(0)},
    {34, Effect::Stun, static_cast<int>(0)},
    {35, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_SLOWED)},
    {36, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_EARTH)},
    {37, Effect::Damage, static_cast<int>(0)},
    {38, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_STONE_SKIN)},
    {39, Effect::Damage, static_cast<int>(0)},
    {40, Effect::Cure, static_cast<int>(CONDITION_PETRIFIED)},
    {41, Effect::Damage, static_cast<int>(0)},
    {42, Effect::Telekinesis, static_cast<int>(0)},
    {43, Effect::Projectile, static_cast<int>(0)},
    {44, Effect::Damage, static_cast<int>(0)},
    {45, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_DETECT_LIFE)},
    {46, Effect::PersonalBuff, static_cast<int>(CHARACTER_BUFF_BLESS)},
    {47, Effect::PersonalBuff, static_cast<int>(CHARACTER_BUFF_FATE)},
    {48, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_AFRAID)},
    {49, Effect::Cure, static_cast<int>(CONDITION_CURSED)},
    {50, Effect::PersonalBuff, static_cast<int>(CHARACTER_BUFF_PRESERVATION)},
    {51, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_HEROISM)},
    {52, Effect::Damage, static_cast<int>(0)},
    {53, Effect::Cure, static_cast<int>(CONDITION_DEAD)},
    {54, Effect::Heal, static_cast<int>(0)},
    {55, Effect::Cure, static_cast<int>(CONDITION_ERADICATED)},
    {56, Effect::Telepathy, static_cast<int>(0)},
    {57, Effect::Cure, static_cast<int>(CONDITION_FEAR)},
    {58, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_MIND)},
    {59, Effect::Damage, static_cast<int>(0)},
    {60, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_CHARM)},
    {61, Effect::Cure, static_cast<int>(CONDITION_PARALYZED)},
    {62, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_BERSERK)},
    {63, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_AFRAID)},
    {64, Effect::Cure, static_cast<int>(CONDITION_INSANE)},
    {65, Effect::Damage, static_cast<int>(0)},
    {66, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_ENSLAVED)},
    {67, Effect::Cure, static_cast<int>(CONDITION_WEAK)},
    {68, Effect::Heal, static_cast<int>(0)},
    {69, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_BODY)},
    {70, Effect::Damage, static_cast<int>(0)},
    {71, Effect::PersonalBuff, static_cast<int>(CHARACTER_BUFF_REGENERATION)},
    {72, Effect::Cure, static_cast<int>(CONDITION_POISON_WEAK)},
    {73, Effect::PersonalBuff, static_cast<int>(CHARACTER_BUFF_HAMMERHANDS)},
    {74, Effect::Cure, static_cast<int>(CONDITION_DISEASE_WEAK)},
    {75, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_PROTECTION_FROM_MAGIC)},
    {76, Effect::Damage, static_cast<int>(0)},
    {77, Effect::Heal, static_cast<int>(0)},
    {78, Effect::Damage, static_cast<int>(0)},
    {79, Effect::Damage, static_cast<int>(0)},
    {80, Effect::Dispel, static_cast<int>(0)},
    {81, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_PARALYZED)},
    {82, Effect::Summon, static_cast<int>(0)},
    {83, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_DAY_OF_GODS)},
    {84, Effect::Damage, static_cast<int>(0)},
    {85, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_RESIST_FIRE)},
    {86, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_HEROISM)},
    {87, Effect::Damage, static_cast<int>(0)},
    {88, Effect::Divine, static_cast<int>(0)},
    {89, Effect::Reanimate, static_cast<int>(0)},
    {90, Effect::Damage, static_cast<int>(0)},
    {91, Effect::Vampiric, static_cast<int>(0)},
    {92, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_SHRINK)},
    {93, Effect::Damage, static_cast<int>(0)},
    {94, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_ENSLAVED)},
    {95, Effect::PersonalBuff, static_cast<int>(CHARACTER_BUFF_PAIN_REFLECTION)},
    {96, Effect::ActorExtraBuff, static_cast<int>(ACTOR_BUFF_MM8_DAMAGE_HALVED)},
    {97, Effect::Damage, static_cast<int>(0)},
    {98, Effect::Armageddon, static_cast<int>(0)},
    {99, Effect::Damage, static_cast<int>(0)},
    {100, Effect::RacialBuff, static_cast<int>(CHARACTER_BUFF_MM8_GLAMOUR)},
    {101, Effect::Boon, static_cast<int>(0)},
    {102, Effect::ActorExtraBuff, static_cast<int>(ACTOR_BUFF_MM8_WANDER)},
    {103, Effect::Damage, static_cast<int>(0)},
    {111, Effect::Damage, static_cast<int>(0)},
    {112, Effect::RacialBuff, static_cast<int>(CHARACTER_BUFF_MM8_LEVITATE)},
    {113, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_CHARM)},
    {114, Effect::RacialBuff, static_cast<int>(CHARACTER_BUFF_MM8_MISTFORM)},
    {122, Effect::ActorBuff, static_cast<int>(ACTOR_BUFF_AFRAID)},
    {123, Effect::Damage, static_cast<int>(0)},
    {124, Effect::PartyBuff, static_cast<int>(PARTY_BUFF_FLY)},
    {125, Effect::Wing, static_cast<int>(0)},
}};

struct Context {
    Row row;
    SpellId spell;
    size_t caster;
    int actor = -1;
    ItemId item = ITEM_NULL;
    Vec3f actorStart;
    Vec3f partyStart;
    Duration recoveryStart;
    int divineAgeBefore = 0;
    int divineCastsBefore = 0;
    bool viaScroll = false;
};

bool needsActor(Effect e) {
    return e == Effect::Damage || e == Effect::ActorBuff || e == Effect::ActorExtraBuff || e == Effect::Mine || e == Effect::Stun || e == Effect::Telekinesis || e == Effect::Telepathy ||
           e == Effect::Dispel || e == Effect::Reanimate || e == Effect::Wing || e == Effect::Armageddon || e == Effect::Projectile;
}

void neutral(EngineController &game, bool indoors) {
    game.goToGame();
    for (Actor &a : pActors)
        a.aiState = Removed;  // Declared per-row isolated encounter fixture, no combat credit.
    for (SpriteObject &s : pSpriteObjects)
        s.uObjectDescID = 0;
    pParty->pPartyBuffs.fill(SpellBuff{});
    pParty->velocity = Vec3f();
    pParty->bFlying = false;
    pParty->armageddon_timer = 0_ticks;
    pParty->armageddonForceCount = 0;
    for (Character &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body.health = body.GetMaxHealth();
        body.mana = 10000;  // Declared funded-cast prerequisite, no restoration/progression claim.
        body.timeToRecovery = 0_ticks;
    }
    engine->config->debug.NoActors.setValue(true);
    if (indoors) {
        if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("d05.blv")) {
            game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {0, 0, 1000}, 0);
            game.goToGame();
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
        }
    } else {
        game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    }
    engine->config->debug.NoActors.setValue(false);
    for (Actor &a : pActors)
        a.aiState = Removed;
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void selectRoster(EngineController &game, size_t roster) {
    game.goToGame();
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != *slot) {
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + *slot));
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
}

void learnBook(EngineController &game, TestController &test, CommonTapeRecorder &tapes, int native) {
    const SpellId spell = *mm8::engineSpell(native);
    auto &reader = pParty->pCharacters.rosterAt(0);
    const int school = (native - 1) / 11;
    reader.classType = (school <= 3 || school == 8) ? CLASS_MM8_LICH : CLASS_MM8_PRIEST_OF_LIGHT;
    reader.mm8ClassForm.reset();
    reader._stats[ATTRIBUTE_ACCURACY] = 2000;
    const Skill skill = skillForSpell(spell);
    ASSERT_EQ(reader.maxSkillMastery(skill), MASTERY_GRANDMASTER);
    reader.setSkillValue(skill, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    ASSERT_FALSE(reader.knowsSpell(spell));
    ASSERT_NO_FATAL_FAILURE(selectRoster(game, 0));
    Item book;
    mm8::setItemIdIntoNull(&book, static_cast<ItemId>(native + 399), std::to_underlying(ITEM_IDENTIFIED));
    pParty->setHoldingItem(book);  // Physical book acquisition prerequisite; actual learning must consume this book.
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto known = tapes.custom([spell] { return pParty->pCharacters.rosterAt(0).knowsSpell(spell); });
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick();
    EXPECT_EQ(held, tape(book.itemId, ITEM_NULL));
    EXPECT_EQ(known, tape(false, true));
    test.stopTaping();
    ASSERT_TRUE(reader.knowsSpell(spell));
}

std::array<unsigned int, 6> topics(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id, npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}
void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto found = std::ranges::find_if(pDialogueWindow->vButtons, [topic](const GUIButton *b) {
        return (b->msg == UIMSG_SelectNPCDialogueOption || b->msg == UIMSG_SelectHouseNPCDialogueOption) && b->msg_param == std::to_underlying(topic);
    });
    ASSERT_NE(found, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*found)->id);
    game.tick();
}
void learnRacial(EngineController &game, TestController &test, CommonTapeRecorder &tapes, int native, size_t roster) {
    const int school = (native - 100) / 11;
    const int mastery = (native - 100) % 11 + 1;
    ASSERT_GE(mastery, 2);
    const int event = 300 + (21 + school) * 3 + mastery - 2;
    const auto npc = std::ranges::find_if(pNPCStats->pNPCData, [event](const NPCData &n) { return std::ranges::contains(topics(n), static_cast<unsigned>(event)); });
    ASSERT_NE(npc, pNPCStats->pNPCData.end());
    const int npcId = npc - pNPCStats->pNPCData.begin();
    ASSERT_NO_FATAL_FAILURE(selectRoster(game, roster));
    pParty->SetGold(100000, true);  // Native fee funding prerequisite.
    const auto knownSpell = *mm8::engineSpell(native);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(roster).knowsSpell(knownSpell));
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    auto *actor = game.spawnMonster(pParty->pos + forward * 250, static_cast<MonsterId>(166), SPAWN_DUMMY | SPAWN_FRIENDLY);
    actor->npcId = npcId;  // Surface-only teacher placement. Native NPC/topic/rules/fee/transaction remain authoritative.
    ASSERT_NO_FATAL_FAILURE(pointAtPhysicalActor(game, actor->id));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(speakingNpcId, npcId);
    const auto fields = topics(*npc);
    const auto topicSlot = std::ranges::find(fields, static_cast<unsigned>(event)) - fields.begin();
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + topicSlot)));
    auto known = tapes.custom([roster, knownSpell] { return pParty->pCharacters.rosterAt(roster).knowsSpell(knownSpell); });
    auto gold = tapes.goldWord();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN));
    EXPECT_EQ(known, tape(false, true));
    EXPECT_EQ(gold, tape(uint32_t(100000), uint32_t(100000 - mm8::masteryTrainingRules().fees[21 + school][mastery - 2])));
    test.stopTaping();
    game.goToGame();
    actor->aiState = Removed;
}

ItemId valuableWeapon(int minimum = 250) {
    for (int id = 1; id <= 151; ++id) {
        Item item(static_cast<ItemId>(id));
        if (item.type() == ITEM_TYPE_SINGLE_HANDED && item.GetValue() >= minimum)
            return item.itemId;
    }
    throw Exception("No native valuable weapon for catalogue inventory cast");
}

Context prepare(EngineController &game, Row row, size_t caster, bool viaScroll = false) {
    Context c{row, *mm8::engineSpell(row.native), caster};
    c.viaScroll = viaScroll;
    ASSERT_NO_FATAL_FAILURE(neutral(game, row.native == 10 || row.native == 84));
    ASSERT_NO_FATAL_FAILURE(selectRoster(game, caster));
    auto &body = pParty->pCharacters.rosterAt(caster);
    body.uNumDivineInterventionCastsThisDay = 0;
    body.uNumArmageddonCasts = 0;
    c.partyStart = pParty->pos;
    auto &recipient = pParty->pCharacters[1];
    recipient.classType = CLASS_MM8_KNIGHT;
    recipient.mm8ClassForm.reset();
    recipient.health = 1;
    if (row.effect == Effect::Divine) {
        // Explicit legal resource/age/affliction prerequisites; no training, rest or condition-acquisition credit.
        recipient.classType = CLASS_MM8_PRIEST_OF_LIGHT; // Give the companion a real positive SP maximum.
        recipient.mm8ClassForm.reset();
        for (auto &member : pParty->pCharacters) {
            member.uLevel = 50;
            member.uBirthYear = pParty->uCurrentYear - 25;
            member.sAgeModifier = 0;
            ASSERT_EQ(member.GetBaseAge(), 25);
            ASSERT_GT(member.GetMaxHealth(), 1);
            ASSERT_GT(member.GetMaxMana(), 0);
            member.health = member.GetMaxHealth() / 2;
            member.mana = member.GetMaxMana() / 2;
            member.conditions.set(CONDITION_FEAR, pParty->GetPlayingTime()); // Can act; no Curse fizzle or timed damage.
        }
        const auto mastery = viaScroll ? SCROLL_OR_NPC_SPELL_SKILL_VALUE.mastery() : body.getActualSkillValue(skillForSpell(c.spell)).mastery();
        const int fee = viaScroll ? 0 : pSpellDatas[c.spell].mana_per_skill[mastery];
        ASSERT_GT(body.GetMaxMana(), fee);
        body.mana = body.GetMaxMana() - 1; // Funded below maximum, so restoration must increase caster SP.
        ASSERT_GE(body.mana, fee);
        c.divineAgeBefore = body.sAgeModifier;
        c.divineCastsBefore = body.uNumDivineInterventionCastsThisDay;
        ASSERT_EQ(pParty->pCharacters.size(), 5u);
    }
    if (row.effect == Effect::Cure) {
        const auto condition = static_cast<Condition>(row.parameter);
        recipient.conditions.set(condition, pParty->GetPlayingTime());
        if (condition == CONDITION_DEAD || condition == CONDITION_ERADICATED)
            recipient.health = 0;
    }
    if (row.effect == Effect::FireAura || row.effect == Effect::Vampiric || row.effect == Effect::Enchant || row.effect == Effect::Recharge) {
        body.inventory.clear();
        c.item = row.effect == Effect::Recharge ? static_cast<ItemId>(152) : valuableWeapon(viaScroll ? 500 : 250);
        Item item;
        mm8::setItemIdIntoNull(&item, c.item, std::to_underlying(ITEM_IDENTIFIED));
        if (row.effect == Effect::Recharge) {
            item.numCharges = 1;
            item.maxCharges = 20;
        }
        ASSERT_TRUE(body.inventory.tryAdd(item));
    }
    if (needsActor(row.effect)) {
        const bool undead = row.native == 48 || row.native == 79 || row.native == 94;
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        // Close-area spells need their native512-unit neighborhood; ordinary targeted spells get a clear600-unit ray.
        const bool closeArea = row.native == 48 || row.native == 52 || row.native == 63 || row.native == 122;
        const bool indoorArea = row.native == 10 || row.native == 84;
        const float distance = indoorArea ? 150.0f : viaScroll && row.native == 52 ? 200.0f : closeArea ? 300.0f : 600.0f;
        auto *actor = game.spawnMonster(pParty->pos + forward * distance, static_cast<MonsterId>(undead ? 52 : 4), SPAWN_DUMMY);
        actor->hp = actor->monsterInfo.hp = 10000;
        actor->monsterInfo.aiType = MONSTER_AI_WIMP;
        c.actor = actor->id;
        c.actorStart = actor->pos;
        c.recoveryStart = actor->monsterInfo.recoveryTime;
        if (row.effect == Effect::Reanimate || row.effect == Effect::Telekinesis) {
            actor->hp = 0;
            actor->aiState = Dead;
        }
        if (row.effect == Effect::Telepathy || row.effect == Effect::Telekinesis) {
            actor->carriedItemId = static_cast<ItemId>(652);
            actor->attributes &= ~ACTOR_HAS_ITEM;
            actor->monsterInfo.goldDiceRolls = actor->monsterInfo.goldDiceSides = 1;
        }
        if (row.effect == Effect::Dispel)
            actor->buffs[ACTOR_BUFF_SHIELD].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 0, 0, -1);
        if (!indoorArea)
            ASSERT_NO_FATAL_FAILURE(pointAtPhysicalActor(game, c.actor));
        else
            game.tick();  // Indoor area spells commit without an actor picker; actual HP loss remains required.
    }
    return c;
}

bool effect(const Context &c) {
    const auto &body = pParty->pCharacters.rosterAt(c.caster);
    const auto &recipient = pParty->pCharacters[1];
    const Actor *a = c.actor >= 0 && c.actor < std::ssize(pActors) ? &pActors[c.actor] : nullptr;
    const auto item = c.item != ITEM_NULL ? body.inventory.find(c.item) : InventoryConstEntry{};
    switch (c.row.effect) {
        case Effect::Damage:
            return a && a->hp < 10000;
        case Effect::PartyBuff:
            return pParty->pPartyBuffs[static_cast<PartyBuff>(c.row.parameter)].Active();
        case Effect::PersonalBuff:
            return recipient.pCharacterBuffs[static_cast<CharacterBuff>(c.row.parameter)].Active();
        case Effect::RacialBuff:
            return body.mm8CharacterBuffs[static_cast<CharacterBuff>(c.row.parameter)].Active();
        case Effect::Cure:
            return !recipient.conditions.has(static_cast<Condition>(c.row.parameter));
        case Effect::Divine:
            return body.uNumDivineInterventionCastsThisDay == c.divineCastsBefore + 1 &&
                body.sAgeModifier == std::min(120, c.divineAgeBefore + 10) &&
                std::ranges::all_of(pParty->pCharacters, [](const Character &member) {
                    return member.health == member.GetMaxHealth() && member.mana == member.GetMaxMana() &&
                        !member.conditions.has(CONDITION_FEAR);
                });
        case Effect::Heal:
            return recipient.health > 1;
        case Effect::ActorBuff:
            return a && a->buffs[static_cast<ActorBuff>(c.row.parameter)].Active();
        case Effect::ActorExtraBuff:
            return a && a->mm8Buffs[static_cast<ActorBuff>(c.row.parameter)].Active();
        case Effect::FireAura:
            return item && item->specialEnchantment == ITEM_ENCHANTMENT_OF_INFERNOS;
        case Effect::Vampiric:
            return item && item->specialEnchantment == ITEM_ENCHANTMENT_VAMPIRIC;
        case Effect::Recharge:
            return item && item->numCharges > 1;
        case Effect::Enchant:
            return item && (item->standardEnchantment || item->specialEnchantment != ITEM_ENCHANTMENT_NULL);
        case Effect::Mine:
        case Effect::Projectile:
            return std::ranges::any_of(pSpriteObjects, [c](const SpriteObject &s) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(c.caster);
                return slot && s.uObjectDescID && s.uSpellID == c.spell && s.spell_caster_pid == mm8::worldCharacterSource(pParty->pCharacters, *slot);
            });
        case Effect::Jump:
            return pParty->pos.z > c.partyStart.z + 1 || pParty->velocity.z > 0;
        case Effect::Stun:
            return a && a->aiState == InPain && a->hp == 10000 && a->velocity.length() > 20;
        case Effect::Telekinesis:
            return a && a->aiState == Removed;
        case Effect::Telepathy:
            return a && a->ActorHasItem();
        case Effect::Dispel:
            return a && !a->buffs[ACTOR_BUFF_SHIELD].Active();
        case Effect::Summon:
            return std::ranges::any_of(pActors, [](const Actor &a) { return a.aiState != Removed && bool(a.summonerId); });
        case Effect::Reanimate:
            return a && a->hp > 0 && a->monsterInfo.hostilityType == HOSTILITY_FRIENDLY;
        case Effect::Armageddon:
            return a && a->hp < 10000 && pParty->armageddon_timer == 0_ticks;
        case Effect::Boon:
            return pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Active() && pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active() && pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Active();
        case Effect::Wing:
            return a && (a->pos - c.actorStart).length() > 1;
        case Effect::Beacon:
            return body.vBeacons[0].has_value();
        case Effect::Portal: {
            const auto &town = mm8::travelRules().townPortal[0];
            return engine->_currentLoadedMapId == static_cast<MapId>(town.map) && (pParty->pos - town.pos.toFloat()).length() < 8;
        }
    }
    return false;
}

void commit(EngineController &game, const Context &c, bool *confirmationRecovery = nullptr) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(c.caster);
    ASSERT_TRUE(slot);
    if (c.viaScroll) {
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(299 + c.row.native), 0x80000005u);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xE7);
        ASSERT_EQ(mm8::spellForScroll(scroll.itemId), c.spell);
        pParty->setHoldingItem(scroll); // Physical source acquisition fixture, ordinary portrait input below.
        const auto source = captureMM8WorldItem(scroll, mm8::liveInventoryContext());
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(*slot) + Pointi(31, 40));
        game.tick(2);
        if (pGUIWindow_CastTargetedSpell) {
            const auto *pending = pGUIWindow_CastTargetedSpell->spellInfo();
            EXPECT_EQ(pending->uSpellID, c.spell);
            EXPECT_EQ(pending->overrideSkillValue, SCROLL_OR_NPC_SPELL_SKILL_VALUE);
            EXPECT_TRUE(pending->flags & ON_CAST_CastViaScroll);
            const int mana = pParty->pCharacters.rosterAt(c.caster).mana;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
            ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            ASSERT_EQ(captureMM8WorldItem(pParty->pPickedItem, mm8::liveInventoryContext()), source);
            EXPECT_EQ(pParty->pCharacters.rosterAt(c.caster).mana, mana);
            // Retry the same returned physical source, without generating a replacement.
            game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(*slot) + Pointi(31, 40));
            game.tick(2);
            ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        }
    } else {
        game.castSpell(*slot, c.spell);
        game.tick();
    }
    if (confirmationRecovery)
        *confirmationRecovery = pGUIWindow_CastTargetedSpell &&
            !dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get());
    if (c.row.effect == Effect::Portal) {
        game.tick();
        if (c.viaScroll && !pGUIWindow_CurrentMenu)
            return; // Native Master5 portal rolls can fail. A later actual scroll attempt retries this source.
        ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
        game.pressGuiButton("TownPortalBook_Marker0");
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        return;
    }
    if (c.row.effect == Effect::Beacon) {
        game.tick();
        ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
        game.pressAndReleaseButton(BUTTON_LEFT, {493, 49});
        game.tick();
        game.pressGuiButton("LloydsBook_Slot0");
        game.tick(2);  // Native set queues closure on the following frame.
        return;
    }
    if (pGUIWindow_CastTargetedSpell) {
        if (dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get())) {
            const auto entry = pParty->pCharacters.rosterAt(c.caster).inventory.find(c.item);
            ASSERT_TRUE(entry);
            const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
            game.pressAndReleaseButton(BUTTON_LEFT, cell);
        } else if (dynamic_cast<TargetedSpellUI_Character *>(pGUIWindow_CastTargetedSpell.get()) ||
                   (dynamic_cast<TargetedSpellUI_ActorOrCharacter *>(pGUIWindow_CastTargetedSpell.get()) &&
                    (c.row.effect == Effect::Cure || c.row.effect == Effect::Heal || c.row.effect == Effect::PersonalBuff))) {
            game.pressGuiButton("CastSpell_Character2");
        } else {
            ASSERT_GE(c.actor, 0);
            ASSERT_NO_FATAL_FAILURE(pointAtPhysicalActor(game, c.actor));
            game.pressAndReleaseButton(BUTTON_LEFT);
        }
        game.tick(2);  // Target closure queues the normal committed effect for the following frame.
    }
}

void castAndProve(EngineController &game, TestController &test, CommonTapeRecorder &tapes, Row row, size_t caster, bool viaScroll = false) {
    const Context c = prepare(game, row, caster, viaScroll);
    if (viaScroll)
        pParty->pCharacters.rosterAt(caster).mana = 0;
    if (::testing::Test::HasFatalFailure())
        return;
    ASSERT_FALSE(effect(c)) << "fixture already satisfied the effect oracle";
    auto achieved = tapes.custom([c] { return effect(c); });
    auto actorRecovery = tapes.custom([c] { return c.actor >= 0 && c.actor < std::ssize(pActors) ? pActors[c.actor].monsterInfo.recoveryTime : 0_ticks; });
    auto mana = tapes.custom([caster] { return pParty->pCharacters.rosterAt(caster).mana; });
    test.startTaping();
    game.tick();
    // Native hit/effect rolls may resist Stun and control. Retry actual paid casts in this same session;
    // neither the target's saved statistics nor its resulting effect is substituted after an attempt.
    const bool resistedEffect = row.effect == Effect::Stun || row.effect == Effect::ActorBuff ||
        row.effect == Effect::ActorExtraBuff || row.effect == Effect::Wing ||
        (viaScroll && (row.effect == Effect::Enchant || row.effect == Effect::Dispel || row.effect == Effect::Portal));
    const int attemptsAllowed = resistedEffect ? 20 : 1;
    int attempts = 0;
    for (; attempts < attemptsAllowed && !effect(c); ++attempts) {
        for (int frame = 0; frame < 1000 && pParty->pCharacters.rosterAt(caster).timeToRecovery > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(pParty->pCharacters.rosterAt(caster).timeToRecovery, 0_ticks);
        ASSERT_NO_FATAL_FAILURE(commit(game, c));
        for (int frame = 0; frame < 600 && !effect(c); ++frame) {
            if (pGameLoadingUI_ProgressBar->IsActive())
                game.skipLoadingScreen();
            game.tick();
        }
    }
    ::testing::Test::RecordProperty(fmt::format("catalogue_attempts_{}", row.native), attempts);
    EXPECT_CONTAINS(achieved, true);
    if (row.effect == Effect::Stun) {
        // Recovery counts down during flight. The impact adds native delay relative to the preceding frame,
        // rather than necessarily exceeding the value observed before the projectile was launched.
        EXPECT_NE(std::adjacent_find(actorRecovery.begin(), actorRecovery.end(),
            [](Duration before, Duration after) { return after > before; }), actorRecovery.end());
        EXPECT_EQ(pActors[c.actor].hp, 10000);
    }
    const auto mastery = pParty->pCharacters.rosterAt(caster).getSkillValue(skillForSpell(c.spell)).mastery();
    const int nativeFee = viaScroll ? 0 : pSpellDatas[c.spell].mana_per_skill[mastery];
    if (row.effect == Effect::Divine) {
        // Native debit and full-party SP restoration share one update; frame tapes cannot isolate that debit.
        EXPECT_GT(mana.back(), mana.front());
        EXPECT_EQ(pParty->pCharacters.rosterAt(caster).mana, pParty->pCharacters.rosterAt(caster).GetMaxMana());
        EXPECT_TRUE(effect(c)); // All five HP/SP/conditions plus native age and daily-counter changes are mandatory.
    } else if (nativeFee == 0) {
        EXPECT_EQ(mana, tape(mana.front()));  // Some grandmaster spells are natively free; the effect still must commit.
    } else {
        EXPECT_LT(mana.min(), mana.front());
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(caster).knowsSpell(c.spell), !viaScroll);
    test.stopTaping();
    game.goToGame();
}
}  // namespace spell_catalogue_test

GAME_TEST(MM8CampaignSpellCatalogue, LearnAndCastEveryNativeSpellFromOneInitializedGame) {
    namespace sc = spell_catalogue_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));  // Exactly one initialization for the entire catalogue.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    engine->config->debug.NoDamage.setValue(true);  // Encounter survival prerequisite; outgoing spell effects stay real.
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    std::array<size_t, 3> racial{};
    for (int school = 0; school < 3; ++school) {
        const auto innate = *mm8::engineSpell(100 + 11 * school);
        bool found = false;
        for (size_t roster = 1; roster < pParty->pCharacters.rosterSize(); ++roster) {
            const auto &body = pParty->pCharacters.rosterAt(roster);
            const Class base = static_cast<Class>(std::to_underlying(CLASS_MM8_DARK_ELF) + 2 * school);
            if ((body.classType == base || body.classType == static_cast<Class>(std::to_underlying(base) + 1)) && body.knowsSpell(innate)) {
                racial[school] = roster;
                found = true;
                break;
            }
        }
        ASSERT_TRUE(found) << "Native roster lacks legal authored innate owner for school " << school;
    }
    size_t companion = 1;
    while (std::ranges::contains(racial, companion))
        ++companion;
    const std::array<size_t, 5> order = {0, companion, racial[0], racial[1], racial[2]};
    pParty->pCharacters.setActiveRosterIds(order);  // Declared roster occupancy, not recruitment evidence.
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
    for (const auto &town : mm8::travelRules().townPortal)
        pParty->_questBits.set(static_cast<QuestBit>(town.questBit));
    for (int native = 1; native <= 99; ++native)
        pParty->pCharacters.rosterAt(0).setSpellKnown(*mm8::engineSpell(native), false);
    for (int school = 0; school < 3; ++school) {
        auto &body = pParty->pCharacters.rosterAt(racial[school]);
        body.classType = static_cast<Class>(std::to_underlying(CLASS_MM8_PATRIARCH) + 2 * school);
        body.mm8ClassForm.reset();
        body._stats[ATTRIBUTE_INTELLIGENCE] = 200;
        body._stats[ATTRIBUTE_PERSONALITY] = 200;
        body._stats[ATTRIBUTE_ENDURANCE] = 200;
        body.setSkillValue(*mm8::engineSkill(21 + school), CombinedSkillValue::novice(10));
        for (int rank = 1; rank < 4; ++rank)
            body.setSpellKnown(*mm8::engineSpell(100 + 11 * school + rank), false);
    }
    std::set<int> learned, cast, innate, unused;
    // Sunray goes first while the ordinary start is daylight; no test clock writes or new game are required.
    std::vector<sc::Row> ordered;
    ordered.push_back(*std::ranges::find(sc::rows, 87, &sc::Row::native));
    for (const auto row : sc::rows)
        if (row.native != 87)
            ordered.push_back(row);
    for (const auto row : ordered) {
        SCOPED_TRACE(fmt::format("native={} spell={}", row.native, std::to_underlying(*mm8::engineSpell(row.native))));
        ::testing::Test::RecordProperty("catalogue_current_native", row.native);
        std::fprintf(stderr, "[MM8 spell catalogue] learning/casting native=%d\n", row.native);
        const size_t caster = row.native <= 99 ? 0 : racial[(row.native - 100) / 11];
        if (row.native <= 99) {
            ASSERT_NO_FATAL_FAILURE(sc::learnBook(game, test, tapes, row.native));
            learned.insert(row.native);
        } else if ((row.native - 100) % 11 == 0) {
            ASSERT_TRUE(pParty->pCharacters.rosterAt(caster).knowsSpell(*mm8::engineSpell(row.native)));
            innate.insert(row.native);  // Authored native grant; never mislabeled as learned through a transaction.
        } else {
            ASSERT_NO_FATAL_FAILURE(sc::neutral(game, false));
            ASSERT_NO_FATAL_FAILURE(sc::learnRacial(game, test, tapes, row.native, caster));
            learned.insert(row.native);
        }
        ASSERT_NO_FATAL_FAILURE(sc::castAndProve(game, test, tapes, row, caster));
        ASSERT_FALSE(::testing::Test::HasFailure());  // A refusal/debit/cancel alone cannot enter the cast set.
        cast.insert(row.native);
    }
    for (int native = 1; native <= 132; ++native)
        if (!mm8::engineSpell(native))
            unused.insert(native);
    EXPECT_EQ(learned.size(), 108u);
    EXPECT_EQ(innate, std::set<int>({100, 111, 122}));
    EXPECT_EQ(cast.size(), 111u);
    EXPECT_EQ(unused.size(), 21u);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("book_learned_spells", 99);
    ::testing::Test::RecordProperty("teacher_learned_racial_spells", 9);
    ::testing::Test::RecordProperty("authored_innate_spells", 3);
    ::testing::Test::RecordProperty("committed_spell_effects", 111);
    ::testing::Test::RecordProperty("unused_native_slots", 21);
}


GAME_TEST(MM8CampaignScrollCatalogue, EveryNativeScrollCommitsItsOwnSpellWithoutLearningOrManaAndRefundsActualTargetCancellation) {
    namespace sc = spell_catalogue_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 11, 28, 49});
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
    for (auto &body : pParty->pCharacters) {
        body.classType = CLASS_MM8_PRIEST_OF_LIGHT;
        body.mm8ClassForm.reset();
        body.uLevel = 50; // Declared survivable scene prerequisite, no earned progression credit.
        body._stats[ATTRIBUTE_ACCURACY] = 2000;
        for (int skill = 0; skill < 39; ++skill)
            body.setSkillValue(*mm8::engineSkill(skill), CombinedSkillValue());
        for (int native = 1; native <= 99; ++native)
            body.setSpellKnown(*mm8::engineSpell(native), false);
    }
    for (const auto &town : mm8::travelRules().townPortal)
        pParty->_questBits.set(static_cast<QuestBit>(town.questBit));
    std::vector<sc::Row> ordered = {*std::ranges::find(sc::rows, 87, &sc::Row::native)};
    for (const auto row : sc::rows)
        if (row.native <= 99 && row.native != 87)
            ordered.push_back(row);
    std::set<int> committed;
    for (const auto row : ordered) {
        SCOPED_TRACE(row.native);
        testing::Test::RecordProperty("scroll_catalogue_current_native", row.native);
        ASSERT_NO_FATAL_FAILURE(sc::castAndProve(game, test, tapes, row, 0, true));
        ASSERT_FALSE(testing::Test::HasFailure());
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).getSkillValue(skillForSpell(*mm8::engineSpell(row.native))), CombinedSkillValue());
        EXPECT_NE(pParty->pPickedItem.itemId, static_cast<ItemId>(299 + row.native));
        committed.insert(row.native);
    }
    EXPECT_EQ(committed.size(), 99u);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("committed_native_scroll_sources", committed.size());
}


GAME_TEST(MM8SpellMasteryConsumers, OriginalCostsRecoveryAndInsufficientManaUseEverySupportedNativeMasteryFromOneGame) {
    namespace sc = spell_catalogue_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true); // Encounter survival only, outgoing effects and resource consumers stay real.
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    const std::array<size_t, 5> order = {0, 7, 11, 28, 49};
    pParty->pCharacters.setActiveRosterIds(order); // Declared occupied sources, not a recruitment or promotion journey.
    GameUI_LoadPlayerPortraitsAndVoices();
    for (auto &member : pParty->pCharacters) {
        member.classType = CLASS_MM8_PRIEST_OF_LIGHT;
        member.mm8ClassForm.reset();
        member.uLevel = 50;
        member._stats[ATTRIBUTE_INTELLIGENCE] = member._stats[ATTRIBUTE_PERSONALITY] = 200;
        member._stats[ATTRIBUTE_ENDURANCE] = 200;
        member.inventory.clear();
    }
    for (const auto &town : mm8::travelRules().townPortal)
        pParty->_questBits.set(static_cast<QuestBit>(town.questBit));
    const auto &exe = mm8::executable();
    int metadata = 0, contexts = 0, insufficient = 0, free = 0, divine = 0;
    for (const auto row : sc::rows) {
        const SpellId spell = *mm8::engineSpell(row.native);
        const int place = row.native <= 99 ? (row.native - 1) % 11 + 1 : (row.native - 100) % 11 + 1;
        const int minimum = row.native <= 99 ? (place <= 4 ? 1 : place <= 7 ? 2 : place <= 10 ? 3 : 4) : place;
        const uint32_t address = 0x4F6860 + 20 * row.native; // Independent original row/field addresses, not decodeSpellRules.
        for (int rank = 1; rank <= 4; ++rank) {
            const auto mastery = static_cast<Mastery>(rank);
            EXPECT_EQ(pSpellDatas[spell].mana_per_skill[mastery], exe.i16(address + 2 * (rank - 1)));
            EXPECT_EQ(pSpellDatas[spell].recovery_per_skill[mastery], Duration::fromTicks(exe.i16(address + 8 + 2 * (rank - 1))));
            ++metadata;
        }
        for (int rank = minimum; rank <= 4; ++rank) {
            SCOPED_TRACE(fmt::format("native{} mastery{}", row.native, rank));
            const auto mastery = static_cast<Mastery>(rank);
            auto &beforePrepare = pParty->pCharacters.rosterAt(0);
            if (row.native <= 99) {
                const int school = (row.native - 1) / 11;
                beforePrepare.classType = school <= 3 || school == 8 ? CLASS_MM8_LICH : CLASS_MM8_PRIEST_OF_LIGHT;
            } else {
                beforePrepare.classType = static_cast<Class>(std::to_underlying(CLASS_MM8_PATRIARCH) + 2 * ((row.native - 100) / 11));
            }
            beforePrepare.mm8ClassForm.reset();
            beforePrepare.inventory.clear();
            beforePrepare.setSkillValue(skillForSpell(spell), CombinedSkillValue(10, mastery));
            beforePrepare.setSpellKnown(spell); // Declared known-source prerequisite. The existing111 catalogue owns real learning.
            ASSERT_GE(beforePrepare.maxSkillMastery(skillForSpell(spell)), mastery);
            const sc::Context c = sc::prepare(game, row, 0);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            auto &body = pParty->pCharacters.rosterAt(0);
            // Fixed nonfree-hour resource fixture. No natural elapsed-time or daily-reset credit is taken.
            pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) +
                Duration::fromHours(9) + Duration::fromMinutes(1);
            _494035_timed_effects__water_walking_damage__etc(0_ticks);
            ASSERT_EQ(pParty->uCurrentHour, 9);
            ASSERT_EQ(body.getActualSkillValue(skillForSpell(spell)), CombinedSkillValue(10, mastery));
            const int fee = exe.i16(address + 2 * (rank - 1));
            int recoveryTicks = exe.i16(address + 8 + 2 * (rank - 1));
            // Native spell80 subtracts skill once. Native88 subtracts five times skill after its complete restoration.
            if (row.native == 80)
                recoveryTicks -= 10;
            if (row.native == 88)
                recoveryTicks -= 50;
            const Duration charged = Duration::fromTicks(std::max(0, recoveryTicks)) *
                debug_combat_recovery_mul * flt_debugrecmod3;
            if (fee > 0) {
                body.mana = fee - 1;
                body.timeToRecovery = 0_ticks;
                pParty->setActiveCharacterIndex(0);
                const auto owned = ore_test::ownedItems(*pParty);
                const auto held = captureMM8WorldItem(pParty->pPickedItem, mm8::liveInventoryContext());
                const auto gold = pParty->GetGold();
                auto mana = charTapes.mp(0);
                auto recovery = charTapes.custom(0, [](const Character &member) { return member.timeToRecovery; });
                bool staged = false;
                test.startTaping();
                game.tick();
                if (row.effect == sc::Effect::Portal || row.effect == sc::Effect::Beacon) {
                    game.castSpell(0, spell);
                    game.tick(2); // Insufficient SP prevents these books from opening, so no marker input is fabricated.
                } else {
                    ASSERT_NO_FATAL_FAILURE(sc::commit(game, c, &staged));
                }
                // Native item targeting keeps its normal two-second UI close timer even when SP is insufficient.
                for (int frame = 0; frame < 300 && pGUIWindow_CastTargetedSpell; ++frame)
                    game.tick();
                test.stopTaping();
                EXPECT_EQ(mana, tape(fee - 1));
                const Duration refusedRecovery = std::max(staged ? 300_ticks : 0_ticks, row.native < 100 ? 0_ticks : charged);
                // Original confirmation sets300 before the later SP check. Refusal adds no ordinary recovery.
                EXPECT_LE(recovery.max(), refusedRecovery);
                EXPECT_GE(recovery.max(), refusedRecovery - gameTimer->dt() * 3);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, mm8::liveInventoryContext()), held);
                EXPECT_EQ(pParty->GetGold(), gold);
                ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                ++insufficient;
            } else {
                ++free;
            }
            game.goToGame();
            body.timeToRecovery = 0_ticks; // Explicit independent funded-row readiness after native racial refusal recovery.
            pParty->setActiveCharacterIndex(0);
            const int funded = row.effect == sc::Effect::Divine ? body.GetMaxMana() - 1 : fee + 500;
            ASSERT_GE(funded, fee);
            body.mana = funded;
            const int divineCount = body.uNumDivineInterventionCastsThisDay;
            auto mana = charTapes.mp(0);
            auto recovery = charTapes.custom(0, [](const Character &member) { return member.timeToRecovery; });
            bool staged = false;
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(sc::commit(game, c, &staged));
            for (int frame = 0; frame < 300 && pGUIWindow_CastTargetedSpell; ++frame)
                game.tick();
            test.stopTaping();
            if (row.effect == sc::Effect::Divine) {
                // Debit and restoration share one update. Do not claim a frame-isolated debit from the final SP value.
                EXPECT_EQ(body.mana, body.GetMaxMana());
                EXPECT_EQ(body.uNumDivineInterventionCastsThisDay, divineCount + 1);
                ++divine;
            } else {
                EXPECT_EQ(mana.min(), funded - fee);
            }
            const Duration effectiveRecovery = std::max(staged ? 300_ticks : 0_ticks, charged);
            EXPECT_LE(recovery.max(), effectiveRecovery);
            EXPECT_GE(recovery.max(), effectiveRecovery - gameTimer->dt() * 3);
            ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_TRUE(body.knowsSpell(spell));
            ++contexts;
        }
    }
    EXPECT_EQ(metadata, 444);
    EXPECT_EQ(contexts, 318);
    EXPECT_EQ(insufficient + free, contexts);
    EXPECT_EQ(divine, 1);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_spell_mastery_metadata_rows", metadata);
    testing::Test::RecordProperty("actual_supported_spell_mastery_contexts", contexts);
    testing::Test::RecordProperty("actual_insufficient_mana_inputs", insufficient);
    testing::Test::RecordProperty("actual_zero_cost_mastery_inputs", free);
    testing::Test::RecordProperty("composite_divine_debit_restoration_contexts", divine);
}


namespace healing_consumer_test {
void ready(EngineController &game, SpellId spell, Mastery mastery, int caster) {
    spell_catalogue_test::neutral(game, false);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.inventory.clear();
        body.health = body.GetMaxHealth();
        body.mana = 1000;
        body.timeToRecovery = 0_ticks;
    }
    pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) +
        Duration::fromHours(9) + Duration::fromMinutes(1);
    pParty->last_regenerated = pParty->GetPlayingTime();
    _494035_timed_effects__water_walking_damage__etc(0_ticks);
    auto &source = pParty->pCharacters[caster];
    ASSERT_GE(source.maxSkillMastery(skillForSpell(spell)), mastery);
    source.setSkillValue(skillForSpell(spell), CombinedSkillValue(10, mastery));
    source.setSpellKnown(spell); // Declared learned source, existing111 catalogue owns actual learning.
    pParty->setActiveCharacterIndex(caster);
}

int seed(Character &body, int state, int amount) {
    body.conditions.resetAll();
    body.conditions.set(CONDITION_DRUNK, pParty->GetPlayingTime()); // Unrelated native condition canary.
    if (state == 4 || state == 5 || state == 6 || state == 7)
        body.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
    if (state == 6)
        body.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
    if (state == 7)
        body.conditions.set(CONDITION_ERADICATED, pParty->GetPlayingTime());
    if (state == 8)
        body.conditions.set(CONDITION_PETRIFIED, pParty->GetPlayingTime());
    if (state == 9)
        body.conditions.set(CONDITION_ZOMBIE, pParty->GetPlayingTime()); // Explicit supported stored bank17, not an authored onset.
    const int maximum = body.GetMaxHealth();
    const std::array hp = {1, maximum - 1, maximum, maximum + 10, -amount, 1 - amount, 0, 0, 1, maximum - 1};
    body.health = hp[state];
    return state == 6 || state == 7 ? body.health : std::min(maximum, body.health + amount);
}
} // namespace healing_consumer_test

GAME_TEST(MM8HealingConsumers, HealingTouchPowerCureAndSharedLifeUseNativeCapsTerminalBanksAndStoredZombieRoleFromOneGame) {
    namespace hc = healing_consumer_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true); // Isolated incoming encounter protection, healing and costs remain real.
    const Character prototype = pParty->pCharacters[0];
    const std::array<size_t, 5> order = {0, 7, 11, 28, 49};
    for (size_t id : order) {
        auto &body = pParty->pCharacters.rosterAt(id);
        body = prototype;
        body.classType = CLASS_MM8_PRIEST_OF_LIGHT;
        body.mm8ClassForm.reset();
        body.uLevel = 30;
        body._stats[ATTRIBUTE_ENDURANCE] = 200; // Valid negative-HP unconscious thresholds, not a natural stat acquisition.
        body._stats[ATTRIBUTE_INTELLIGENCE] = body._stats[ATTRIBUTE_PERSONALITY] = 100;
    }
    pParty->pCharacters.setActiveRosterIds(order);
    GameUI_LoadPlayerPortraitsAndVoices();
    int individual = 0, party = 0, shared = 0;
    const SpellId touch = *mm8::engineSpell(68);
    for (int rank = 1; rank <= 4; ++rank) {
        const auto mastery = static_cast<Mastery>(rank);
        const int amount = (rank + 1) * 10 + 5; // Original42B8C7: coefficients2/3/4/5 plus5.
        for (int target = 0; target < 5; ++target) {
            const int caster = target ? 0 : 4;
            for (int state = 0; state < 10; ++state) {
                SCOPED_TRACE(fmt::format("HealingTouch mastery{} target{} state{}", rank, target, state));
                ASSERT_NO_FATAL_FAILURE(hc::ready(game, touch, mastery, caster));
                game.castSpell(caster, touch);
                game.tick();
                ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                auto &recipient = pParty->pCharacters[target];
                const int expectedHP = hc::seed(recipient, state, amount);
                auto expectedConditions = recipient.conditions;
                if (state != 6 && state != 7 && expectedHP > 0)
                    expectedConditions.reset(CONDITION_UNCONSCIOUS);
                const int mana = pParty->pCharacters[caster].mana;
                const auto owned = ore_test::ownedItems(*pParty);
                game.pressGuiButton(fmt::format("CastSpell_Character{}", target + 1));
                game.tick(3);
                EXPECT_EQ(recipient.health, expectedHP);
                for (Condition condition : allConditions())
                    EXPECT_EQ(recipient.conditions.get(condition), expectedConditions.get(condition));
                EXPECT_EQ(pParty->pCharacters[caster].mana, mana - pSpellDatas[touch].mana_per_skill[mastery]);
                EXPECT_EQ(recipient.mana, 1000);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                ++individual;
            }
        }
    }
    const SpellId cure = *mm8::engineSpell(77);
    for (int state = 0; state < 10; ++state) {
        SCOPED_TRACE(fmt::format("PowerCure state{}", state));
        ASSERT_NO_FATAL_FAILURE(hc::ready(game, cure, MASTERY_GRANDMASTER, 0));
        std::array<int, 5> expectedHP;
        for (int slot = 0; slot < 5; ++slot)
            expectedHP[slot] = hc::seed(pParty->pCharacters[slot], slot ? state : 1, 60); // Original42BE98,5*10+10.
        const auto owned = ore_test::ownedItems(*pParty);
        game.castSpell(0, cure);
        game.tick(3);
        for (int slot = 0; slot < 5; ++slot)
            EXPECT_EQ(pParty->pCharacters[slot].health, expectedHP[slot]) << slot;
        EXPECT_EQ(pParty->pCharacters[0].mana, 1000 - pSpellDatas[cure].mana_per_skill[MASTERY_GRANDMASTER]);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        ++party;
    }
    const SpellId life = *mm8::engineSpell(54);
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        for (int scene = 0; scene < 4; ++scene) {
            SCOPED_TRACE(fmt::format("SharedLife mastery{} scene{}", std::to_underlying(mastery), scene));
            ASSERT_NO_FATAL_FAILURE(hc::ready(game, life, mastery, 0));
            for (int slot = 0; slot < 5; ++slot)
                pParty->pCharacters[slot].health = 1 << slot;
            if (scene == 1) {
                hc::seed(pParty->pCharacters[1], 6, 0);
                hc::seed(pParty->pCharacters[2], 8, 0);
                hc::seed(pParty->pCharacters[3], 7, 0);
                hc::seed(pParty->pCharacters[4], 9, 0);
            } else if (scene == 2) {
                pParty->pCharacters[4].conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
                pParty->pCharacters[4].health = -15;
            } else if (scene == 3) {
                for (int slot = 0; slot < 5; ++slot)
                    pParty->pCharacters[slot].health = pParty->pCharacters[slot].GetMaxHealth() + slot;
            }
            std::array<int, 5> expectedHP;
            int total = (mastery == MASTERY_GRANDMASTER ? 4 : 3) * 10;
            int count = 0;
            for (int slot = 0; slot < 5; ++slot) {
                const auto &body = pParty->pCharacters[slot];
                expectedHP[slot] = body.health;
                if (body.conditions.hasNone({CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})) {
                    total += body.health;
                    ++count;
                }
            }
            ASSERT_GT(count, 0); // The healthy ordinary learned caster is an eligible source, no all-terminal cast is invented.
            for (int slot = 0; slot < 5; ++slot) {
                const auto &body = pParty->pCharacters[slot];
                if (body.conditions.hasNone({CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED}))
                    expectedHP[slot] = std::min(body.GetMaxHealth(), total / count); // Original42ABFF,integer result truncation.
            }
            const auto owned = ore_test::ownedItems(*pParty);
            game.castSpell(0, life);
            game.tick(3);
            for (int slot = 0; slot < 5; ++slot) {
                EXPECT_EQ(pParty->pCharacters[slot].health, expectedHP[slot]) << slot;
                if (scene == 2 && slot == 4)
                    EXPECT_FALSE(pParty->pCharacters[slot].IsUnconcious());
            }
            EXPECT_EQ(pParty->pCharacters[0].mana, 1000 - pSpellDatas[life].mana_per_skill[mastery]);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            ++shared;
        }
    }
    EXPECT_EQ(individual, 200);
    EXPECT_EQ(party, 10);
    EXPECT_EQ(shared, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_healing_touch_boundary_inputs", individual);
    testing::Test::RecordProperty("actual_native_power_cure_party_inputs", party);
    testing::Test::RecordProperty("actual_native_shared_life_distribution_inputs", shared);
}


namespace remaining_healing_test {
class Boundary : public EngineCallObserver {
 public:
    explicit Boundary(std::function<void()> prepare) : _old(engine->callObserver), _prepare(std::move(prepare)) { engine->callObserver = this; }
    ~Boundary() override { engine->callObserver = _old; }
    int hits = 0;
 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) &&
            *static_cast<const UIMessageType *>(data) == UIMSG_CastSpellFromBook) {
            ++hits;
            gameTimer->setPaused(true); // Declare the state at actual cast dispatch, after the ordinary UI prefix.
            _prepare();
        }
    }
    EngineCallObserver *_old;
    std::function<void()> _prepare;
};
class UpperRolls : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int bound) override { return bound - 1; }
    int peek(int bound) const override { return bound - 1; }
    void seed(int) override {}
};
void ready(EngineController &game, SpellId spell, Mastery mastery, int caster, Class type) {
    gameTimer->setPaused(false);
    for (auto &body : pParty->pCharacters) {
        body.sAgeModifier = 0;
        body.classType = type;
        body.mm8ClassForm.reset();
    }
    ASSERT_NO_FATAL_FAILURE(healing_consumer_test::ready(game, spell, mastery, caster));
}
} // namespace remaining_healing_test

GAME_TEST(MM8HealingConsumers, NativeDivineLimitsSoulDistributionAndLifedrainClippingShareOneInitializedGame) {
    namespace rh = remaining_healing_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const Character prototype = pParty->pCharacters[0];
    for (size_t id : {0u, 7u, 11u, 28u, 49u}) {
        auto &body = pParty->pCharacters.rosterAt(id);
        body = prototype;
        body.uLevel = 30;
        body._stats[ATTRIBUTE_ENDURANCE] = 200;
        body._stats[ATTRIBUTE_INTELLIGENCE] = body._stats[ATTRIBUTE_PERSONALITY] = 100;
        body.uBirthYear = pParty->uCurrentYear - 25;
    }
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 11, 28, 49});
    GameUI_LoadPlayerPortraitsAndVoices();
    auto &inactive = pParty->pCharacters.rosterAt(35);
    inactive = prototype;
    inactive.health = 37;
    inactive.mana = 41;
    inactive.conditions.set(CONDITION_FEAR, pParty->GetPlayingTime());
    const auto inactiveConditions = inactive.conditions;
    int divine = 0, souls = 0, drains = 0;
    const SpellId intervention = *mm8::engineSpell(88);
    for (int caster : {0, 4}) {
        for (int age : {-1, 109, 110, 111, 120}) {
            for (int used : {0, 1, 2, 3, 4}) {
                SCOPED_TRACE(fmt::format("Divine caster{} age{} used{}", caster, age, used));
                ASSERT_NO_FATAL_FAILURE(rh::ready(game, intervention, MASTERY_GRANDMASTER, caster, CLASS_MM8_PRIEST_OF_LIGHT));
                auto &source = pParty->pCharacters[caster];
                source.sAgeModifier = age;
                source.uNumDivineInterventionCastsThisDay = used;
                const auto owned = ore_test::ownedItems(*pParty);
                const Time stamp = pParty->GetPlayingTime();
                rh::Boundary boundary([&] {
                    for (int slot = 0; slot < 5; ++slot) {
                        auto &body = pParty->pCharacters[slot];
                        body.health = slot == caster ? 1 : -1;
                        body.mana = slot == caster ? 1000 : 1;
                        if (slot != caster) {
                            for (int bank = 0; bank < 18; ++bank)
                                body.conditions.set(static_cast<Condition>(bank), stamp); // Every native stored condition, including supported Zombie17.
                        }
                    }
                });
                game.castSpell(caster, intervention);
                game.tick(3);
                ASSERT_EQ(boundary.hits, 1);
                const bool allowed = used < 3; // Original42C84D compares the original byte to3 before mana payment.
                EXPECT_EQ(source.uNumDivineInterventionCastsThisDay, used + allowed);
                EXPECT_EQ(source.sAgeModifier, allowed ? std::min(120, age + 10) : age);
                for (int slot = 0; slot < 5; ++slot) {
                    const auto &body = pParty->pCharacters[slot];
                    EXPECT_EQ(body.health, allowed ? body.GetMaxHealth() : slot == caster ? 1 : -1);
                    EXPECT_EQ(body.mana, allowed ? body.GetMaxMana() : slot == caster ? 1000 : 1);
                    for (int bank = 0; bank < 18; ++bank) {
                        const bool retained = slot != caster && (!allowed || bank == 17);
                        EXPECT_EQ(body.conditions.get(static_cast<Condition>(bank)), retained ? stamp : Time());
                    }
                }
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                EXPECT_EQ(inactive.health, 37);
                EXPECT_EQ(inactive.mana, 41);
                for (Condition condition : allConditions())
                    EXPECT_EQ(inactive.conditions.get(condition), inactiveConditions.get(condition));
                ++divine;
            }
        }
    }
    const SpellId soul = *mm8::engineSpell(99);
    const std::array blocked = {CONDITION_GOOD, CONDITION_SLEEP, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS,
        CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED, CONDITION_ZOMBIE};
    for (int caster : {0, 4}) {
        for (int targets : {0, 1, 3}) {
            for (Condition condition : blocked) {
                SCOPED_TRACE(fmt::format("Soul caster{} targets{} condition{}", caster, targets, std::to_underlying(condition)));
                ASSERT_NO_FATAL_FAILURE(rh::ready(game, soul, MASTERY_GRANDMASTER, caster, CLASS_MM8_LICH));
                const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                const Vec3f left(-forward.y, forward.x, 0);
                std::vector<int> actors;
                for (int i = 0; i < targets; ++i) {
                    const int id = game.spawnMonster(pParty->pos + forward * 700 + left * ((i - targets / 2) * 220),
                        static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
                    pActors[id].hp = i == 1 ? 1 : 10000; // Overkill and ordinary targets still contribute one native count each.
                    pActors[id].monsterInfo.resDark = i == 2 ? 200 : 0; // An immune visible target is counted before damage.
                    actors.push_back(id);
                }
                game.tick(2); // Publish the actual native billboard/view census before the spellbook pauses it.
                ASSERT_EQ(render->getActorsInViewport(engine->config->gameplay.MassSpellDepth.value()).size(), targets);
                const bool blocks = condition != CONDITION_GOOD && condition != CONDITION_ZOMBIE;
                const int eligible = blocks ? 1 : 5;
                const int amount = targets * (7 * 10 + 25) / eligible; // Original42D22B..42D234 count-based pool, not actual damage sum.
                const auto owned = ore_test::ownedItems(*pParty);
                rh::Boundary boundary([&] {
                    for (int slot = 0; slot < 5; ++slot) {
                        auto &body = pParty->pCharacters[slot];
                        body.health = slot == caster ? 1 : body.GetMaxHealth() - 1;
                        if (slot != caster && condition != CONDITION_GOOD)
                            body.conditions.set(condition, pParty->GetPlayingTime());
                    }
                });
                game.castSpell(caster, soul);
                game.tick(3);
                ASSERT_EQ(boundary.hits, 1);
                for (int slot = 0; slot < 5; ++slot) {
                    const auto &body = pParty->pCharacters[slot];
                    const int before = slot == caster ? 1 : body.GetMaxHealth() - 1;
                    EXPECT_EQ(body.health, blocks && slot != caster ? before : std::min(body.GetMaxHealth(), before + amount));
                    EXPECT_EQ(body.conditions.has(condition), slot != caster && condition != CONDITION_GOOD);
                }
                EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - pSpellDatas[soul].mana_per_skill[MASTERY_GRANDMASTER]);
                if (targets)
                    EXPECT_LT(pActors[actors[0]].hp, 10000);
                if (targets == 3) {
                    EXPECT_EQ(pActors[actors[1]].hp, 0);
                    EXPECT_EQ(pActors[actors[2]].hp, 10000);
                }
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                ++souls;
            }
        }
    }
    const SpellId drain = *mm8::engineSpell(111);
    for (int caster : {0, 4}) {
        for (int rank = 1; rank <= 4; ++rank) {
            const auto mastery = static_cast<Mastery>(rank);
            for (int targetHP : {1, 2, 3, 4, 1000}) {
                for (int state = 0; state < 4; ++state) {
                    SCOPED_TRACE(fmt::format("Lifedrain caster{} mastery{} targetHP{} state{}", caster, rank, targetHP, state));
                    ASSERT_NO_FATAL_FAILURE(rh::ready(game, drain, mastery, caster, CLASS_MM8_NOSFERATU));
                    auto &source = pParty->pCharacters[caster];
                    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                    const int target = game.spawnMonster(pParty->pos + forward * 600, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
                    pActors[target].hp = targetHP;
                    pActors[target].monsterInfo.resDark = 0;
                    const auto owned = ore_test::ownedItems(*pParty);
                    game.castSpell(caster, drain);
                    game.tick(); // Ordinary confirmation queues the targeting window for the next frame.
                    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                    const std::array starts = {1, source.GetMaxHealth() - 1, source.GetMaxHealth(), source.GetMaxHealth() + 3};
                    source.health = starts[state]; // Heal boundary fixture after the UI prefix, no natural wound or maximum-growth claim.
                    ASSERT_NO_FATAL_FAILURE(spell_catalogue_test::pointAtPhysicalActor(game, target));
                    rh::UpperRolls upper; // Declared integer upper endpoints preserve actual projectile and resistance dispatch.
                    RandomEngine *previous = grng;
                    MM_AT_SCOPE_EXIT(grng = previous);
                    grng = &upper;
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    for (int frame = 0; frame < 120 && pActors[target].hp == targetHP; ++frame)
                        game.tick();
                    const int sides = rank <= 2 ? 3 : rank == 3 ? 5 : 7;
                    const int damage = 11 * sides; // Original43974F:10 native dice plus3/5/7 base at the upper endpoint.
                    EXPECT_EQ(pActors[target].hp, std::max(0, targetHP - damage));
                    const int healed = std::max(1, std::min(targetHP / 3, damage / 3)); // Original437FC0 positive-hit minimum and pre-hit HP clip.
                    EXPECT_EQ(source.health, std::min(source.GetMaxHealth(), starts[state] + healed));
                    EXPECT_EQ(source.mana, 1000 - pSpellDatas[drain].mana_per_skill[mastery]);
                    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                    ++drains;
                }
            }
        }
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(divine, 50);
    EXPECT_EQ(souls, 48);
    EXPECT_EQ(drains, 160);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Divine_daily_age_terminal_bank_inputs", divine);
    testing::Test::RecordProperty("actual_SoulDrinker_count_distribution_inputs", souls);
    testing::Test::RecordProperty("actual_Lifedrain_pre_hit_and_caster_cap_inputs", drains);
}


GAME_TEST(MM8ControlConsumers, NativeTargetedControlMasteriesPreserveProtectedAndForbiddenKindsFromOneGame) {
    class Confirmation : public EngineCallObserver {
     public:
        Confirmation() : _old(engine->callObserver) { engine->callObserver = this; }
        ~Confirmation() override { engine->callObserver = _old; }
        int hits = 0;
        Time stamp;
     private:
        void notify(EngineCall call, const std::type_info &type, const void *data) override {
            if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) &&
                (*static_cast<const UIMessageType *>(data) == UIMSG_CastSpell_TargetActor ||
                 *static_cast<const UIMessageType *>(data) == UIMSG_CastSpell_TargetActorBuff)) {
                ++hits;
                gameTimer->setPaused(true);
                stamp = pParty->GetPlayingTime();
            }
        }
        EngineCallObserver *_old;
    };
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const Character prototype = pParty->pCharacters[0];
    for (size_t id : {0u, 7u, 11u, 28u, 49u}) {
        auto &body = pParty->pCharacters.rosterAt(id);
        body = prototype;
        body.uLevel = 30;
        body._stats[ATTRIBUTE_INTELLIGENCE] = body._stats[ATTRIBUTE_PERSONALITY] = 100;
    }
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 11, 28, 49});
    GameUI_LoadPlayerPortraitsAndVoices();
    struct Rule { int native; ActorBuff buff; int firstMastery; int kind; };
    // Independent original dispatch35/60/62/66/81/94, kind0 either,1 living,2 undead.
    constexpr std::array rules = {Rule{35, ACTOR_BUFF_SLOWED, 1, 0}, Rule{60, ACTOR_BUFF_CHARM, 2, 0},
        Rule{62, ACTOR_BUFF_BERSERK, 2, 0}, Rule{66, ACTOR_BUFF_ENSLAVED, 4, 1},
        Rule{81, ACTOR_BUFF_PARALYZED, 1, 0}, Rule{94, ACTOR_BUFF_ENSLAVED, 2, 2}};
    const auto state = [](const SpellBuff &buff) {
        return std::tuple(buff.expireTime.ticks(), std::to_underlying(buff.skillMastery), buff.power, buff.overlayId, buff.caster, buff.isGM);
    };
    int rows = 0, applied = 0, immuneRefusals = 0, kindRefusals = 0;
    for (const auto rule : rules) {
        const SpellId spell = *mm8::engineSpell(rule.native);
        for (int rank = rule.firstMastery; rank <= 4; ++rank) {
            const auto mastery = static_cast<Mastery>(rank);
            for (int caster : {0, 4}) {
                for (bool undead : {false, true}) {
                    for (bool immune : {false, true}) {
                        SCOPED_TRACE(fmt::format("control native{} mastery{} caster{} undead{} immune{}", rule.native, rank, caster, undead, immune));
                        const Class type = rule.native <= 44 || rule.native >= 89 ? CLASS_MM8_LICH : CLASS_MM8_PRIEST_OF_LIGHT;
                        ASSERT_NO_FATAL_FAILURE(remaining_healing_test::ready(game, spell, mastery, caster, type));
                        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                        const int target = game.spawnMonster(pParty->pos + forward * 600, static_cast<MonsterId>(undead ? 52 : 4), SPAWN_DUMMY)->id;
                        auto &actor = pActors[target];
                        actor.hp = 10000;
                        actor.monsterInfo.resEarth = actor.monsterInfo.resMind = actor.monsterInfo.resLight = actor.monsterInfo.resDark = immune ? 200 : 0;
                        for (ActorBuff key : {ACTOR_BUFF_CHARM, ACTOR_BUFF_BERSERK, ACTOR_BUFF_ENSLAVED, ACTOR_BUFF_SHIELD})
                            if (key != rule.buff)
                                actor.buffs[key].Apply(pParty->GetPlayingTime() + Duration::fromHours(2), MASTERY_MASTER, 31, 0, -1);
                        auto expected = actor.buffs;
                        const bool forbidden = rule.kind == 1 ? undead : rule.kind == 2 ? !undead : false;
                        const bool allowed = !immune && !forbidden;
                        const auto owned = ore_test::ownedItems(*pParty);
                        std::array<int, 5> health;
                        for (int slot = 0; slot < 5; ++slot)
                            health[slot] = pParty->pCharacters[slot].health;
                        Time committed;
                        remaining_healing_test::Boundary boundary([&] { committed = pParty->GetPlayingTime(); });
                        game.castSpell(caster, spell);
                        game.tick(); // Native actor target input follows ordinary confirmation dispatch.
                        ASSERT_EQ(boundary.hits, 1);
                        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                        Confirmation confirmation;
                        ASSERT_NO_FATAL_FAILURE(spell_catalogue_test::pointAtPhysicalActor(game, target));
                        game.pressAndReleaseButton(BUTTON_LEFT);
                        game.tick(3);
                        ASSERT_EQ(confirmation.hits, 1);
                        committed = confirmation.stamp;
                        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                        if (allowed) {
                            Duration duration;
                            int power = 0;
                            switch (rule.native) {
                            case 35:
                                duration = Duration::fromMinutes((rank == 1 ? 3 : 5) * 10);
                                power = rank <= 2 ? 2 : rank == 3 ? 4 : 8;
                                break;
                            case 60:
                                duration = rank == 4 ? Duration::fromYears(1) : Duration::fromMinutes((rank == 3 ? 10 : 5) * 10);
                                break;
                            case 62:
                                duration = rank == 4 ? Duration::fromHours(10) : Duration::fromMinutes((rank == 3 ? 10 : 5) * 10);
                                break;
                            case 66: duration = Duration::fromMinutes(100); break;
                            case 81: duration = Duration::fromMinutes(30); break;
                            case 94:
                                duration = rank == 4 ? Duration::fromYears(1) : Duration::fromMinutes((rank == 3 ? 5 : 3) * 10);
                                break;
                            default: FAIL() << "Unowned independent native control rule";
                            }
                            if (rule.native == 60 || rule.native == 62 || rule.native == 66 || rule.native == 94) {
                                for (ActorBuff key : {ACTOR_BUFF_CHARM, ACTOR_BUFF_BERSERK, ACTOR_BUFF_ENSLAVED})
                                    expected[key].Reset();
                            }
                            expected[rule.buff].expireTime = committed + duration;
                            expected[rule.buff].skillMastery = mastery;
                            expected[rule.buff].power = power;
                            expected[rule.buff].caster = -1;
                            ++applied;
                        } else if (forbidden) {
                            ++kindRefusals;
                        } else {
                            ++immuneRefusals;
                        }
                        for (ActorBuff key : actor.buffs.indices())
                            EXPECT_EQ(state(actor.buffs[key]), state(expected[key])) << std::to_underlying(key);
                        EXPECT_EQ(actor.hp, 10000);
                        EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - pSpellDatas[spell].mana_per_skill[mastery]);
                        EXPECT_GT(pParty->pCharacters[caster].timeToRecovery, 0_ticks);
                        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                        for (int slot = 0; slot < 5; ++slot)
                            EXPECT_EQ(pParty->pCharacters[slot].health, health[slot]);
                        ++rows;
                    }
                }
            }
        }
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(rows, 144);
    EXPECT_EQ(applied + immuneRefusals + kindRefusals, rows);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_targeted_control_kind_immunity_mastery_inputs", rows);
    testing::Test::RecordProperty("actual_applied_native_targeted_controls", applied);
    testing::Test::RecordProperty("actual_immune_targeted_control_refusals", immuneRefusals);
    testing::Test::RecordProperty("actual_forbidden_kind_targeted_control_refusals", kindRefusals);
    int reanimated = 0;
    const SpellId spell = *mm8::engineSpell(89);
    for (int rank = 1; rank <= 4; ++rank) {
        const auto mastery = static_cast<Mastery>(rank);
        const int cap = (rank + 1) * 10; // Original42C927..42C94E coefficients2/3/4/5.
        for (int caster : {0, 4}) {
            for (int scene = 0; scene < 8; ++scene) {
                SCOPED_TRACE(fmt::format("Reanimate mastery{} caster{} scene{}", rank, caster, scene));
                ASSERT_NO_FATAL_FAILURE(remaining_healing_test::ready(game, spell, mastery, caster, CLASS_MM8_LICH));
                const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                const int target = game.spawnMonster(pParty->pos + forward * 600, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
                auto &actor = pActors[target];
                actor.monsterInfo.level = scene < 6 ? cap + scene / 2 - 1 : cap;
                actor.monsterInfo.hp = 1000; // Explicit maximum-health fixture exposes original10*cap clipping.
                const auto owned = ore_test::ownedItems(*pParty);
                remaining_healing_test::Boundary boundary([] {});
                game.castSpell(caster, spell);
                game.tick();
                ASSERT_EQ(boundary.hits, 1);
                ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                actor.hp = scene >= 6 ? 1 : 0;
                actor.aiState = scene == 6 ? Standing : scene < 6 && scene % 2 ? Dying : Dead;
                actor.UpdateAnimation(); // Declared corpse/live prerequisites at the paused actual target boundary.
                const bool allowed = scene < 4;
                Confirmation confirmation;
                ASSERT_NO_FATAL_FAILURE(spell_catalogue_test::pointAtPhysicalActor(game, target));
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick(3);
                ASSERT_EQ(confirmation.hits, 1);
                ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                EXPECT_EQ(actor.hp, allowed ? 10 * cap : scene >= 6 ? 1 : 0);
                if (allowed) {
                    EXPECT_EQ(actor.aiState, Resurrected);
                    EXPECT_EQ(actor.hostilityGroup, MONSTER_TYPE_INVALID);
                    EXPECT_EQ(actor.GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
                    EXPECT_EQ(actor.monsterInfo.treasureDropChance, 0);
                    EXPECT_EQ(actor.monsterInfo.goldDiceRolls, 0);
                    EXPECT_EQ(actor.summonerId, Pid()); // Native existing corpse control does not assign a personal owner.
                }
                EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - pSpellDatas[spell].mana_per_skill[mastery]);
                EXPECT_GT(pParty->pCharacters[caster].timeToRecovery, 0_ticks);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                ++reanimated;
            }
        }
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(reanimated, 64);
    testing::Test::RecordProperty("actual_Reanimate_level_state_and_HP_cap_inputs", reanimated);
}


namespace native_damage_test {
class Rolls : public RandomEngine {
 public:
    int mode = 0;
    bool diceOnly = false;
    std::vector<int> bounds;
    float randomFloat() override { return 0.5f; }
    int random(int bound) override {
        if (diceOnly && bound != 4 && bound != 7)
            return bound - 1;
        const size_t index = bounds.size();
        bounds.push_back(bound);
        if (diceOnly)
            return index % 2 ? 3 : 0; // Literal interior sequence is legal for both native d4 and inherited d7.
        return mode == 0 ? 0 : mode == 1 ? bound - 1 : index % 2 ? bound - 1 : 0;
    }
    int peek(int bound) const override { return mode == 0 ? 0 : mode == 1 ? bound - 1 : bounds.size() % 2 ? bound - 1 : 0; }
    void seed(int) override {}
};
} // namespace native_damage_test

GAME_TEST(MM8SpellDamageConsumers, OriginalScalarDamageRulesAndActualSpiritLashDistributionUseOneInitializedGame) {
    namespace sc = spell_catalogue_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    ScopedRollback<decltype(pSpellDatas)> originalDamageRules(&pSpellDatas, pSpellDatas);
    const bool psychicCorrection = engine->config->gameplay.FixMM8PsychicShock.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8PsychicShock.setValue(psychicCorrection));
    engine->config->gameplay.FixMM8PsychicShock.setValue(false);
    mm8::loadSpellRules(mm8::decodeSpellRules(mm8::executable())); // Explicit original/off projection; all882 native formula expectations stay intact.
    const auto &original = mm8::executable();
    int metadata = 0, methods = 0;
    for (const auto row : sc::rows) {
        const SpellId spell = *mm8::engineSpell(row.native);
        const uint32_t address = 0x4F6860 + 20 * row.native; // Original4396C6 generic damage table addressing.
        const int add = original.u8(address + 16);
        const int sides = original.u8(address + 17);
        EXPECT_EQ(pSpellDatas[spell].baseDamage, add);
        EXPECT_EQ(pSpellDatas[spell].bonusSkillDamage, sides);
        metadata += 2;
        if (row.effect != sc::Effect::Damage && row.effect != sc::Effect::Mine && row.effect != sc::Effect::Projectile)
            continue;
        const int place = row.native <= 99 ? (row.native - 1) % 11 + 1 : (row.native - 100) % 11 + 1;
        const int firstMastery = row.native <= 99 ? (place <= 4 ? 1 : place <= 7 ? 2 : place <= 10 ? 3 : 4) : place;
        const std::array<int, 4> hpValues = {1, 99, 101, 65535};
        for (int rank = firstMastery; rank <= 4; ++rank) {
            for (int level : {1, 10, 63}) {
                for (int hpIndex = 0; hpIndex < (row.native == 44 ? 4 : 1); ++hpIndex) {
                    for (int mode : {0, 1, 2}) {
                        SCOPED_TRACE(fmt::format("nativeDamage{} mastery{} level{} hp{} mode{}", row.native, rank, level, hpValues[hpIndex], mode));
                        int base = add, faces = sides, count = level, factor = 1;
                        switch (row.native) {
                        case 7: base = 0; faces = rank == 4 ? 10 : 8; break;
                        case 10: base = 12 + 2 * level; count = 0; break;
                        case 43: base = 20 + 2 * level; count = 0; break;
                        case 44: base = (add + 2 * level) * hpValues[hpIndex] / 100; count = 0; break;
                        case 52: base = 10; faces = 4; count = 2; factor = level; break; // Original43969B rolls2d4, multiplies by skill level, adds10.
                        case 111: faces = rank <= 2 ? 3 : rank == 3 ? 5 : 7; base = faces; break;
                        case 123: faces = rank <= 2 ? 10 : rank == 3 ? 11 : 12; base = faces; break;
                        default: break;
                        }
                        const int dice = !faces ? 0 : mode == 0 ? count : mode == 1 ? count * faces : (count + 1) / 2 + count / 2 * faces;
                        const int expected = base + factor * dice;
                        native_damage_test::Rolls rolls;
                        rolls.mode = mode;
                        RandomEngine *previous = grng;
                        MM_AT_SCOPE_EXIT(grng = previous);
                        grng = &rolls;
                        EXPECT_EQ(CalcSpellDamage(spell, level, static_cast<Mastery>(rank), hpValues[hpIndex]), expected);
                        EXPECT_EQ(rolls.bounds, std::vector<int>(faces ? count : 0, faces));
                        ++methods;
                    }
                }
            }
        }
    }
    EXPECT_EQ(metadata, 222);
    EXPECT_EQ(methods, 882);
    const Character prototype = pParty->pCharacters[0];
    for (size_t id : {0u, 7u, 11u, 28u, 49u}) {
        auto &body = pParty->pCharacters.rosterAt(id);
        body = prototype;
        body.uLevel = 30;
        body._stats[ATTRIBUTE_PERSONALITY] = 100;
    }
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 11, 28, 49});
    GameUI_LoadPlayerPortraitsAndVoices();
    int casts = 0;
    for (int caster : {0, 4}) {
        for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            SCOPED_TRACE(fmt::format("actualSpiritLash caster{} mastery{}", caster, std::to_underlying(mastery)));
            ASSERT_NO_FATAL_FAILURE(remaining_healing_test::ready(game, SPELL_SPIRIT_SPIRIT_LASH, mastery, caster, CLASS_MM8_PRIEST_OF_LIGHT));
            const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            const Vec3f left(-forward.y, forward.x, 0);
            std::array<int, 3> targets;
            for (int index = 0; index < 3; ++index) {
                const Vec3f offset = index == 2 ? forward * 600 : forward * 200 + left * (index ? 80 : -80);
                targets[index] = game.spawnMonster(pParty->pos + offset, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
                auto &actor = pActors[targets[index]];
                actor.hp = 10000;
                actor.buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1);
            }
            const auto owned = ore_test::ownedItems(*pParty);
            remaining_healing_test::Boundary boundary([] {}); // Pause after the real book prefix, without substituting source or damage.
            game.castSpell(caster, SPELL_SPIRIT_SPIRIT_LASH);
            game.tick();
            ASSERT_EQ(boundary.hits, 1);
            ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
            ASSERT_NO_FATAL_FAILURE(sc::pointAtPhysicalActor(game, targets[0]));
            native_damage_test::Rolls rolls;
            rolls.mode = 2;
            rolls.diceOnly = true; // Only the declared4/7-face damage requests alternate, all other gameplay draws retain a legal upper endpoint.
            RandomEngine *previous = grng;
            MM_AT_SCOPE_EXIT(grng = previous);
            grng = &rolls;
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(3);
            ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_EQ(pActors[targets[0]].hp, 9940); // Native2d4=(1+4), times skill10, plus10.
            EXPECT_EQ(pActors[targets[1]].hp, 9940);
            EXPECT_EQ(pActors[targets[2]].hp, 10000);
            EXPECT_EQ(rolls.bounds, std::vector<int>(4, 4)); // Two actual receivers, each owns its native two-die roll.
            EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - pSpellDatas[SPELL_SPIRIT_SPIRIT_LASH].mana_per_skill[mastery]);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            ++casts;
        }
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(casts, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_damage_table_fields", metadata);
    testing::Test::RecordProperty("direct_production_damage_rule_endpoint_observations", methods);
    testing::Test::RecordProperty("actual_SpiritLash_book_and_target_inputs", casts);
    testing::Test::RecordProperty("actual_SpiritLash_near_receiver_contacts", casts * 2);
}


GAME_TEST(MM8BuffProducerConsumers, LegalSpiritBodyAndCompositePayloadsUseOneInitializedGame) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const Character prototype = pParty->pCharacters[0];
    for (size_t id : {0u, 7u, 11u, 28u, 49u}) {
        pParty->pCharacters.rosterAt(id) = prototype;
        pParty->pCharacters.rosterAt(id).uLevel = 30;
    }
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 11, 28, 49});
    GameUI_LoadPlayerPortraitsAndVoices();
    const auto state = [](const SpellBuff &buff) {
        return std::tuple(buff.expireTime.ticks(), std::to_underlying(buff.skillMastery), buff.power, buff.overlayId, buff.caster, buff.isGM);
    };
    struct Row { int native; int firstMastery; };
    constexpr std::array rows = {Row{46, 1}, Row{47, 1}, Row{50, 2}, Row{51, 2}, Row{71, 2}, Row{73, 2},
        Row{75, 3}, Row{83, 2}, Row{85, 3}, Row{86, 3}, Row{95, 2}};
    int attempts = 0, actorTargets = 0;
    for (const auto row : rows) {
        const SpellId spell = *mm8::engineSpell(row.native);
        for (int rank = row.firstMastery; rank <= 4; ++rank) {
            const auto mastery = static_cast<Mastery>(rank);
            for (int caster : {0, 4}) {
                for (int targetKind = 0; targetKind < (row.native == 47 ? 2 : 1); ++targetKind) {
                    SCOPED_TRACE(fmt::format("buffProducer{} mastery{} caster{} actor{}", row.native, rank, caster, targetKind));
                    gameTimer->setPaused(false);
                    Class legalClass = CLASS_MM8_KNIGHT;
                    bool eligible = false;
                    for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
                        auto &source = pParty->pCharacters[caster];
                        source.classType = *mm8::engineClass(nativeClass);
                        source.mm8ClassForm.reset();
                        if (source.maxSkillMastery(skillForSpell(spell)) >= mastery) {
                            legalClass = source.classType;
                            eligible = true;
                            break;
                        }
                    }
                    ASSERT_TRUE(eligible);
                    ASSERT_NO_FATAL_FAILURE(remaining_healing_test::ready(game, spell, mastery, caster, legalClass));
                    const int sourceWord = caster == 0 ? 1 : 50; // Explicit retained source policy, not original occupied-slot encoding.
                    const bool personal = row.native == 46 || row.native == 47 || row.native == 50 ||
                        row.native == 71 || row.native == 73 || row.native == 95;
                    const bool partyPersonal = row.native == 46 ? rank >= 2 : row.native == 50 || row.native == 95 ? rank >= 3 :
                        row.native == 73 ? rank == 4 : false;
                    const bool targeted = personal && !partyPersonal;
                    std::array<decltype(prototype.pCharacterBuffs), 50> expectedPersonal;
                    std::array<decltype(prototype.mm8CharacterBuffs), 50> expectedRacial;
                    for (size_t id = 0; id < 50; ++id) {
                        expectedPersonal[id] = pParty->pCharacters.rosterAt(id).pCharacterBuffs;
                        expectedRacial[id] = pParty->pCharacters.rosterAt(id).mm8CharacterBuffs;
                    }
                    auto expectedParty = pParty->pPartyBuffs;
                    const auto owned = ore_test::ownedItems(*pParty);
                    const auto gold = pParty->GetGold();
                    int actor = -1;
                    if (targetKind) {
                        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                        actor = game.spawnMonster(pParty->pos + forward * 600, static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
                        game.tick(2); // Ordinary scene publication makes the physical target pickable.
                    }
                    remaining_healing_test::Boundary boundary([] {});
                    game.castSpell(caster, spell);
                    game.tick();
                    ASSERT_EQ(boundary.hits, 1);
                    const Time committed = pParty->GetPlayingTime();
                    if (targeted) {
                        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                        if (targetKind) {
                            ASSERT_NO_FATAL_FAILURE(spell_catalogue_test::pointAtPhysicalActor(game, actor));
                            game.pressAndReleaseButton(BUTTON_LEFT);
                        } else {
                            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
                        }
                    }
                    game.tick(3);
                    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                    const auto make = [&](Duration duration, int power, int overlay, int source) {
                        SpellBuff result;
                        result.expireTime = committed + duration;
                        result.skillMastery = mastery;
                        result.power = power;
                        result.overlayId = overlay;
                        result.caster = source;
                        return result;
                    };
                    const auto personalBuff = [&](CharacterBuff key, Duration duration, int power, int overlay = 0) {
                        for (int slot = 0; slot < 5; ++slot) {
                            if (partyPersonal || row.native == 86 || slot == 4)
                                expectedPersonal[std::array<size_t, 5>{0, 7, 11, 28, 49}[slot]][key] = make(duration, power, overlay, 0);
                        }
                    };
                    const Duration usual = Duration::fromMinutes(rank <= 2 ? 110 : rank == 3 ? 210 : 660);
                    switch (row.native) {
                    case 46: personalBuff(CHARACTER_BUFF_BLESS, usual, 15); break; // Original427FDE..428163.
                    case 47:
                        if (targetKind) {
                            const auto expected = make(Duration::fromMinutes(5), 10 * (rank == 1 ? 1 : rank == 2 ? 2 : rank == 3 ? 4 : 6), 0, -1);
                            EXPECT_EQ(state(pActors[actor].buffs[ACTOR_BUFF_FATE]), state(expected));
                            ++actorTargets;
                        } else {
                            personalBuff(CHARACTER_BUFF_FATE, Duration::fromMinutes(5), 10 * (rank == 1 ? 1 : rank == 2 ? 2 : rank == 3 ? 4 : 6));
                        }
                        break;
                    case 50: personalBuff(CHARACTER_BUFF_PRESERVATION, Duration::fromMinutes(rank == 4 ? 210 : 110), 0); break;
                    case 51: expectedParty[PARTY_BUFF_HEROISM] = make(usual, 15, sourceWord, -1); break;
                    case 71: personalBuff(CHARACTER_BUFF_REGENERATION, Duration::fromHours(10), rank, 0); break;
                    case 73: personalBuff(CHARACTER_BUFF_HAMMERHANDS, Duration::fromHours(10), 10, 10); break;
                    case 75: expectedParty[PARTY_BUFF_PROTECTION_FROM_MAGIC] = make(Duration::fromHours(10), 10, sourceWord, -1); break;
                    case 83: expectedParty[PARTY_BUFF_DAY_OF_GODS] = make(Duration::fromHours((rank + 1) * 10), (rank + 1) * 10 + 10, sourceWord, -1); break;
                    case 85:
                        for (PartyBuff key : {PARTY_BUFF_RESIST_BODY, PARTY_BUFF_RESIST_MIND, PARTY_BUFF_RESIST_FIRE,
                            PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_EARTH})
                            expectedParty[key] = make(Duration::fromHours((rank + 1) * 10), (rank + 1) * 10, sourceWord, -1);
                        // Original42C61B..664 also has source WORD. Retain the existing unused-power-zero policy separately.
                        for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE})
                            expectedParty[key] = make(Duration::fromHours((rank + 1) * 10), 0, sourceWord, -1);
                        break;
                    case 86: {
                        const auto duration = Duration::fromMinutes(1 + (rank == 3 ? 60 : 75) * 10);
                        personalBuff(CHARACTER_BUFF_BLESS, duration, 15);
                        for (PartyBuff key : {PARTY_BUFF_HEROISM, PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN})
                            expectedParty[key] = make(duration, key == PARTY_BUFF_SHIELD ? 0 : 15, sourceWord, -1);
                        expectedParty[PARTY_BUFF_HASTE] = make(Duration::fromMinutes(60 + (rank == 3 ? 12 : 20) * 10), 15, sourceWord, -1);
                        break;
                    }
                    case 95: personalBuff(CHARACTER_BUFF_PAIN_REFLECTION, Duration::fromMinutes(rank == 4 ? 210 : 110), 15); break;
                    default: FAIL() << "Unowned native producer";
                    }
                    for (size_t id = 0; id < 50; ++id) {
                        const auto &body = pParty->pCharacters.rosterAt(id);
                        for (CharacterBuff key : body.pCharacterBuffs.indices())
                            EXPECT_EQ(state(body.pCharacterBuffs[key]), state(expectedPersonal[id][key])) << "roster=" << id << " personal=" << std::to_underlying(key);
                        for (CharacterBuff key : body.mm8CharacterBuffs.indices())
                            EXPECT_EQ(state(body.mm8CharacterBuffs[key]), state(expectedRacial[id][key])) << "roster=" << id << " racial=" << std::to_underlying(key);
                    }
                    for (PartyBuff key : expectedParty.indices())
                        EXPECT_EQ(state(pParty->pPartyBuffs[key]), state(expectedParty[key])) << "party=" << std::to_underlying(key);
                    EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - pSpellDatas[spell].mana_per_skill[mastery]);
                    EXPECT_GT(pParty->pCharacters[caster].timeToRecovery, 0_ticks);
                    EXPECT_TRUE(pParty->pCharacters[caster].knowsSpell(spell));
                    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                    EXPECT_EQ(pParty->GetGold(), gold);
                    ++attempts;
                }
            }
        }
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(attempts, 72);
    EXPECT_EQ(actorTargets, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_legal_spirit_body_composite_payload_inputs", attempts);
    testing::Test::RecordProperty("actual_Fate_actor_target_inputs", actorTargets);

    int auxiliary = 0;
    for (int native : {45, 69}) {
        const SpellId spell = *mm8::engineSpell(native);
        for (int rank = 1; rank <= 4; ++rank) {
            const auto mastery = static_cast<Mastery>(rank);
            for (int caster : {0, 4}) {
                SCOPED_TRACE(fmt::format("auxiliary native{} mastery{} caster{}", native, rank, caster));
                gameTimer->setPaused(false);
                Class legalClass = CLASS_MM8_KNIGHT;
                bool eligible = false;
                for (int candidate = 0; candidate < 16; ++candidate) {
                    auto &source = pParty->pCharacters[caster];
                    source.classType = *mm8::engineClass(candidate);
                    source.mm8ClassForm.reset();
                    if (source.maxSkillMastery(skillForSpell(spell)) >= mastery) {
                        legalClass = source.classType;
                        eligible = true;
                        break;
                    }
                }
                ASSERT_TRUE(eligible);
                ASSERT_NO_FATAL_FAILURE(remaining_healing_test::ready(game, spell, mastery, caster, legalClass));
                std::array<int, 5> baseBodyResistance;
                for (int slot = 0; slot < 5; ++slot)
                    baseBodyResistance[slot] = pParty->pCharacters[slot].GetActualResistance(ATTRIBUTE_RESIST_BODY);
                const auto owned = ore_test::ownedItems(*pParty);
                auto expected = pParty->pPartyBuffs;
                remaining_healing_test::Boundary boundary([] {});
                game.castSpell(caster, spell);
                game.tick(3);
                ASSERT_EQ(boundary.hits, 1);
                ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                const int sourceWord = caster == 0 ? 1 : 50;
                SpellBuff buff;
                buff.expireTime = pParty->GetPlayingTime() + Duration::fromMinutes(native == 69 ? 600 : rank == 1 ? 100 : rank == 2 ? 300 : 600);
                buff.skillMastery = mastery;
                buff.power = native == 45 ? sourceWord : 10 * rank;
                buff.overlayId = native == 45 ? 0 : sourceWord;
                const PartyBuff key = native == 45 ? PARTY_BUFF_DETECT_LIFE : PARTY_BUFF_RESIST_BODY;
                expected[key] = buff; // Independent original42A3FF and427DD8 operands, not an observed-field oracle.
                for (PartyBuff candidate : expected.indices())
                    EXPECT_EQ(state(pParty->pPartyBuffs[candidate]), state(expected[candidate])) << std::to_underlying(candidate);
                for (int slot = 0; slot < 5; ++slot)
                    EXPECT_EQ(pParty->pCharacters[slot].GetActualResistance(ATTRIBUTE_RESIST_BODY), baseBodyResistance[slot] + (native == 69 ? 10 * rank : 0));
                const int fee = mm8::executable().i16(0x4F6860 + 20 * native + 2 * (rank - 1));
                EXPECT_EQ(pParty->pCharacters[caster].mana, 1000 - fee);
                EXPECT_GT(pParty->pCharacters[caster].timeToRecovery, 0_ticks);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                ++auxiliary;
            }
        }
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(auxiliary, 16);
    testing::Test::RecordProperty("actual_DetectLife_BodyProtection_payload_inputs", auxiliary);
    testing::Test::RecordProperty("total_actual_buff_producer_inputs", attempts + auxiliary);
}
