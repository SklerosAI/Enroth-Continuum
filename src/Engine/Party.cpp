#include "Engine/Party.h"

#include <cstdlib>
#include <climits>
#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/MM6/MM6ArtifactCollection.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/MM8/MM8Seer.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8ServiceRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/MM6/MM6DroppedItem.h"
#include "Engine/MM6/MM6Portraits.h"
#include "Engine/MM6/MM6RawCursorShopProcessOwner.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/AssetsManager.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIRest.h"

#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

#include "Core/Time/Time.h"

#include "Library/Logger/Logger.h"

#include "Utility/Segment.h"
#include "Utility/Exception.h"

#include "Utility/AcceptanceRed.h"

using Io::Mouse;

Party *pParty = nullptr;

ActionQueue *pPartyActionQueue = new ActionQueue;

static constexpr QuestBit QBIT_MM6_LETTER_FOR_POTBELLO = static_cast<QuestBit>(81); // The first quest note, Andover Potbello clears it.
static constexpr QuestBit QBIT_MM6_LETTER_QUEST_OPEN = static_cast<QuestBit>(181); // Hidden, Wilbur Humphrey clears it with bits 81 and 82.

//----- (0044A56A) --------------------------------------------------------
int Party::CountHirelings() {  // non hired followers
    cNonHireFollowers = 0;
    if (pCharacters.gameTitle() == GameTitle::MM8)
        return 0;

    for (unsigned int i = 0; i < pNPCStats->uNumNewNPCs; ++i) {
        NPCData *npc = &pNPCStats->pNPCData[i];
        if (npc->Hired() && npc->name != pHirelings[0].name && npc->name != pHirelings[1].name)
            ++cNonHireFollowers;
    }

    return cNonHireFollowers;
}

// inlined
//----- (mm6c::004858D0) --------------------------------------------------
void Party::Zero() {
    zero(true);
}

Segment<int> Party::autonoteIndices() const {
    return pCharacters.gameTitle() == GameTitle::MM8 ? mm8AutonoteBits.indices() : _autonoteBits.indices();
}

bool Party::hasAutonote(int note) const {
    return pCharacters.gameTitle() == GameTitle::MM8 ? mm8AutonoteBits.test(note) : _autonoteBits.test(note);
}

void Party::setAutonote(int note, bool value) {
    if (pCharacters.gameTitle() == GameTitle::MM8) {
        mm8AutonoteBits.set(note, value);
    } else {
        _autonoteBits.set(note, value);
    }
}

void Party::generateMM8GuildStock(HouseId house) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || pCharacters.gameTitle() != GameTitle::MM8)
        throw Exception("MM8 guild stock requires an MM8 engine and party");
    const int spellCount = mm8::serviceRules().guildSpellCounts.at(std::to_underlying(house));
    if (spellCount <= 0)
        throw Exception("MM8 house {} sells no spells", std::to_underlying(house));

    auto &stock = mm8SpellBooksInGuilds.at(std::to_underlying(house) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD));
    auto staged = stock;
    const auto inventory = mm8::liveInventoryContext();
    // Validate every retained seed before consuming RNG or publishing a partially refreshed bank.
    for (auto &group : staged) {
        for (Item &item : group) {
            if (item.mm8RawRecord)
                captureMM8WorldItem(item, inventory);
            else
                captureMM8DefaultNullItem(item); // Explicit fresh owner only, never an unbacked positive fallback.
            item.Reset();
        }
    }
    for (size_t group = 0; group < staged.size(); ++group) {
        for (Item &item : staged[group]) {
            // Groups9..11 are native physical groups, not additional MagicSchool values.
            const ItemId id = static_cast<ItemId>(400 + 11 * group + grng->random(spellCount));
            mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
        }
    }
    stock = std::move(staged);
}

void Party::zero(bool resetMouseCursor) {
    if (this == pParty)
        clearMM8SessionBacking();
    const bool mm8 = (engine ? engine->gameTitle() : pCharacters.gameTitle()) == GameTitle::MM8;
    if (mm8 && this == pParty)
        resetMM8DateSchedule();
    Item freshNativeNull;
    if (mm8)
        freshNativeNull.mm8RawRecord.emplace();
    height = engine ? engine->config->gameplay.PartyHeight.value() : 192;
    eyeLevel = engine ? engine->config->gameplay.PartyEyeLevel.value() : 160;
    mm8DefaultHeight = height;
    mm8DefaultEyeLevel = eyeLevel;
    radius = 37;
    _yawGranularity = 25;
    walkSpeed = engine ? engine->config->gameplay.PartyWalkSpeed.value() : 384;
    _yawRotationSpeed = 90;
    jump_strength = 5;
    playing_time = Time(0, 0, 0);
    last_regenerated = Time(0, 0, 0);
    PartyTimes.bountyHuntNextGenTime.fill(Time());
    PartyTimes.CounterEventValues.fill(Time());
    PartyTimes.HistoryEventTimes.fill(Time());
    PartyTimes.shopNextRefreshTime.fill(Time());
    PartyTimes.guildNextRefreshTime.fill(Time());
    mm8GuildNextRefreshTime.fill(Time());
    PartyTimes.shopBanTimes.fill(Time());
    PartyTimes._s_times.fill(Time());
    pos = Vec3f();
    velocity = Vec3f();
    _viewYaw = 0;
    _viewPitch = 0;
    sPartySavedFlightZ = 0;
    floor_face_id = -1;
    currentWalkingSound = SOUND_Invalid;
    _6FC_water_lava_timer = Time();
    uFallStartZ = 0;
    bFlying = 0;
    mm8CarriedSpriteIndex = 0;
    hirelingScrollPosition = 0;
    cNonHireFollowers = 0;
    uCurrentYear = 0;
    uCurrentMonth = 0;
    uCurrentMonthWeek = 0;
    uCurrentDayOfMonth = 0;
    uCurrentHour = 0;
    uCurrentMinute = 0;
    uCurrentTimeSecond = 0;
    uNumFoodRations = 0;
    uNumGold = 0;
    uNumGoldInBank = 0;
    uNumDeaths = 0;
    uNumPrisonTerms = 0;
    uNumBountiesCollected = 0;
    mm6Reputation = 0;
    mm6ArcomageWins = 0;
    magisterRingClaimed = false;
    mm6TavernDrinks.fill(false);
    mm6TavernTips.fill(0);
    mm6Bribes = 0;
    mm6LastTown = MAP_INVALID;
    monster_id_for_hunting.fill(MONSTER_INVALID);
    monster_for_hunting_killed.fill(false);
    mm8BountyBoards.fill({});
    mm8Fortune = {};
    mm8ArtifactCollection = {};
    mm8ArtifactRecovery = {};
    mm8Storage.clear();
    mm8StorageRevision = 0;
    days_played_without_rest = 1;
    _questBits.reset();
    pArcomageWins.fill(0);
    mm8ArcomageWins.fill(false);
    arenaState = ARENA_STATE_INITIAL;
    arenaLevel = ARENA_LEVEL_INVALID;
    uNumArenaWins.fill(0);
    isArtifactGenerated.fill(false);
    mm8GeneratedArtifacts.fill(false);
    isArtifactCollected.fill(false);
    artifactCollectionInitialized = false;
    artifactCollectionVersion = 0;
    architectRingClaimed = false;
    warlordRingClaimed = false;
    _autonoteBits.reset();
    mm8AutonoteBits.reset();
    uNumArcomageWins = 0;
    uNumArcomageLoses = 0;
    bTurnBasedModeOn = false;
    uFlags2 = 0;
    alignment = PartyAlignment_Neutral;
    for (SpellBuff &buff : pPartyBuffs) {
        if (mm8)
            buff = SpellBuff(); // Native full Party memset does not release old overlay references.
        else
            buff.Reset();
    }
    // Constructing a detached Party must not reset the live mouse cursor.
    // Explicit Zero()/Reset() preserve the existing live cursor reset.
    // MM8's full reset clears the native suffix, unlike an ordinary item Reset that retains MAX/padding.
    if (mm8)
        pPickedItem = freshNativeNull;
    if (resetMouseCursor && mouse)
        takeHoldingItem();
    else if (!mm8)
        pPickedItem.Reset();
    uFlags = 0;

    for (HouseId i : standartItemsInShops.indices())
        for (int j = 0; j < 12; ++j)
            if (mm8)
                standartItemsInShops[i][j] = freshNativeNull;
            else
                standartItemsInShops[i][j].Reset();

    for (HouseId i : specialItemsInShops.indices())
        for (int j = 0; j < 12; ++j)
            if (mm8)
                specialItemsInShops[i][j] = freshNativeNull;
            else
                specialItemsInShops[i][j].Reset();

    for (HouseId i : spellBooksInGuilds.indices())
        for (int j = 0; j < 12; ++j)
            if (mm8)
                spellBooksInGuilds[i][j] = freshNativeNull;
            else
                spellBooksInGuilds[i][j].Reset();

    mm8SpellBooksInGuilds.assign(std::to_underlying(HOUSE_172) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD) + 1, {});
    if (mm8)
        for (auto &guild : mm8SpellBooksInGuilds)
            for (auto &group : guild)
                group.fill(freshNativeNull);

    pHireling1Name.clear();
    pHireling2Name.clear();
    armageddon_timer = 0_ticks;
    armageddonDamage = 0;
    pTurnBasedCharacterRecoveryTimes.fill(0_ticks);
    InTheShopFlags.fill(0);
    uFine = 0;
    TorchLightLastIntensity = 0.0f;

    _roundingDt = 0_ticks;
    _ranSinceRecovery = false;

    // Characters
    pCharacters.configureForTitle(engine ? engine->gameTitle() : pCharacters.gameTitle());
    const MM8CharacterRecord emptyNativeCharacter;
    const MM8InventoryContext emptyNativeInventory({});
    for (Character &player : pCharacters.roster()) {
        if (mm8) {
            for (SpellBuff &buff : player.pCharacterBuffs)
                buff = SpellBuff();
            for (SpellBuff &buff : player.mm8CharacterBuffs)
                buff = SpellBuff();
        }
        player.Zero();
        if (mm8)
            applyMM8Inventory(emptyNativeCharacter, emptyNativeInventory, &player.inventory);
        else if (engine && engine->gameTitle() == GameTitle::MM6)
            player.inventory = CharacterInventory::forMM6();
    }

    // hirelings
    pHirelings.fill(NPCData());
    pHirelingsSacrifice.fill(NPCSacrificeStatus());

    playerAlreadyPicked.fill(false);
}

// inlined
//----- (mm6c::0045BE90) --------------------------------------------------
void ActionQueue::Reset() { uNumActions = 0; }

//----- (004760C1) --------------------------------------------------------
void ActionQueue::Add(PartyAction action) {
    if (uNumActions < 30) pActions[uNumActions++] = action;
}

bool Party::checkPartyPerceptionAgainstCurrentMap() {
    int maxPerception = 0;
    for (Character &player : this->pCharacters) {
        if (player.CanAct()) {
            int playerPerception = player.GetPerception();
            if (playerPerception > maxPerception)
                maxPerception = playerPerception;
        }
    }
    return maxPerception >= 2 * pMapTable->pInfos[engine->_currentLoadedMapId].perceptionDifficulty;
}

int Party::canActCount() const {
    int result = 0;
    for (const Character &character : pCharacters)
        result += character.CanAct();
    return result;
}

void Party::setHoldingItem(const Item &item, Pointi offset) {
    assert(offset.x <= 9 && offset.y <= 9); // max item size grid offset is 9 see itemOffset in ItemGrid.cpp

    placeHeldItemInInventoryOrDrop();
    pPickedItem = item;
    recordArtifactAcquisition(item);
    if (this == pParty && engine && engine->gameTitle() == GameTitle::MM6)
        mm6::syncRawHeldCursorSet(&mm6::rawHeldCursorState(GameTitle::MM6), pPickedItem, GameTitle::MM6);
    mouse->SetCursorBitmapFromItemID(pPickedItem.itemId);
    mouse->pickedItemOffset = offset;
}

Item Party::takeHoldingItem() {
    Item result = pPickedItem;

    pPickedItem.Reset();
    if (this == pParty && engine && engine->gameTitle() == GameTitle::MM6)
        mm6::syncRawHeldCursorClear(&mm6::rawHeldCursorState(GameTitle::MM6), GameTitle::MM6);
    mouse->SetCursorImage("MICON1");
    mouse->pickedItemOffset = {};
    return result;
}

void Party::setActiveToFirstCanAct() {  // added to fix some nzi problems entering shops
    for (int i = 0; i < this->pCharacters.size(); ++i) {
        if (this->pCharacters[i].CanAct()) {
            _activeCharacterIndex = i;
            return;
        }
    }

    assert(false);  // should not get here
}

//----- (0049370F) --------------------------------------------------------
void Party::switchToNextActiveCharacter() {
    // avoid switching away from char that can act
    if (hasActiveCharacter() && this->pCharacters[_activeCharacterIndex].CanAct() &&
        this->pCharacters[_activeCharacterIndex].timeToRecovery <= 0_ticks)
        return;

    if (pParty->bTurnBasedModeOn) {
        // The queue is not re-sorted until the turn ticks, so its head can be a character that just went down.
        if (pTurnEngine->turn_stage != TE_ATTACK || pTurnEngine->pQueue[0].uPackedID.type() != OBJECT_Character ||
            !pCharacters[pTurnEngine->pQueue[0].uPackedID.id()].CanAct()) {
            _activeCharacterIndex = -1;
        } else {
            _activeCharacterIndex = pTurnEngine->pQueue[0].uPackedID.id();
        }
        return;
    }

    if (std::all_of(playerAlreadyPicked.begin(), playerAlreadyPicked.begin() + pCharacters.size(),
                    [](bool picked) { return picked; }))
        playerAlreadyPicked.fill(false);

    for (int i = 0; i < this->pCharacters.size(); i++) {
        if (!this->pCharacters[i].CanAct() ||
            this->pCharacters[i].timeToRecovery > 0_ticks) {
            playerAlreadyPicked[i] = true;
        } else if (!playerAlreadyPicked[i]) {
            playerAlreadyPicked[i] = true;
            if (i > 0) { // TODO(_) check if this condition really should be here. it is
                // equal to the original source but still seems kind of weird
                _activeCharacterIndex = i;
                return;
            }
            break;
        }
    }

    int selectedChar = -1;
    int highestSpeed = 0;
    for (int i = 0; i < this->pCharacters.size(); i++) {
        if (this->pCharacters[i].CanAct() && !this->pCharacters[i].timeToRecovery) {
            if (selectedChar == -1 || this->pCharacters[i]._statBonuses[ATTRIBUTE_SPEED] > highestSpeed) {
                highestSpeed = this->pCharacters[i]._statBonuses[ATTRIBUTE_SPEED];
                selectedChar = i;
            }
        }
    }
    _activeCharacterIndex = selectedChar;
    return;
}

bool Party::hasItem(ItemId uItemID) {
    for (Character &player : this->pCharacters)
        if (player.inventory.find(uItemID))
            return true;
    return false;
}

//----- (00492AD5) --------------------------------------------------------
void Party::SetFood(int amount) {
    if (amount > 65535) {
        amount = 65535;
    } else if (amount < 0) {
        amount = 0;
    }

    uNumFoodRations = amount;

    // pAudioPlayer->PlaySound(SOUND_eat, 0, 0, -1, 0, 0);
}

//----- (00492B03) --------------------------------------------------------
void Party::TakeFood(int amount) {
    SetFood(GetFood() - amount);
}

//----- (00492B42) --------------------------------------------------------
void Party::GiveFood(int amount) {
    SetFood(GetFood() + amount);
}

int Party::GetFood() const {
    if (engine->config->debug.InfiniteFood.value()) {
        return 99999;
    }

    return uNumFoodRations;
}

int64_t Party::GetGold() const {
    if (engine->config->debug.InfiniteGold.value())
        return 99999;
    return pCharacters.gameTitle() == GameTitle::MM8 ? mm8::currencyBalance(uNumGold) : uNumGold;
}

//----- (00492B70) --------------------------------------------------------
void Party::SetGold(int64_t amount, bool silent) {
    const int32_t word = mm8::currencyStorage(mm8::currencyWord(amount));
    uNumGold = pCharacters.gameTitle() == GameTitle::MM8 ? word : std::max(0, word);
    if (!silent)
        pAudioPlayer->playUISound(INTERFACE_SOUND_GOLD);
}

void Party::AddGold(int64_t amount) {
    if (pCharacters.gameTitle() == GameTitle::MM8)
        SetGold(mm8::addCurrency(mm8::currencyBits(uNumGold), mm8::currencyWord(amount)));
    else
        SetGold(mm8::currencyStorage(mm8::currencyWord(GetGold()) + mm8::currencyWord(amount)));
}

//----- (00492BB6) --------------------------------------------------------
void Party::TakeGold(int64_t amount, bool silent) {
    if (pCharacters.gameTitle() == GameTitle::MM8)
        SetGold(mm8::takeCurrency(mm8::currencyBits(uNumGold), mm8::currencyWord(amount)), silent);
    else
        SetGold(mm8::currencyStorage(mm8::currencyWord(GetGold()) - mm8::currencyWord(amount)), silent);
}

int64_t Party::GetBankGold() const {
    return pCharacters.gameTitle() == GameTitle::MM8 ? mm8::currencyBalance(uNumGoldInBank) : uNumGoldInBank;
}

void Party::SetBankGold(int64_t amount) {
    const int32_t word = mm8::currencyStorage(mm8::currencyWord(amount));
    uNumGoldInBank = pCharacters.gameTitle() == GameTitle::MM8 ? word : std::max(0, word);
}

void Party::AddBankGold(int64_t amount) {
    if (pCharacters.gameTitle() == GameTitle::MM8)
        SetBankGold(mm8::addCurrency(mm8::currencyBits(uNumGoldInBank), mm8::currencyWord(amount)));
    else
        SetBankGold(mm8::currencyStorage(mm8::currencyWord(GetBankGold()) + mm8::currencyWord(amount)));
}

void Party::TakeBankGold(int64_t amount) {
    if (pCharacters.gameTitle() == GameTitle::MM8)
        SetBankGold(mm8::takeCurrency(mm8::currencyBits(uNumGoldInBank), mm8::currencyWord(amount)));
    else
        SetBankGold(mm8::currencyStorage(mm8::currencyWord(GetBankGold()) - mm8::currencyWord(amount)));
}

int Party::GetFine() const {
    return uFine;
}

void Party::SetFine(int amount) {
    if (amount < 0)
        amount = 0;

    uFine = amount;
}

void Party::AddFine(int amount) {
    SetFine(GetFine() + amount);
}

void Party::TakeFine(int amount) {
    SetFine(GetFine() - amount);
}

//----- (0049135E) --------------------------------------------------------
unsigned int Party::fame() {
    if (pCharacters.gameTitle() == GameTitle::MM8) // MM8-Rel.exe 0x49206F counts only the first party slot's experience.
        return static_cast<unsigned int>(std::min<uint64_t>(pCharacters[0].experience / 250, UINT_MAX));

    uint64_t total_exp = 0;
    for (Character &player : this->pCharacters) {
        total_exp += player.experience;
    }
    return std::min(
        (unsigned int)(total_exp / 1000),
        UINT_MAX);  // min wasn't present, but could be incorrect without it
}

static void setProvisionalMM6Portraits(PartyCharacters &characters) {
    // The original Quick Start fixture is still under investigation. These
    // creation defaults only keep every face and voice in the verified MM6 range.
    constexpr std::array<int, 4> faces = {0, 1, mm6::kMasculineFaceCount, mm6::kMasculineFaceCount + 1};
    for (std::size_t i = 0; i < characters.size(); ++i) {
        Character &character = characters[i];
        character.uCurrentFace = faces[i];
        character.uPrevFace = faces[i];
        character.uVoiceID = faces[i];
        character.uPrevVoiceID = faces[i];
        character.uSex = character.GetSexByVoice();
    }
}

/**
 * @param character                     A roster character.
 * @param item                          An item for it.
 * @return                              Whether the item went into its slot, as MM8-Rel.exe's `0x492D41` puts it there.
 */
static bool equipMM8RosterItem(Character &character, const Item &item) {
    const ItemType type = pItemTable->items[item.itemId].type;
    const std::optional<ItemSlot> slot = mm8::equipSlot(type);
    if (!slot || !character.CanEquip_RaceAndAlignmentCheck(item.itemId))
        return false;
    if (*slot != ITEM_SLOT_RING1)
        return !!character.inventory.tryEquip(*slot, item);
    for (ItemSlot ring : Segment(ITEM_SLOT_RING1, ITEM_SLOT_RING6))
        if (character.inventory.tryEquip(ring, item))
            return true;
    return false;
}

/**
 * Fills a roster character from its `roster.txt` record, as MM8-Rel.exe's roster loader `0x49680A` does at new game.
 *
 * @param character                     The roster character.
 * @param record                        Its record.
 */
static void loadMM8RosterCharacter(Character &character, const mm8::RosterCharacter &record) {
    character.name = record.name;
    character.mm8Biography = record.biography;
    character.mm8RosterReceiptBit = record.questBit;
    character.classType = record.classType;
    character.uBirthYear = record.birthYear;
    character.uCurrentFace = character.uPrevFace = record.picture;
    character.uVoiceID = character.uPrevVoiceID = record.voice;
    character.SetSexByVoice();
    character.experience = record.experience;
    character.uLevel = record.level;
    for (Attribute stat : allStatAttributes())
        character._stats[stat] = record.stats[stat];
    character.sResFireBase = record.resistances[ATTRIBUTE_RESIST_FIRE];
    character.sResAirBase = record.resistances[ATTRIBUTE_RESIST_AIR];
    character.sResWaterBase = record.resistances[ATTRIBUTE_RESIST_WATER];
    character.sResEarthBase = record.resistances[ATTRIBUTE_RESIST_EARTH];
    character.sResMindBase = record.resistances[ATTRIBUTE_RESIST_MIND];
    character.sResBodyBase = record.resistances[ATTRIBUTE_RESIST_BODY];
    character.uSkillPoints = record.skillPoints;
    for (Skill skill : record.skills.indices())
        if (record.skills[skill])
            character.setSkillValue(skill, record.skills[skill]);
    for (int nativeSpell : mm8::rosterSpells(record))
        if (std::optional<SpellId> spell = mm8::engineSpell(nativeSpell))
            character.setSpellKnown(*spell);
    if (std::optional<int> school = mm8::rosterSpellbookSchool(record)) {
        character.mm8SpellbookPage = *school;
        if (*school <= std::to_underlying(MAGIC_SCHOOL_LAST))
            character.lastOpenedSpellbookPage = static_cast<MagicSchool>(*school);
    }

    for (const mm8::RosterItem &rosterItem : record.items) {
        const ItemId itemId = static_cast<ItemId>(rosterItem.item);
        const ItemData &desc = pItemTable->items[itemId];
        // MM8-Rel.exe rolls the enchantment as a random item of the equip type plus one, 22 for a type it doesn't know.
        const RandomItemType kind = desc.type == ITEM_TYPE_MISC ? RANDOM_ITEM_MICS : static_cast<RandomItemType>(std::to_underlying(desc.type) + 1);
        Item item;
        // Native 0x496BF6 requests enchantment mode before rebinding each authored roster item.
        pItemTable->generateMM8ItemWithForcedEnchantment(rosterItem.treasureLevel, kind, &item);
        mm8::rebindGeneratedItem(&item, itemId, std::to_underlying(ITEM_IDENTIFIED));
        const bool skilled = desc.skill == SKILL_MISC || desc.skill == SKILL_CLUB || character.getSkillValue(desc.skill);
        if (!skilled || !equipMM8RosterItem(character, item)) {
            // Native existing-value grid insertion calls InitSpecial; direct equipment insertion does not.
            mm8::initializeSpecialItem(&item);
            character.inventory.tryAdd(item);
        }
    }
}

void Party::createDefaultParty() {
    if (engine->gameTitle() == GameTitle::MM8) {
        Character &hero = pCharacters.rosterAt(0);
        hero.mm8RosterReceiptBit = 400;
        hero.uLevel = 1;
        hero.uCurrentFace = hero.uPrevFace = 1;
        hero.uVoiceID = hero.uPrevVoiceID = 1;
        hero.ChangeClass(CLASS_MM8_KNIGHT);
        hero.SetSexByVoice();
        constexpr std::array<int, 7> nativeDefaults = {18, 9, 9, 15, 15, 15, 11};
        for (Attribute stat : allStatAttributes())
            hero._stats[stat] = nativeDefaults[std::to_underlying(stat)];
        hero.setSkillValue(SKILL_BOW, CombinedSkillValue::novice());
        hero.setSkillValue(SKILL_REPAIR, CombinedSkillValue::novice());
        hero.health = hero.GetMaxHealth();
        hero.mana = hero.GetMaxMana();
        return;
    }
    pHireling1Name.clear();
    pHireling2Name.clear();
    this->hirelingScrollPosition = 0;
    pHirelings.fill(NPCData());
    pHirelingsSacrifice.fill(NPCSacrificeStatus());

    this->pCharacters[0].name = localization->str(LSTR_NAME_ZOLTAN);
    this->pCharacters[0].uPrevFace = 17;
    this->pCharacters[0].uCurrentFace = 17;
    this->pCharacters[0].uPrevVoiceID = 17;
    this->pCharacters[0].uVoiceID = 17;
    this->pCharacters[0]._stats[ATTRIBUTE_MIGHT] = 30;
    this->pCharacters[0]._stats[ATTRIBUTE_INTELLIGENCE] = 5;
    this->pCharacters[0]._stats[ATTRIBUTE_PERSONALITY] = 5;
    this->pCharacters[0]._stats[ATTRIBUTE_ENDURANCE] = 13;
    this->pCharacters[0]._stats[ATTRIBUTE_ACCURACY] = 13;
    this->pCharacters[0]._stats[ATTRIBUTE_SPEED] = 14;
    this->pCharacters[0]._stats[ATTRIBUTE_LUCK] = 7;
    this->pCharacters[0].pActiveSkills[SKILL_LEATHER] = CombinedSkillValue::novice();
    this->pCharacters[0].pActiveSkills[SKILL_ARMSMASTER] = CombinedSkillValue::novice();
    this->pCharacters[0].pActiveSkills[SKILL_BOW] = CombinedSkillValue::novice();
    this->pCharacters[0].pActiveSkills[SKILL_SWORD] = CombinedSkillValue::novice();

    this->pCharacters[1].name = localization->str(LSTR_NAME_RODERICK);
    this->pCharacters[1].uPrevFace = 3;
    this->pCharacters[1].uCurrentFace = 3;
    this->pCharacters[1].uPrevVoiceID = 3;
    this->pCharacters[1].uVoiceID = 3;
    this->pCharacters[1]._stats[ATTRIBUTE_MIGHT] = 13;
    this->pCharacters[1]._stats[ATTRIBUTE_INTELLIGENCE] = 9;
    this->pCharacters[1]._stats[ATTRIBUTE_PERSONALITY] = 9;
    this->pCharacters[1]._stats[ATTRIBUTE_ENDURANCE] = 13;
    this->pCharacters[1]._stats[ATTRIBUTE_ACCURACY] = 13;
    this->pCharacters[1]._stats[ATTRIBUTE_SPEED] = 13;
    this->pCharacters[1]._stats[ATTRIBUTE_LUCK] = 13;
    this->pCharacters[1].pActiveSkills[SKILL_LEATHER] = CombinedSkillValue::novice();
    this->pCharacters[1].pActiveSkills[SKILL_STEALING] = CombinedSkillValue::novice();
    this->pCharacters[1].pActiveSkills[SKILL_DAGGER] = CombinedSkillValue::novice();
    this->pCharacters[1].pActiveSkills[SKILL_TRAP_DISARM] = CombinedSkillValue::novice();

    this->pCharacters[2].name = localization->str(LSTR_NAME_SERENA);
    this->pCharacters[2].uPrevFace = 14;
    this->pCharacters[2].uCurrentFace = 14;
    this->pCharacters[2].uPrevVoiceID = 14;
    this->pCharacters[2].uVoiceID = 14;
    this->pCharacters[2]._stats[ATTRIBUTE_MIGHT] = 12;
    this->pCharacters[2]._stats[ATTRIBUTE_INTELLIGENCE] = 9;
    this->pCharacters[2]._stats[ATTRIBUTE_PERSONALITY] = 20;
    this->pCharacters[2]._stats[ATTRIBUTE_ENDURANCE] = 22;
    this->pCharacters[2]._stats[ATTRIBUTE_ACCURACY] = 7;
    this->pCharacters[2]._stats[ATTRIBUTE_SPEED] = 13;
    this->pCharacters[2]._stats[ATTRIBUTE_LUCK] = 7;
    this->pCharacters[2].pActiveSkills[SKILL_ALCHEMY] = CombinedSkillValue::novice();
    this->pCharacters[2].pActiveSkills[SKILL_LEATHER] = CombinedSkillValue::novice();
    this->pCharacters[2].pActiveSkills[SKILL_BODY] = CombinedSkillValue::novice();
    this->pCharacters[2].pActiveSkills[SKILL_MACE] = CombinedSkillValue::novice();

    this->pCharacters[3].name = localization->str(LSTR_NAME_ALEXIS);
    this->pCharacters[3].uPrevFace = 10;
    this->pCharacters[3].uCurrentFace = 10;
    this->pCharacters[3].uPrevVoiceID = 10;
    this->pCharacters[3].uVoiceID = 10;
    this->pCharacters[3]._stats[ATTRIBUTE_MIGHT] = 5;
    this->pCharacters[3]._stats[ATTRIBUTE_INTELLIGENCE] = 30;
    this->pCharacters[3]._stats[ATTRIBUTE_PERSONALITY] = 9;
    this->pCharacters[3]._stats[ATTRIBUTE_ENDURANCE] = 13;
    this->pCharacters[3]._stats[ATTRIBUTE_ACCURACY] = 13;
    this->pCharacters[3]._stats[ATTRIBUTE_SPEED] = 13;
    this->pCharacters[3]._stats[ATTRIBUTE_LUCK] = 7;
    this->pCharacters[3].pActiveSkills[SKILL_LEATHER] = CombinedSkillValue::novice();
    this->pCharacters[3].pActiveSkills[SKILL_AIR] = CombinedSkillValue::novice();
    this->pCharacters[3].pActiveSkills[SKILL_FIRE] = CombinedSkillValue::novice();
    this->pCharacters[3].pActiveSkills[SKILL_STAFF] = CombinedSkillValue::novice();

    if (engine->gameTitle() == GameTitle::MM6)
        setProvisionalMM6Portraits(pCharacters);

    if (engine->gameTitle() == GameTitle::MM6) {
        // Quick Start composition is provisional until its original fixture is recovered.
        constexpr std::array<int, 4> classes = {0, 3, 6, 15};
        for (std::size_t i = 0; i < pCharacters.size(); ++i)
            pCharacters[i].ChangeClass(static_cast<Class>(classes[i]));
    }

    for (Character &pCharacter : pCharacters) {
        if (pCharacter.classType == CLASS_KNIGHT)
            pCharacter.sResMagicBase = 10;

        pCharacter.lastOpenedSpellbookPage = MAGIC_SCHOOL_FIRE;
        for (MagicSchool page : allMagicSchools()) {
            if (pCharacter.pActiveSkills[skillForMagicSchool(page)]) {
                pCharacter.lastOpenedSpellbookPage = page;
                break;
            }
        }

        pCharacter.portraitTimePassed = 0_ticks;
        pCharacter.health = pCharacter.GetMaxHealth();
        pCharacter.mana = pCharacter.GetMaxMana();
    }
}

//----- (004917CE) --------------------------------------------------------
void Party::Reset() {
    std::vector<Character> customBodies;
    std::vector<MM8ForkCharacterBinding> customBindings;
    std::vector<uint8_t> customPaid;
    if (engine->gameTitle() == GameTitle::MM8) {
        mm8::validateLiveRecruitNewGame(); // Validate content before Zero invalidates an existing campaign receipt.
        if (this == pParty) {
            const auto &resources = engine->_mm8SessionResources->view();
            if (resources.customRecruits) {
                const MM8ExtendedCharacterContext context{resources.portraits, resources.inventory, resources.presentation, resources.beacons};
                for (const auto &instance : resources.customRecruits->instances()) {
                    const MM8ForkCharacterBinding binding{instance.instanceId, instance.definitionId, instance.definitionVersion, 50 + customBodies.size()};
                    auto candidate = mm8::makeCustomRecruitAtYear(*resources.customRecruits, binding, context, 1172);
                    customBodies.push_back(std::move(*candidate.character));
                    customBindings.push_back(binding);
                    customPaid.push_back(false);
                }
            }
        }
    }
    Zero();

    eyeLevel = engine->config->gameplay.PartyEyeLevel.value();
    uNumGold = engine->config->gameplay.NewGameGold.value();
    uNumFoodRations = engine->config->gameplay.NewGameFood.value();

    alignment = PartyAlignment::PartyAlignment_Neutral;
    SetUserInterface(alignment);

    playing_time = gameStartingTime;
    last_regenerated = gameStartingTime;
    uCurrentHour = 9;

    bTurnBasedModeOn = false;

    _activeCharacterIndex = 0;

    if (engine->gameTitle() == GameTitle::MM8) {
        const std::vector<mm8::RosterCharacter> roster = mm8::parseRoster(engine->resources()->eventsData("roster.txt"));
        for (int i = 1; i < mm8::kRosterSize; i++) // Record 0 is the protagonist, whom creation sets up.
            loadMM8RosterCharacter(pCharacters.rosterAt(i), roster[i]);

        Character &hero = pCharacters.rosterAt(0);
        hero.mm8RosterReceiptBit = roster[0].questBit;
        hero.uLevel = 1;
        hero.uCurrentFace = hero.uPrevFace = 1;
        hero.uVoiceID = hero.uPrevVoiceID = 1;
        hero.ChangeClass(CLASS_MM8_KNIGHT);
        hero.SetSexByVoice();
    } else {
        pCharacters[0].ChangeClass(CLASS_KNIGHT);
        pCharacters[0].uCurrentFace = 17;
        pCharacters[0].uPrevVoiceID = 17;
        pCharacters[0].uVoiceID = 17;
        pCharacters[0].SetInitialStats();
        // MM6 assigns its own valid face/voice IDs below before deriving sex.
        if (engine->gameTitle() != GameTitle::MM6)
            pCharacters[0].uSex = pCharacters[0].GetSexByVoice();
        pCharacters[0].name = localization->str(LSTR_NAME_ZOLTAN);

        pCharacters[1].ChangeClass(engine->gameTitle() == GameTitle::MM6 ? static_cast<Class>(3) : CLASS_THIEF);
        pCharacters[1].uCurrentFace = 3;
        pCharacters[1].uPrevVoiceID = 3;
        pCharacters[1].uVoiceID = 3;
        pCharacters[1].SetInitialStats();
        if (engine->gameTitle() != GameTitle::MM6)
            pCharacters[1].uSex = pCharacters[1].GetSexByVoice();
        pCharacters[1].name = localization->str(LSTR_NAME_RODERICK);

        pCharacters[2].ChangeClass(engine->gameTitle() == GameTitle::MM6 ? static_cast<Class>(6) : CLASS_CLERIC);
        pCharacters[2].uCurrentFace = 14;
        pCharacters[2].uPrevVoiceID = 14;
        pCharacters[2].uVoiceID = 14;
        pCharacters[2].SetInitialStats();
        if (engine->gameTitle() != GameTitle::MM6)
            pCharacters[2].uSex = pCharacters[2].GetSexByVoice();
        pCharacters[2].name = localization->str(LSTR_NAME_SERENA);

        pCharacters[3].ChangeClass(engine->gameTitle() == GameTitle::MM6 ? static_cast<Class>(15) : CLASS_SORCERER);
        pCharacters[3].uCurrentFace = 10;
        pCharacters[3].uPrevVoiceID = 10;
        pCharacters[3].uVoiceID = 10;
        pCharacters[3].SetInitialStats();
        if (engine->gameTitle() != GameTitle::MM6)
            pCharacters[3].uSex = pCharacters[3].GetSexByVoice();
        pCharacters[3].name = localization->str(LSTR_NAME_ALEXIS);

        if (engine->gameTitle() == GameTitle::MM6)
            setProvisionalMM6Portraits(pCharacters);
    }

    for (Character &player : this->pCharacters) {
        player.timeToRecovery = 0_ticks;
        player.conditions.resetAll();

        for (SpellBuff &buff : player.pCharacterBuffs) {
            buff.Reset();
        }
        for (SpellBuff &buff : player.mm8CharacterBuffs) {
            buff.Reset();
        }

        player.portrait = PORTRAIT_NORMAL;
        player.portraitTimePassed = 0_ticks;
        player.portraitTimeLength = Duration::randomRealtimeSeconds(vrng, 1, 3);
    }

    for (SpellBuff &buff : this->pPartyBuffs) {
        buff.Reset();
    }

    current_character_screen_window = WINDOW_CHARACTER_STATS;  // default character ui - stats
    uFlags = 0;
    _autonoteBits.reset();
    mm8AutonoteBits.reset();

    _questBits.reset();
    if (engine->gameTitle() == GameTitle::MM8) {
        _questBits.set(static_cast<QuestBit>(85)); // MM8-Rel.exe 0x492461..0x49246C.
    } else if (engine->gameTitle() == GameTitle::MM6) { // The party reset in MM6.exe sets these two.
        _questBits.set(QBIT_MM6_LETTER_FOR_POTBELLO);
        _questBits.set(QBIT_MM6_LETTER_QUEST_OPEN);
    } else if (engine->gameTitle() == GameTitle::MM7) { // MM6/MM8 use their own quest-bit meanings.
        _questBits.set(QBIT_EMERALD_ISLAND_RED_POTION_ACTIVE);
        _questBits.set(QBIT_EMERALD_ISLAND_SEASHELL_ACTIVE);
        _questBits.set(QBIT_EMERALD_ISLAND_LONGBOW_ACTIVE);
        _questBits.set(QBIT_EMERALD_ISLAND_FLOOR_TILE_ACTIVE);
        _questBits.set(QBIT_EMERALD_ISLAND_LUTE_ACTIVE);
        _questBits.set(QBIT_EMERALD_ISLAND_HAT_ACTIVE);
    }

    isArtifactGenerated.fill(false);
    mm8GeneratedArtifacts.fill(false);
    if (!acceptanceRed("native-reserve")) {
        if (engine->gameTitle() == GameTitle::MM8) {
            for (int id : mm8::nativeReservedArtifacts)
                mm8GeneratedArtifacts[id - 500] = true;
        }
    }
    isArtifactCollected.fill(false);
    artifactCollectionInitialized = false;
    artifactCollectionVersion = 0;
    architectRingClaimed = false;
    mm6ArcomageWins = 0;
    magisterRingClaimed = false;

    PartyTimes.shopBanTimes.fill(Time());

    pPickedItem.itemId = ITEM_NULL;
    if (this == pParty && engine->gameTitle() == GameTitle::MM8) {
        std::optional<PartyCharacters> additional;
        if (!customBodies.empty())
            additional = pCharacters.withMM8AdditionalCharacters(customBodies, customBindings, customPaid);
        // Mint native provenance at the exact original reset boundary. All additional bodies have already validated.
        beginMM8NewSessionBacking(*this);
        if (additional)
            pCharacters = std::move(*additional);
        mm8::adoptEnhancedMinotaurs(this, engine->_mm8SessionResources->view());
    }
    if (engine->gameTitle() == GameTitle::MM8) {
        // Adoption above can change a native Minotaur's maximum SP.
        for (int i = 1; i < mm8::kRosterSize; i++) {
            Character &character = pCharacters.rosterAt(i);
            character.health = character.GetMaxHealth();
            character.mana = character.GetMaxMana();
        }
    }
}

void Party::yell() {
    if (pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active()) {
        pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Reset();
    }

    if (!pParty->bTurnBasedModeOn) {
        for (int i = 0; i < pActors.size(); i++) {
            Actor &actor = pActors[i];
            if (actor.CanAct() &&
                actor.monsterInfo.hostilityType != HOSTILITY_LONG &&
                actor.monsterInfo.movementType != MONSTER_MOVEMENT_TYPE_STATIONARY) {
                if ((actor.pos - pParty->pos).length() < 512) {
                    Actor::AI_Flee(i, Pid::character(0), 0_ticks, 0);
                }
            }
        }
    }
}

//----- (00491BF9) --------------------------------------------------------
void Party::ResetPosMiscAndSpellBuffs() {
    this->pos = Vec3f();
    this->velocity = Vec3f();
    this->uFallStartZ = 0;
    this->_viewYaw = 0;
    this->_viewPitch = 0;
    this->radius = 37;
    this->_yawGranularity = 25;
    this->walkSpeed = engine->config->gameplay.PartyWalkSpeed.value();
    this->_yawRotationSpeed = 90;
    this->jump_strength = 5;
    this->_6FC_water_lava_timer = Time();

    for (Character &player : this->pCharacters) {
        for (SpellBuff &buff : player.pCharacterBuffs) {
            buff.Reset();
        }
        for (SpellBuff &buff : player.mm8CharacterBuffs) {
            buff.Reset();
        }
    }
    for (SpellBuff &buff : this->pPartyBuffs) {
        buff.Reset();
    }
}

void Party::resetCharacterEmotions() {
    for (Character &player : this->pCharacters) {
        Condition condition = player.GetMajorConditionIdx();
        if (condition == CONDITION_GOOD || condition == CONDITION_ZOMBIE) {
            player.portraitTimeLength = 32_ticks;
            player.portrait = PORTRAIT_NORMAL;
        } else {
            player.portraitTimeLength = 0_ticks;
            player.portraitTimePassed = 0_ticks;
            player.portrait = portraitForCondition(condition);
        }
    }
}

void Party::updateCharactersAndHirelingsEmotions() {
    if (pParty->cNonHireFollowers < 0) {
        pParty->CountHirelings();
    }

    for (Character &player : this->pCharacters) {
        player.portraitTimePassed += animTimer->dt();

        Condition condition = player.GetMajorConditionIdx();
        if (condition == CONDITION_GOOD || condition == CONDITION_ZOMBIE) {
            if (player.portrait == PORTRAIT_TALK)
                player.talkAnimation.update(animTimer->dt());

            if (player.portraitTimePassed < player.portraitTimeLength)
                continue;

            player.portraitTimePassed = 0_ticks;
            if (player.portrait != PORTRAIT_NORMAL || vrng->random(5)) {
                player.portrait = PORTRAIT_NORMAL;
                player.portraitTimeLength = Duration::randomRealtimeMilliseconds(vrng, 250, 2250);
            } else {
                int randomVal = vrng->random(100);
                if (randomVal < 25) {
                    player.portrait = PORTRAIT_BLINK;
                } else if (randomVal < 31) {
                    player.portrait = PORTRAIT_WINK;
                } else if (randomVal < 37) {
                    player.portrait = PORTRAIT_MOUTH_OPEN_RANDOM;
                } else if (randomVal < 43) {
                    player.portrait = PORTRAIT_PURSE_LIPS_RANDOM;
                } else if (randomVal < 46) {
                    player.portrait = PORTRAIT_LOOK_UP;
                } else if (randomVal < 52) {
                    player.portrait = PORTRAIT_LOOK_RIGHT;
                } else if (randomVal < 58) {
                    player.portrait = PORTRAIT_LOOK_LEFT;
                } else if (randomVal < 64) {
                    player.portrait = PORTRAIT_LOOK_DOWN;
                } else if (randomVal < 70) {
                    player.portrait = PORTRAIT_54;
                } else if (randomVal < 76) {
                    player.portrait = PORTRAIT_55;
                } else if (randomVal < 82) {
                    player.portrait = PORTRAIT_56;
                } else if (randomVal < 88) {
                    player.portrait = PORTRAIT_57;
                } else if (randomVal < 94) {
                    player.portrait = PORTRAIT_PURSE_LIPS_1;
                } else {
                    player.portrait = PORTRAIT_PURSE_LIPS_2;
                }
            }

            // TODO(captainurist): We overwrite the random timing from the PORTRAIT_NORMAL branch here.
            //                     Doesn't seem intentional!
            Duration timeLength = pPortraitFrameTable->animationDuration(player.portrait);
            if (timeLength)
                player.portraitTimeLength = timeLength;
        } else if (player.portrait != PORTRAIT_DMGRECVD_MINOR &&
                   player.portrait != PORTRAIT_DMGRECVD_MODERATE &&
                   player.portrait != PORTRAIT_DMGRECVD_MAJOR ||
                   player.portraitTimePassed >= player.portraitTimeLength) {
            player.portraitTimeLength = 0_ticks;
            player.portraitTimePassed = 0_ticks;
            player.portrait = portraitForCondition(condition);
        }
    }

    for (int i = 0; i < 2; ++i) {
        if (!pHirelingsSacrifice[i].inProgress)
            continue;

        pHirelingsSacrifice[i].elapsedTime += animTimer->dt();
        if (pHirelingsSacrifice[i].elapsedTime >= pHirelingsSacrifice[i].endTime) {
            pHirelings[i] = NPCData();
            pHirelingsSacrifice[i] = NPCSacrificeStatus();
            pParty->hirelingScrollPosition = 0;
            pParty->CountHirelings();
        }
    }
}

void Party::restAndHeal() {
    Character *pPlayer;         // esi@4
    bool have_vessels_soul;  // [sp+10h] [bp-8h]@10

    for (SpellBuff &buff : pParty->pPartyBuffs) {
        buff.Reset();
    }

    for (int pPlayerID = 0; pPlayerID < this->pCharacters.size(); ++pPlayerID) {
        pPlayer = &pParty->pCharacters[pPlayerID];
        for (SpellBuff &buff : pPlayer->pCharacterBuffs)
            buff.Reset();
        if (engine->gameTitle() == GameTitle::MM8)
            for (SpellBuff &buff : pPlayer->mm8CharacterBuffs)
                buff.Reset();

        pPlayer->resetTempBonuses();
        if (pPlayer->conditions.hasAny({CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})) {
            continue;
        }

        pPlayer->conditions.reset(CONDITION_UNCONSCIOUS);
        pPlayer->conditions.reset(CONDITION_DRUNK);
        pPlayer->conditions.reset(CONDITION_FEAR);
        pPlayer->conditions.reset(CONDITION_SLEEP);
        pPlayer->conditions.reset(CONDITION_WEAK);

        pPlayer->timeToRecovery = 0_ticks;
        pPlayer->health = pPlayer->GetMaxHealth();
        pPlayer->mana = pPlayer->GetMaxMana();
        if (pPlayer->classType == CLASS_LICH) {
            have_vessels_soul = false;
            for (InventoryEntry jar : pPlayer->inventory.entries(ITEM_QUEST_LICH_JAR_FULL))
                if (jar->lichJarCharacterIndex == pPlayerID)
                    have_vessels_soul = true;
            if (!have_vessels_soul) {
                pPlayer->health = pPlayer->GetMaxHealth() / 2;
                pPlayer->mana = pPlayer->GetMaxMana() / 2;
            }
        }

        if (pPlayer->conditions.has(CONDITION_ZOMBIE)) {
            pPlayer->mana = 0;
            pPlayer->health /= 2;
        } else if (pPlayer->conditions.hasAny({CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE})) {
            pPlayer->health /= 4;
            pPlayer->mana /= 4;
        } else if (pPlayer->conditions.hasAny({CONDITION_POISON_MEDIUM, CONDITION_DISEASE_MEDIUM})) {
            pPlayer->health /= 3;
            pPlayer->mana /= 3;
        } else if (pPlayer->conditions.hasAny({CONDITION_POISON_WEAK, CONDITION_DISEASE_WEAK})) {
            pPlayer->health /= 2;
            pPlayer->mana /= 2;
        }
        if (pPlayer->conditions.has(CONDITION_INSANE))
            pPlayer->mana = 0;
        updateCharactersAndHirelingsEmotions();
    }
    pParty->days_played_without_rest = 0;
}

void Rest(Duration restTime) {
    if (restTime > Duration::fromHours(4)) {
        Actor::InitializeActors();
    }

    _494035_timed_effects__water_walking_damage__etc(restTime);
}

void restAndHeal(Duration restTime) {
    pParty->GetPlayingTime() += restTime;

    pParty->pHirelings[0].hasUsedAbility = false;
    pParty->pHirelings[1].hasUsedAbility = false;

    CivilTime time = pParty->GetPlayingTime().toCivilTime();

    pParty->uCurrentTimeSecond = time.second;
    pParty->uCurrentMinute = time.minute;
    pParty->uCurrentHour = time.hour;
    pParty->uCurrentMonthWeek = time.week - 1;
    pParty->uCurrentDayOfMonth = time.day - 1;
    pParty->uCurrentMonth = time.month - 1;
    pParty->uCurrentYear = time.year;
    pParty->restAndHeal();

    for (Character &player : pParty->pCharacters) {
        player.timeToRecovery = 0_ticks;
        player.uNumDivineInterventionCastsThisDay = 0;
        player.uNumArmageddonCasts = 0;
        player.uNumFireSpikeCasts = 0;
    }

    pParty->updateCharactersAndHirelingsEmotions();
}

void travelOnFoot(int days) {
    // TODO(Nik-RE-dev): rest and heal uncoditionally even if party does not have food?
    restAndHeal(Duration::fromDays(days));
    if (pParty->GetFood() > 0) {
        pParty->restAndHeal();
        if (pParty->GetFood() < days) {
            for (Character &character : pParty->pCharacters)
                character.SetCondition(CONDITION_WEAK, 0);
            ++pParty->days_played_without_rest;
        }
        pParty->TakeFood(engine->gameTitle() == GameTitle::MM8 ? (acceptanceRed("food") ? days - 1 : days) : days);
    } else {
        for (Character &character : pParty->pCharacters)
            character.SetCondition(CONDITION_WEAK, 0);
        ++pParty->days_played_without_rest;
    }
}

void Party::restOneFrame() {
    // Before each frame party rested for 6 minutes but that caused resting to be too fast on high FPS.
    // Game time is 30x real time, so given the calculation below we're resting ~6 game hours per realtime second.
    Duration restTick = gameTimer->dt() * 12 * 64;

    if (remainingRestTime < restTick) {
        restTick = remainingRestTime;
    }

    if (restTick) {
        Rest(restTick);
        remainingRestTime -= restTick;
        assert(remainingRestTime >= 0_ticks);
        OutdoorLocation::LoadActualSkyFrame();
    }

    if (!remainingRestTime) {
        if (engine->gameTitle() == GameTitle::MM6)
            for (Character &character : pParty->pCharacters)
                character.conditions.reset(CONDITION_SLEEP); // MM6 wakes everyone when any rest or wait ends.

        if (currentRestType == REST_HEAL) {
            // Close rest screen when healing is done.
            // Resting type is reset on Escape processing
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        } else if (currentRestType == REST_WAIT) {
            // Reset resting type after waiting is done.
            currentRestType = REST_NONE;
        }
    }
}

bool TestPartyQuestBit(QuestBit bit) {
    return pParty->_questBits[bit];
}

//----- (0047752B) --------------------------------------------------------
int Party::GetPartyReputation() {
    LocationInfo *ddm_dlv = &currentLocationInfo();

    int npcRep = 0;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_PIRATE)) npcRep += 5;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_BURGLAR)) npcRep += 5;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_GYPSY)) npcRep += 5;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_DUPER)) npcRep += 5;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_FALLEN_WIZARD)) npcRep += 5;
    return npcRep + ddm_dlv->reputation;
}

//----- (004269A2) --------------------------------------------------------
void Party::GivePartyExp(int pEXPNum) {
    if (pEXPNum > 0) {
        // Count active characters
        int pActivePlayerCount = 0;
        for (Character &player : this->pCharacters) {
            if (player.conditions.hasNone({CONDITION_UNCONSCIOUS, CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})) {
                pActivePlayerCount++;
            }
        }
        // Split gained xp between active characters
        if (pActivePlayerCount) {
            int perCharXP = pEXPNum / pActivePlayerCount;
            for (Character &player : this->pCharacters) {
                if (player.conditions.hasNone({CONDITION_UNCONSCIOUS, CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})) {
                    int playermodexp = perCharXP + perCharXP * player.learningPercent() / 100;
                    if (engine->gameTitle() == GameTitle::MM8) {
                        // Native0x425678 adds into signed64 XP, then caps nonnegative results at four billion.
                        if (perCharXP)
                            player.experience = std::min<uint64_t>(player.experience + playermodexp, UINT64_C(4000000000));
                    } else {
                        player.setXP(player.experience + playermodexp);
                    }
                }
            }
        }
    }
}

FoundGold Party::foundGold(int64_t amount, GoldReceivePolicy policy) const {
    if (pCharacters.gameTitle() == GameTitle::MM8) {
        // Native420921 adds the requested word, without MM7 salary or profession percentage calculations.
        return {mm8::currencyWord(amount), 0, policy == GOLD_RECEIVE_NOSHARE_SILENT ? std::string() :
            localization->format(LSTR_YOU_FOUND_LU_GOLD, mm8::currencyWord(amount))};
    }
    amount = mm8::currencyStorage(mm8::currencyWord(amount)); // Preserve the legacy signed32 parameter ABI.
    int hirelingSalaries = 0;
    unsigned int goldToGain = static_cast<uint32_t>(amount);

    std::string status;
    if (policy == GOLD_RECEIVE_NOSHARE_SILENT) {
    } else if (policy == GOLD_RECEIVE_NOSHARE_MSG) {
        status = localization->format(LSTR_YOU_FOUND_LU_GOLD, amount);
    } else {
        FlatHirelings buf;
        buf.Prepare();

        for (int i = 0; i < buf.Size(); i++) {
            NpcProfession prof = buf.Get(i)->profession;
            if (prof != NPC_PROFESSION_NONE) {
                hirelingSalaries += pNPCStats->pProfessions[prof].uHirePrice;
            }
        }
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_FACTOR)) {
            goldToGain += (signed int)(10 * goldToGain) / 100;
        }
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_BANKER)) {
            goldToGain += (signed int)(20 * goldToGain) / 100;
        }
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_PIRATE)) {
            goldToGain += (signed int)(10 * goldToGain) / 100;
        }
        if (hirelingSalaries) {
            if (engine->gameTitle() == GameTitle::MM6)
                hirelingSalaries = hirelingSalaries / 100 * static_cast<int>(goldToGain) / 100; // MM6.exe 0x41EFA5.
            else
                hirelingSalaries = (signed int)(goldToGain * hirelingSalaries / 100) / 100;
            if (hirelingSalaries < 1) {
                hirelingSalaries = 1;
            }
            status = localization->format(LSTR_YOU_FOUND_LU_GOLD_FOLLOWERS_TAKE_LU, goldToGain, hirelingSalaries);
        } else {
            status = localization->format(LSTR_YOU_FOUND_LU_GOLD, amount);
        }
    }
    return FoundGold{static_cast<int>(goldToGain), hirelingSalaries, std::move(status)};
}

void Party::partyFindsGold(int64_t amount, GoldReceivePolicy policy) {
    FoundGold found = foundGold(amount, policy);
    AddGold(found.gold - found.hirelingShare);
    if (found.status.length() > 0) {
        engine->_statusBar->setEvent(found.status);
    }
}

void Party::dropHeldItem() {
    if (pPickedItem.itemId == ITEM_NULL) {
        return;
    }

    SpriteObject sprite;
    sprite.spriteId = pItemTable->items[pPickedItem.itemId].spriteId;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
    sprite.spell_caster_pid = pCharacters.empty() ? Pid() : mm8::worldCharacterSource(pCharacters, 0);
    sprite.vPosition = pos + Vec3f(0, 0, eyeLevel);
    sprite.uFacing = 0;
    sprite.uAttributes = SPRITE_DROPPED_BY_PLAYER;
    sprite.uSectorID = pBLVRenderParams->uPartyEyeSectorID;
    sprite.timeSinceCreated = 0_ticks;
    sprite.containing_item = pPickedItem;
    const int yaw = engine->gameTitle() == GameTitle::MM6 ? mm6::droppedItemYaw(_viewYaw, mouse->position().x, pCamera3D->screenCenterX) : _viewYaw;
    sprite.Create(yaw, 184, 200, 0);

    pParty->takeHoldingItem();
}

void Party::placeHeldItemInInventoryOrDrop() {
    // no picked item
    if (pPickedItem.itemId == ITEM_NULL) {
        return;
    }

    if (addItemToParty(&pPickedItem, true)) {
        pParty->takeHoldingItem();
    } else {
        dropHeldItem();
    }
}

bool Party::addItemToParty(Item *pItem, bool isSilent) {
    if (!pItemTable->items[pItem->itemId].identifyAndRepairDifficulty) {
        pItem->SetIdentified();
    }

    if (!pItemTable->items[pItem->itemId].iconName.empty()) {
        int playerId = hasActiveCharacter() ? pParty->_activeCharacterIndex : 0;
        for (int i = 0; i < pCharacters.size(); i++, playerId++) {
            if (playerId >= pCharacters.size()) {
                playerId = 0;
            }
            if (pCharacters[playerId].inventory.tryAdd(*pItem)) {
                recordArtifactAcquisition(*pItem);
                pItem->Reset();
                if (!isSilent) {
                    pAudioPlayer->playUISound(INTERFACE_SOUND_GOLD);
                    pCharacters[playerId].playReaction(SPEECH_FOUND_ITEM);
                }

                return true;
            }
        }
    } else {
        MM_WARNING("Invalid picture_name detected ::addItem()");
    }
    return false;
}

void Party::initializeCollectedArtifactsFromOwnedItems() {
    isArtifactCollected.fill(false);

    // Inventory::entries() covers both backpack and equipped physical records.
    for (const Character &character : pCharacters)
        for (InventoryConstEntry entry : character.inventory.entries())
            if (isSpawnableArtifact(entry->itemId))
                isArtifactCollected[entry->itemId] = true;
    if (isSpawnableArtifact(pPickedItem.itemId))
        isArtifactCollected[pPickedItem.itemId] = true;

    artifactCollectionInitialized = true;
    artifactCollectionVersion = 1;
}

void Party::recordArtifactAcquisition(const Item &item) {
    if (engine && engine->gameTitle() == GameTitle::MM6 && arcomage::isMagisterRing(GameTitle::MM6, item.itemId))
        magisterRingClaimed = true;
    if (engine && arcomage::isArchitectRing(engine->gameTitle(), item.itemId))
        architectRingClaimed = true;
    if (engine && arcomage::isWarlordRing(engine->gameTitle(), item.itemId))
        warlordRingClaimed = true;
    if (this == pParty && engine && engine->gameTitle() == GameTitle::MM6) {
        mm6::recordArtifactAcquisition(item.itemId);
        return;
    }
    if (this == pParty && engine && engine->gameTitle() == GameTitle::MM8) {
        mm8::recordArtifactHeld(&mm8ArtifactRecovery, item.itemId);
        mm8::recordSideQuestItemHeld(this, item.itemId);
        if (mm8::mods::allArtifactsEnabled(GameTitle::MM8) || mm8ArtifactCollection.initialized) {
            mm8::initializeArtifactCollection(this);
            mm8::recordArtifactAcquisition(&mm8ArtifactCollection, item.itemId);
        }
        return;
    }
    if (!engine || !mm7::mods::allArtifactsStorageEnabled(engine->gameTitle()))
        return;
    if (!artifactCollectionInitialized)
        initializeCollectedArtifactsFromOwnedItems();
    if (isSpawnableArtifact(item.itemId))
        isArtifactCollected[item.itemId] = true;
}

int Party::getRandomActiveCharacterId(RandomEngine *rng) const {
    std::vector<int> activeCharacters = {};
    for (int i = 0; i < pCharacters.size(); i++) {
        if (pCharacters[i].CanAct()) {
            activeCharacters.push_back(i);
        }
    }
    if (!activeCharacters.empty()) {
        return activeCharacters[rng->random(activeCharacters.size())];
    }
    return -1;
}

bool Party::isPartyEvil() { return _questBits[QBIT_DARK_PATH]; }

bool Party::isPartyGood() { return _questBits[QBIT_LIGHT_PATH]; }

size_t Party::immolationAffectedActors(int *affected, size_t affectedArrSize, size_t effectRange) {
    int affectedCount = 0;

    for (size_t i = 0; i < pActors.size(); ++i) {
        int x = pActors[i].pos.x - this->pos.x;
        int y = pActors[i].pos.y - this->pos.y;
        int z = pActors[i].pos.z - this->pos.z;
        if (Vec3i(x, y, z).length() <= effectRange) {
            if (pActors[i].aiState != Dead && pActors[i].aiState != Dying &&
                pActors[i].aiState != Removed &&
                pActors[i].aiState != Disabled &&
                pActors[i].aiState != Summoned) {
                affected[affectedCount] = i;

                affectedCount++;
                if (affectedCount >= affectedArrSize)
                    break;
            }
        }
    }

    return affectedCount;
}

int getTravelTime() {
    signed int new_travel_time;  // esi@1

    new_travel_time = uDefaultTravelTime_ByFoot;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_GUIDE)) --new_travel_time;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_TRACKER)) new_travel_time -= 2;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_PATHFINDER)) new_travel_time -= 3;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_EXPLORER)) --new_travel_time;
    if (new_travel_time < 1) new_travel_time = 1;
    return new_travel_time;
}
// 6BD07C: using guessed type int uDefaultTravelTime_ByFoot;

//----- (004760D5) --------------------------------------------------------
PartyAction ActionQueue::Next() {
    if (!uNumActions) return PARTY_INVALID;

    PartyAction result = pActions[0];
    for (unsigned int i = 0; i < uNumActions - 1; ++i)
        pActions[i] = pActions[i + 1];
    --uNumActions;

    return result;
}

void Party::giveFallDamage(int distance, bool respectPersonalProtection) {
    for (Character &player : pParty->pCharacters) {  // receive falling damage
        if (!respectPersonalProtection || !player.hasPersonalFeatherFall()) {
            player.receiveDamage((int)((distance) * (uint64_t)(player.GetMaxHealth() / 10)) / 256, DAMAGE_PHYSICAL);
            Duration bonus = Duration::fromTicks(20 - player.GetParameterBonus(player.GetActualEndurance()));
            player.SetRecoveryTime(bonus * debug_non_combat_recovery_mul * flt_debugrecmod3);
        }
    }
}
