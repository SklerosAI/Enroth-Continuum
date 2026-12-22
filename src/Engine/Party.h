#pragma once

#include <cstdint>
#include <array>
#include <vector>
#include <string>
#include <algorithm>

#include "Engine/Objects/Item.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Objects/Character.h"
#include "Engine/PartyCharacters.h"
#include "Engine/MM8/MM8PartyServices.h"
#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Timer.h"

#include "Engine/Data/SoundEnums.h"

#include "Core/Time/Time.h"

#include "Library/Geometry/Point.h"

#include "Utility/IndexedBitset.h"

#include "ArenaEnums.h"
#include "PartyEnums.h"

class RandomEngine;

struct ActionQueue {
    inline ActionQueue() : uNumActions(0) {}

    void Add(PartyAction action);
    void Reset();
    PartyAction Next();

    unsigned int uNumActions = 0;
    PartyAction pActions[30]{};
};

struct PartyTimeStruct {
    IndexedArray<Time, HOUSE_FIRST_TOWN_HALL, HOUSE_LAST_TOWN_HALL> bountyHuntNextGenTime; // Size was 10 originally.
    IndexedArray<Time, HOUSE_FIRST_SHOP, HOUSE_LAST_SHOP> shopNextRefreshTime;
    IndexedArray<Time, HOUSE_FIRST_MAGIC_GUILD, HOUSE_LAST_MAGIC_GUILD> guildNextRefreshTime;
    IndexedArray<Time, HOUSE_FIRST_SHOP, HOUSE_LAST_SHOP> shopBanTimes;
    std::array<Time, 10> CounterEventValues;  // (0xACD314h in Silvo's binary)
    std::array<Time, 29> HistoryEventTimes;  // (0xACD364h in Silvo's binary)
    std::array<Time, 20> _s_times;  // 5d8 440h+8*51     //(0xACD44Ch in Silvo's binary)
};

/**
 * Gold the party finds, as `Party::foundGold` works it out.
 */
struct FoundGold {
    int64_t gold = 0; // MM8 native word, or legacy Factor/Banker/Pirate result.
    int64_t hirelingShare = 0; // The hirelings' cut of `gold`.
    std::string status; // Empty for a silent find.
};

struct Party {
    Party() : playing_time(), last_regenerated() {
        zero(false);
    }

    void Zero();

    Segment<int> autonoteIndices() const;
    bool hasAutonote(int note) const;
    void setAutonote(int note, bool value = true);

    /** Refills all twelve physical MM8 guild groups, independently of the nine visible magic schools. */
    void generateMM8GuildStock(HouseId house);

    void resetCharacterEmotions();

    /**
     * @offset 0x4909F4
     */
    void updateCharactersAndHirelingsEmotions();

    /**
     * @offset 0x490D02
     */
    void restAndHeal();

    /**
     * @offset 0x49135E
     */
    unsigned int fame();

    /**
     * @offset 0x49137D
     */
    void createDefaultParty();
    void Reset();
    void ResetPosMiscAndSpellBuffs();

    /**
     * @offset 0x493244
     */
    bool hasItem(ItemId uItemID);

    /**
     * @param item                      Item to hold in mouse.
     * @param offset                    Item's bitmap offset relative to cursor position. Always non-positive.
     * @offset 0x4936E1
     */
    void setHoldingItem(const Item &item, Pointi offset = {});

    Item takeHoldingItem();

    /**
     * Makes the first character that can act the active one.
     */
    void setActiveToFirstCanAct();

    /**
     * Picks the active character for the next action. Keeps the current one if it can act and has recovered,
     * otherwise picks the next character that has, or no one if none has.
     */
    void switchToNextActiveCharacter();

    /**
     * @offset 0x497FC5
     */
    bool checkPartyPerceptionAgainstCurrentMap();

    /**
     * @return                          Total number of characters who can act.
     */
    int canActCount() const;

    /**
     * @offset 0x48C6F6
     */
    bool addItemToParty(Item *pItem, bool isSilent = false);

    /** Initializes the optional MM7 collection ledger from items currently owned by the party. */
    void initializeCollectedArtifactsFromOwnedItems();

    /** Records a real party acquisition when the optional MM7 collection behavior is enabled. */
    void recordArtifactAcquisition(const Item &item);

    /**
     * @offset 0x43AD34
     */
    void yell();
    int CountHirelings();

    void GivePartyExp(int pEXPNum);

    int GetPartyReputation();

    /**
     * @param amount                    Gold found.
     * @param policy                    Whether the hirelings share in it, and whether the status bar tells.
     * @return                          The gold, the hirelings' share of it and the status bar message, without giving
     *                                  the party anything.
     */
    FoundGold foundGold(int64_t amount, GoldReceivePolicy policy) const;

    /**
     * @offset 0x420C05
     */
    void partyFindsGold(int64_t amount, GoldReceivePolicy policy);
    void placeHeldItemInInventoryOrDrop();
    void dropHeldItem();

    int64_t GetGold() const;
    void SetGold(int64_t amount, bool silent = false);
    void AddGold(int64_t amount);
    void TakeGold(int64_t amount, bool silent = false);

    int GetFood() const;
    void SetFood(int amount);
    void TakeFood(int amount);
    void GiveFood(int amount);

    int64_t GetBankGold() const;
    void SetBankGold(int64_t amount);
    void AddBankGold(int64_t amount);
    void TakeBankGold(int64_t amount);

    int GetFine() const;
    void SetFine(int amount);
    void AddFine(int amount);
    void TakeFine(int amount);

    /**
     * Perform resting activity within current frame.
     * Used to simulate party resting through time.
     *
     * @offset 0x41F5BE
     */
    static void restOneFrame();

    /**
     * New function - applies fall damage with modifiers to all party members 
     * @param distance                    Fall distance
     * @param respectPersonalProtection   False only for MM8 native outdoor post-collision landing.
     */
    void giveFallDamage(int distance, bool respectPersonalProtection = true);

    inline bool wizardEyeActive() const {
        return pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Active();
    }
    inline Mastery wizardEyeSkillLevel() const {
        return pPartyBuffs[PARTY_BUFF_WIZARD_EYE].skillMastery;
    }
    inline bool TorchlightActive() const {
        return pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active();
    }
    inline bool FlyActive() const {
        return pPartyBuffs[PARTY_BUFF_FLY].Active();
    }
    inline bool WaterWalkActive() const {
        return pPartyBuffs[PARTY_BUFF_WATER_WALK].Active();
    }
    inline bool ImmolationActive() const {
        return pPartyBuffs[PARTY_BUFF_IMMOLATION].Active();
    }
    inline Mastery ImmolationSkillLevel() const {
        return pPartyBuffs[PARTY_BUFF_IMMOLATION].skillMastery;
    }
    inline bool FeatherFallActive() const {
        return pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Active();
    }
    inline bool Invisible() const {
        return pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active();
    }

    inline bool GetRedAlert() const {
        return uFlags & PARTY_FLAG_ALERT_RED;
    }
    inline void SetRedAlert() { uFlags |= PARTY_FLAG_ALERT_RED; }
    inline bool GetYellowAlert() const {
        return uFlags & PARTY_FLAG_ALERT_YELLOW;
    }
    inline void SetYellowAlert() { uFlags |= PARTY_FLAG_ALERT_YELLOW; }

    inline bool GetRedOrYellowAlert() const {
        return uFlags & PARTY_FLAG_ALERT_RED_OR_YELLOW;
    }

    inline bool isAirborne() const {
        return uFlags & PARTY_FLAG_AIRBORNE;
    }

    inline void setAirborne(bool new_state) {
        if (new_state) {
            uFlags |= PARTY_FLAG_AIRBORNE;
        } else {
            uFlags &= ~PARTY_FLAG_AIRBORNE;
        }
    }

    /**
     * @param itemId                    Item type to check, e.g. `ITEM_ARTIFACT_LADYS_ESCORT`.
     * @return                          Whether the provided item is worn by at least one member of the party.
     */
    bool wearsItem(ItemId itemId) const {
        for (const Character &character : pCharacters)
            if (character.wearsItem(itemId))
                return true;
        return false;
    }

    /**
     * Return id of random character that can still act.
     *
     * @param rng         Random generator used.
     * @return            ID of character or -1 if none of the character cat act.
     */
    int getRandomActiveCharacterId(RandomEngine *rng) const;

    /**
     * Return id of character that is represented by given pointer.
     *
     * @param character     `Character` pointer.
     * @return              0-based index of the given character in party.
     */
    int getCharacterIdInParty(const Character *character) const {
        return pCharacters.activeIndexOf(character);
    }

    Time &GetPlayingTime() { return this->playing_time; }

    bool isPartyEvil();
    bool isPartyGood();

    /**
     * @offset 0x46A89E
     */
    size_t immolationAffectedActors(int *affected, size_t affectedArrSize, size_t effectRange);

    void setDelayedReaction(SpeechId speech, int id) {
        if (!_delayedReactionTimer) {
            _delayedReactionTimer = Duration::fromRealtimeSeconds(2);
            _delayedReactionSpeech = speech;
            _delayedReactionCharacterId = id;
        }
    }

    void updateDelayedReaction() {
        if (_delayedReactionTimer) {
            _delayedReactionTimer = std::max(0_ticks, _delayedReactionTimer - animTimer->dt());
            if (!_delayedReactionTimer && pCharacters[_delayedReactionCharacterId].CanAct()) {
                pCharacters[_delayedReactionCharacterId].playReaction(_delayedReactionSpeech);
            }
        }
    }

    int height = 0; // Party height, 192 by default.
    int eyeLevel = 0; // Party eye level, 160 by default.
    int mm8DefaultHeight = 192; // Native defaults remain distinct from current crouched/adjusted dimensions.
    int mm8DefaultEyeLevel = 160;
    int radius = 0; // Party radius, 37 by default.
    int _yawGranularity = 0;
    int walkSpeed = 0; // Party walk speed, units per real time second.
    int _yawRotationSpeed = 0;  // deg/s
    int jump_strength = 0; // jump strength, higher value => higher jumps, default 5.
    Time playing_time;  // uint64_t uTimePlayed;
    Time last_regenerated; // Timestamp when HP/MP regeneration was done last time.
    PartyTimeStruct PartyTimes;
    Vec3f pos;
    Vec3f velocity; // Party speed, negative z => falling, positive z => jumping.
                 // Note that only z component is preserved between frames, x & y are fully determined by the keys pressed.
    int _viewYaw = 0; // View yaw in polar coordinates, 0 is positive X, 512 (pi/2) is positive Y.
    int _viewPitch = 0; // View pitch in polar coordinates, 0 is horizontal, positive is looking up, negative is looking down.
    int sPartySavedFlightZ = 0;  // this saves the Z position when flying without bob mods
    int floor_face_id = -1;  // Face the party is standing on, -1 for none.
    SoundId currentWalkingSound = SOUND_Invalid; // previously was 'walk_sound_timer'
    Time _6FC_water_lava_timer;
    int uFallStartZ = 0;
    unsigned int bFlying = 0;
    int32_t mm8CarriedSpriteIndex = 0; // Native party+9E8. Only consumed while native party flag0x800 is set.
    int hirelingScrollPosition = 0;
    char cNonHireFollowers = 0;  // number of non hireling party guests

    // TODO(captainurist): #time replace with GetCurrentCivilTime().
    int uCurrentYear = 0;
    int uCurrentMonth = 0;
    int uCurrentMonthWeek = 0;
    int uCurrentDayOfMonth = 0;  // unsigned int uDaysPlayed;
    int uCurrentHour = 0;
    int uCurrentMinute = 0;
    int uCurrentTimeSecond = 0;

    int uNumFoodRations = 0;
    int uNumGold = 0;
    int uNumGoldInBank = 0;
    int uNumDeaths = 0;
    int uNumPrisonTerms = 0;
    int uNumBountiesCollected = 0;
    IndexedArray<MonsterId, HOUSE_FIRST_TOWN_HALL, HOUSE_LAST_TOWN_HALL> monster_id_for_hunting;
    IndexedArray<bool, HOUSE_FIRST_TOWN_HALL, HOUSE_LAST_TOWN_HALL> monster_for_hunting_killed;
    std::array<MM8BountyBoard, 5> mm8BountyBoards = {};
    unsigned char days_played_without_rest = 0;
    IndexedBitset<QBIT_FIRST, QBIT_LAST> _questBits;
    IndexedArray<bool, HOUSE_FIRST_ARCOMAGE_TAVERN, HOUSE_LAST_ARCOMAGE_TAVERN> pArcomageWins;
    std::array<bool, 11> mm8ArcomageWins = {};
    ArenaState arenaState = ARENA_STATE_INITIAL;
    ArenaLevel arenaLevel = ARENA_LEVEL_INVALID;
    IndexedArray<uint8_t, ARENA_LEVEL_FIRST_VALID, ARENA_LEVEL_LAST_VALID> uNumArenaWins;
    IndexedArray<bool, ITEM_FIRST_SPAWNABLE_ARTIFACT, ITEM_LAST_SPAWNABLE_ARTIFACT> isArtifactGenerated;  // 7ba
    IndexedArray<bool, ITEM_FIRST_SPAWNABLE_ARTIFACT, ITEM_LAST_SPAWNABLE_ARTIFACT> isArtifactCollected;
    std::array<bool, 43> mm8GeneratedArtifacts = {}; // Native MM8 artifact IDs 500..542, separate from legacy saves.
    mm8::FortuneState mm8Fortune;
    mm8::ArtifactCollectionState mm8ArtifactCollection;
    mm8::ArtifactRecoveryState mm8ArtifactRecovery;
    std::vector<MM8ItemRecord> mm8Storage;
    uint64_t mm8StorageRevision = 0; // Process-local stale-input fence, not item identity.
    bool artifactCollectionInitialized = false;
    bool architectRingClaimed = false;
    bool warlordRingClaimed = false;
    uint8_t artifactCollectionVersion = 0;
    IndexedBitset<1, 208> _autonoteBits;
    IndexedBitset<1, 300> mm8AutonoteBits; // Title-owned storage. Legacy snapshot bytes remain unchanged.
    int uNumArcomageWins = 0;
    int uNumArcomageLoses = 0;
    bool bTurnBasedModeOn = false;
    PARTY_FLAGS_2 uFlags2 = {};
    PartyAlignment alignment = PartyAlignment_Neutral;
    IndexedArray<SpellBuff, PARTY_BUFF_FIRST, PARTY_BUFF_LAST> pPartyBuffs;
    PartyCharacters pCharacters;
    std::array<NPCData, 2> pHirelings;
    std::array<NPCSacrificeStatus, 2> pHirelingsSacrifice;
    Item pPickedItem;
    PartyFlags uFlags;
    IndexedArray<std::array<Item, 12>, HOUSE_FIRST_SHOP, HOUSE_LAST_SHOP> standartItemsInShops;
    IndexedArray<std::array<Item, 12>, HOUSE_FIRST_SHOP, HOUSE_LAST_SHOP> specialItemsInShops;
    IndexedArray<std::array<Item, 12>, HOUSE_FIRST_MAGIC_GUILD, HOUSE_LAST_MAGIC_GUILD> spellBooksInGuilds;
    std::vector<std::array<std::array<Item, 12>, 12>> mm8SpellBooksInGuilds; // Houses139..172; physical groups0..11, visible schools0..8.
    IndexedArray<Time, HOUSE_FIRST_MAGIC_GUILD, HOUSE_172> mm8GuildNextRefreshTime;
    std::string pHireling1Name;
    std::string pHireling2Name;
    Duration armageddon_timer;
    int armageddonDamage = 0;
    // Keeps track of how many impulses have been applied to actors during armeggeddon
    // Stops actors being yeeted high in the air at high fps
    int armageddonForceCount = 0;
    std::array<Duration, 5> pTurnBasedCharacterRecoveryTimes; // MM7 snapshots retain exactly four entries.
    IndexedArray<int, HOUSE_FIRST_SHOP, HOUSE_LAST_SHOP> InTheShopFlags;
    int uFine = 0;
    int mm6Reputation = 0; // MM6 keeps one party-wide reputation and positive is good. MM7 keeps it per location.
    std::uint32_t mm6ArcomageWins = 0; // Championship venues 92..112, independent of native MM7/MM8 ledgers.
    bool magisterRingClaimed = false;
    std::array<bool, 21> mm6TavernDrinks = {}; // MM6 taverns 92 to 112 where the party had a drink.
    std::array<int, 21> mm6TavernTips = {}; // npcnews.txt entry each MM6 tavern's barkeep tells for a tip, 0 for none yet.
    int mm6Bribes = 0; // Street NPCs the party has bribed, every bribe raises the price of the next one.
    MapId mm6LastTown = MAP_INVALID; // Town where the party last walked into a house, MM6 Town Portal goes there.
    float TorchLightLastIntensity = 0.0f;

    Duration _roundingDt;  // keeps track of rounding remainder for recovery
    bool _ranSinceRecovery = false; // Set by running movement, read and cleared by the recovery pass.

    Duration _delayedReactionTimer;
    SpeechId _delayedReactionSpeech = SPEECH_NONE;
    int _delayedReactionCharacterId = -1;

    std::array<bool, 5> playerAlreadyPicked = {{}};  // Runtime selection history; legacy wire layouts remain four-member.

    /**
     * @return                          0-based index of the active character. Asserts that there is one, so check
     *                                  `hasActiveCharacter()` first.
     */
    int activeCharacterIndex() const {
        assert(hasActiveCharacter());
        return _activeCharacterIndex;
    }

    /**
     * @param index                     0-based index of the character to make active. Pass `-1` to make no one active.
     */
    void setActiveCharacterIndex(int index) {
        assert(index >= -1 && index < std::ssize(pCharacters));
        _activeCharacterIndex = index;
    }
    bool hasActiveCharacter() const {
        return _activeCharacterIndex >= 0;
    }
    Character &activeCharacter() {
        assert(hasActiveCharacter());
        return pCharacters[_activeCharacterIndex];
    }

 private:
    void zero(bool resetMouseCursor);
    int _activeCharacterIndex = -1;
};

extern Party *pParty;  // idb

extern ActionQueue *pPartyActionQueue;

bool TestPartyQuestBit(QuestBit bit);

/**
 * Perform resting without healing.
 *
 * @param restTime      Resting time.
 * @offset 0x4938D1
 */
void Rest(Duration restTime);

/**
 * Perform resting with healing.
 *
 * @param restTime      Resting time.
 * @offset 0x4B1BDB
 */
void restAndHeal(Duration restTime);

/**
 * Passes a trip on foot. The party rests and heals on the way and eats a ration a day. A party that runs out of food
 * before the trip ends arrives weak.
 *
 * @param days                          Length of the trip.
 */
void travelOnFoot(int days);

/**
 * @offset 0x444D80
 */
int getTravelTime();
