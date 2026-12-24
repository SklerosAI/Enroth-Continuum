#include "MM8PartyDeath.h"


#include <algorithm>
#include <bit>
#include <cstdint>

#include "Application/GameConfig.h"

#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Random/Random.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr PartyFlag carriedSpriteFlag = static_cast<PartyFlag>(0x800);

static void clearSpriteCarrier(Party *party) {
    // Native44AC4A. SpecialJump66 carries the party with a temporary sprite, not its held inventory item.
    party->uFlags &= ~carriedSpriteFlag;
    party->mm8CarriedSpriteIndex = -1;
}

PartyDeathDestination partyDeathDestination(bool reachedRavenshore) {
    // MM8-Rel.exe462BAF..462C15, one-based native quest93. These are independent of MM7's map identities.
    return reachedRavenshore ? PartyDeathDestination{"out02.odm", {8315, -15562, 277}, 0} :
                              PartyDeathDestination{"out01.odm", {3766, 7649, 545}, 1248};
}

static void continuePartyDeath(Party *party, const std::function<int(const Character &)> &maxHealth,
    const std::function<int(const Character &)> &maxMana, const std::function<void()> &clearWorldEffects) {
    if (party->pCharacters.gameTitle() != GameTitle::MM8 || party->pCharacters.empty() || !maxHealth || !maxMana)
        throw Exception("MM8 defeat continuation needs an occupied MM8 party and explicit vital rules");
    clearSpriteCarrier(party);
    party->uNumDeaths = std::bit_cast<int32_t>(static_cast<uint32_t>(party->uNumDeaths) + 1);
    party->days_played_without_rest = 0;
    party->playing_time += Duration::fromDays(7);
    party->uFlags &= ~(PARTY_FLAG_WATER_DAMAGE | PARTY_FLAG_BURNING);
    party->uNumGold = 0;
    clearWorldEffects(); // Native462A9B..462B30 lies between penalties and occupied-member revival.
    party->pPartyBuffs.fill(SpellBuff()); // Native memset320, not per-buff overlay-release callbacks.
    for (Character &member : party->pCharacters) {
        member.conditions.resetAll();
        member.pCharacterBuffs.fill(SpellBuff());
        member.mm8CharacterBuffs.fill(SpellBuff()); // Together these are the native27 personal slots.
        member.health = maxHealth(member);
        member.mana = maxMana(member);
    }
    party->setActiveCharacterIndex(0);
    const auto destination = partyDeathDestination(party->_questBits[static_cast<QuestBit>(93)]);
    party->pos = destination.position;
    party->_viewYaw = destination.yaw;
    party->_viewPitch = 0;
    party->uFallStartZ = party->pos.z;
    party->velocity = Vec3f();
}

void applyPartyDeath(Party *party, const std::function<int(const Character &)> &maxHealth,
                     const std::function<int(const Character &)> &maxMana) {
    continuePartyDeath(party, maxHealth, maxMana, [] {});
}

static bool nativePeasant(const Actor &actor) {
    // Native436F99 uses the native faction override, otherwise the native three-variant monster family.
    int family = std::to_underlying(actor.hostilityGroup);
    if (!family)
        family = (std::to_underlying(actor.monsterInfo.id) - 1) / 3 + 1;
    return family == 1 || family == 7 || family == 8 || family == 10 || family == 17 || family == 21 || family == 23 || family == 56;
}

static void resetActorsAfterPartyDeath() {
    // Native40928C. Dead actors remain dead. This path has neither MM7 alignment maps nor its peasant numbering.
    Actor::fitAITargetsToActors();
    std::ranges::fill(ai_near_actors_targets_pid, Pid());
    for (size_t index = 0; index < pActors.size(); ++index) {
        Actor &actor = pActors[index];
        if (actor.CanAct() || actor.aiState == Disabled) {
            actor.pos = actor.initialPosition;
            actor.hp = actor.monsterInfo.hp;
            if (actor.aiState != Disabled)
                Actor::AI_Stand(index, ai_near_actors_targets_pid[index], actor.monsterInfo.recoveryTime, nullptr);
        }
        actor.monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
        if (nativePeasant(actor))
            actor.ResetAggressor();
        actor.ResetHasItem();
        if (actor.attributes & ACTOR_UNKNOW9)
            Actor::_4031C1_update_job_never_gets_called(index, pParty->uCurrentHour, 1);
    }
}

void respawnDeadParty() {
    const auto destination = partyDeathDestination(pParty->_questBits[static_cast<QuestBit>(93)]);
    const MapId map = pMapTable->GetMapInfo(destination.mapName);
    if (map == MAP_INVALID)
        throw Exception("MM8 defeat destination has no matching native map");
    pAudioPlayer->stopSounds();
    for (Actor &actor : pActors)
        actor.ResetAggressor(); // Native4629E2..4629FD, before retaining the old map's delta.
    clearSpriteCarrier(pParty);
    pMediaPlayer->PlayFullscreenMovie("losegame");
    if (pMovie_Track)
        pMediaPlayer->Unload();
    const Time parkedVisitTime = pParty->GetPlayingTime();
    parkCurrentMapBeforeDeath(); // NativeSaveGame(0,0), before the skipped week. Never a named durable autosave.
    for (Character &member : pParty->pCharacters)
        member.giveAward(static_cast<AwardId>(43));

    continuePartyDeath(pParty, [](const Character &member) { return member.GetMaxHealth(); },
        [](const Character &member) { return member.GetMaxMana(); }, [] {
            // Native temporary sprites are removed AFTER parking and the skipped week.
            for (size_t index = 0; index < pSpriteObjects.size(); ++index) {
                const auto id = pSpriteObjects[index].uObjectDescID;
                if (id && (pObjectTable->pObjects.at(id).uFlags & OBJECT_DESC_TEMPORARY))
                    SpriteObject::Remove(index);
            }
            engine->particle_engine->ResetParticles();
            pAudioPlayer->playUISound(INTERFACE_SOUND_GOLD);
            pActiveOverlayList->Reset();
            if (pParty->bTurnBasedModeOn) {
                pTurnEngine->End(true);
                pParty->bTurnBasedModeOn = false;
            }
        });
    if (engine->_currentLoadedMapId != map) {
        if (engine->config->gameplay.FixMM8DefeatLeaveEvent.value()) {
            const Party *source = pParty;
            const MapId sourceMap = engine->_currentLoadedMapId;
            const uint64_t sourceGeneration = mm8SessionBackingGeneration();
            const GameState sourceState = uGameState;
            onMapLeave(); // GrayFace native462C64 point: after revival/placement, before cross-map publication only.
            if (pParty != source || engine->_currentLoadedMapId != sourceMap || mm8SessionBackingGeneration() != sourceGeneration ||
                uGameState != sourceState || engine->_pendingTransition)
                return; // A replacement callback owns its world/session/transition, including the revival/cleanup tail.
            parkCurrentMapAfterDeathLeave(*source, sourceMap, sourceGeneration, parkedVisitTime);
        }
        engine->_pendingTransition = MapDestination(map, PartyPlacement(pParty->pos, pParty->_viewYaw, pParty->_viewPitch, 0));
        PrepareWorld(1);
    }
    animTimer->setPaused(false);
    gameTimer->setPaused(false);
    resetActorsAfterPartyDeath();
    const int speaker = pParty->getRandomActiveCharacterId(vrng);
    if (speaker != -1)
        pParty->pCharacters[speaker].playReaction(SPEECH_CHEATED_DEATH);
    engine->_statusBar->setEvent(LSTR_ONCE_AGAIN_YOUVE_CHEATED_DEATH);
    uGameState = GAME_STATE_PLAYING;
}

} // namespace mm8
