#include "MM6House.h"


#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Arcomage/Arcomage.h"
#include "MM6Arcomage.h"
#include "Engine/MM6/MM6ArcomageSection.h"

#include "Engine/Mods/MinotaurCleric.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6EventVariableDispatch.h"
#include "Engine/Evt/MM6ItemEventCompare.h"
#include "Engine/Evt/MM6ReputationEvent.h"
#include "Engine/Evt/MM6Seer.h"
#include "Engine/Localization.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/MM6/MM6HouseExit.h"
#include "Engine/MM6/MM6RoomMovie.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/TransitionTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM6TopPanelResources.h"
#include "GUI/UI/MM6CharacterScreen.h"
#include "GUI/UI/MM6StreetNpcTalk.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/Houses/MM6Guild.h"
#include "GUI/UI/Houses/MM6Shop.h"
#include "GUI/UI/Houses/MM6ShopPrices.h"
#include "GUI/UI/Houses/MM6SkillGuild.h"
#include "GUI/UI/Houses/MM6Tavern.h"
#include "GUI/UI/Houses/MM6Temple.h"
#include "GUI/UI/Houses/MM6Training.h"
#include "GUI/UI/Houses/MM6Transport.h"

#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"

#include "Library/Lod/LodReader.h"
#include "Library/Logger/Logger.h"
#include "Library/Platform/Interface/Platform.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

#include "Utility/String/Ascii.h"

static constexpr LstrId LSTR_MM6_CANCEL = static_cast<LstrId>(34);
static constexpr LstrId LSTR_MM6_END_CONVERSATION = static_cast<LstrId>(74);
static constexpr LstrId LSTR_MM6_EXIT_BUILDING = static_cast<LstrId>(80);
static constexpr LstrId LSTR_MM6_HOW_MUCH = static_cast<LstrId>(112);

/** Portrait positions on the right panel, by the number of people in the house. */
static constexpr std::array<std::array<Pointi, 6>, 6> kPortraitPositions = {{
    {{{525, 34}}},
    {{{525, 34}, {525, 129}}},
    {{{525, 34}, {525, 129}, {525, 224}}},
    {{{525, 34}, {486, 129}, {564, 129}, {525, 224}}},
    {{{525, 34}, {486, 129}, {564, 129}, {486, 224}, {564, 224}}},
    {{{486, 34}, {564, 34}, {486, 129}, {564, 129}, {486, 224}, {564, 224}}},
}};
static constexpr Pointi kSelectedPortrait = {525, 34};
static constexpr Pointi kExitPicture = {526, 313};
static constexpr int kPanelTextRight = 630; // Names and portrait labels are centred between their margin and here.
static constexpr int kOptionTextX = 483;
static constexpr int kOptionTextWidth = 148;

static constexpr int kFirstMembershipTopic = 381; // npctopic.txt "Elemental Guild Membership", the Dark Guild's is 397.
static constexpr std::array<int, 17> kMembershipPrices = {100, 100, 25, 50, 50, 25, 50, 50, 50, 50, 50, 50, 50, 50, 50, 1000, 1000};

/**
 * @param guild                         Guild in npctopic.txt membership order.
 * @return                              Award that makes a character a member of the guild.
 */
static AwardId membershipAward(int guild) {
    return static_cast<AwardId>(64 + guild);
}

static constexpr int kFirstTeacherTopic = 200;
static constexpr int kLastTeacherTopic = 259;

/**
 * @param topic                         Teacher topic, 200 to 259. Two topics per skill, expert then master.
 * @return                              Skill the teacher teaches.
 */
static Skill teacherSkill(int topic) {
    int index = (topic - kFirstTeacherTopic) / 2;
    if (index > 27)
        ++index; // No one teaches Thievery, MM6 skill 28.
    return index == 30 ? SKILL_LEARNING : static_cast<Skill>(index); // MM6 numbers Learning 30.
}

/**
 * @offset 0x497102 (MM6)
 *
 * @param skill                         Skill taught.
 * @return                              Gold an expert teacher asks.
 */
static int expertTeacherPrice(Skill skill) {
    switch (skill) {
      case SKILL_LEATHER: case SKILL_CHAIN: case SKILL_PLATE: case SKILL_FIRE: case SKILL_AIR:
      case SKILL_WATER: case SKILL_EARTH: case SKILL_SPIRIT: case SKILL_MIND: case SKILL_BODY:
        return 1000;
      case SKILL_ITEM_ID: case SKILL_REPAIR: case SKILL_BODYBUILDING: case SKILL_MEDITATION:
      case SKILL_PERCEPTION: case SKILL_DIPLOMACY: case SKILL_TRAP_DISARM:
        return 500;
      default:
        return 2000;
    }
}

/**
 * @param character                     Character who asks.
 * @return                              Whether one of the character's items, the equipped ones included, is a blaster.
 */
static bool carriesBlaster(const Character &character) {
    for (InventoryConstEntry entry : character.inventory.entries())
        if (pItemTable->items[entry->itemId].skill == SKILL_BLASTER)
            return true;
    return false;
}

/**
 * @offset 0x496D67 (MM6)
 *
 * @param character                     Character who asks, an expert in the skill.
 * @param skill                         Skill taught.
 * @return                              Gold a master teacher asks, or nothing when the character doesn't meet the
 *                                      teacher's requirements.
 */
static std::optional<int> masterTeacherPrice(const Character &character, Skill skill) {
    const int level = character.pActiveSkills[skill].level();
    const int classId = std::to_underlying(minotaur::clericClass(GameTitle::MM6, character.classType));
    auto honorary = [&](int award) { return character._achievedAwardsBits[static_cast<AwardId>(award)]; };
    auto price = [](bool met, int gold) { return met ? std::optional(gold) : std::nullopt; };
    const bool knightPromoted = classId == 1 || classId == 2 || honorary(17) || honorary(19); // Cavalier or Champion, as a class or an honorary award.
    switch (skill) {
      case SKILL_STAFF: return price(level >= 8, 5000);
      case SKILL_SWORD: return price(level >= 8 && knightPromoted, 0);
      case SKILL_DAGGER: return price(level >= 8 && character.GetActualSpeed() >= 40, 5000);
      case SKILL_AXE: return 0;
      case SKILL_SPEAR: return price(level >= 8 && knightPromoted, 5000);
      case SKILL_BOW: return price(level >= 8 && (classId == 13 || classId == 14 || honorary(29) || honorary(31)), 0); // Battle Mage or Warrior Mage.
      case SKILL_MACE: return price(level >= 8 && character.GetActualMight() >= 40, 5000);
      case SKILL_BLASTER: return price(carriesBlaster(character), 5000);
      case SKILL_SHIELD: return price(level >= 10, 5000);
      case SKILL_LEATHER: return price(level >= 10, 3000);
      case SKILL_CHAIN: return price(level >= 10 && (classId == 10 || classId == 11 || honorary(9) || honorary(11)), 0); // Crusader or Hero.
      case SKILL_PLATE: return price(classId == 11 || honorary(11), 0); // Hero.
      case SKILL_FIRE: case SKILL_WATER: case SKILL_EARTH: case SKILL_MIND: case SKILL_BODY: return price(level >= 12, 4000);
      case SKILL_AIR: return price(classId == 8 || honorary(15), 4000); // Arch Mage.
      case SKILL_SPIRIT: return price(classId == 5 || honorary(23), 0); // High Priest.
      case SKILL_LIGHT: return price(mm6::effectiveReputation(pParty->mm6Reputation, &CheckHiredNPCSpeciality) >= 1000, 0);
      case SKILL_DARK: return price(mm6::effectiveReputation(pParty->mm6Reputation, &CheckHiredNPCSpeciality) <= -1000, 0);
      case SKILL_ITEM_ID: return price(level >= 7 && character.GetActualIntelligence() >= 30, 2500);
      case SKILL_MERCHANT: return price(level >= 7 && character.GetActualPersonality() >= 30, 4000);
      case SKILL_REPAIR: case SKILL_TRAP_DISARM: return price(level >= 7 && character.GetActualAccuracy() >= 30, 2500);
      case SKILL_BODYBUILDING: return price(level >= 7 && character.GetActualEndurance() >= 30, 2500);
      case SKILL_MEDITATION: return price(level >= 7 && character.GetActualPersonality() >= 30, 2500);
      case SKILL_PERCEPTION: return price(level >= 7 && character.GetActualLuck() >= 30, 2500);
      case SKILL_DIPLOMACY: {
        int64_t experience = 0;
        for (const Character &member : pParty->pCharacters)
            experience += static_cast<int32_t>(member.experience);
        return price(experience / 1000 >= 200, 2500); // MM6's fame.
      }
      case SKILL_LEARNING: return price(level >= 7 && character.GetActualIntelligence() >= 30, 5000);
      default: return std::nullopt;
    }
}

/**
 * @param character                     Character who asks.
 * @param topic                         Teacher topic, 200 to 259.
 * @return                              Gold the teacher asks, or nothing when the character doesn't meet the
 *                                      requirements of the skill and mastery on offer.
 */
static std::optional<int> teacherPrice(const Character &character, int topic) {
    const Skill skill = teacherSkill(topic);
    if (topic % 2)
        return masterTeacherPrice(character, skill);
    if (character.pActiveSkills[skill].level() < 4)
        return std::nullopt;
    return expertTeacherPrice(skill);
}

static constexpr int kFirstTownHall = 89; // New Sorpigal's, then the Misty Islands' and Silver Cove's.
static constexpr int kBountyHuntTopic = 399;
static constexpr int kBountiesAward = 81; // awards.txt "Collected %u bounties".

/**
 * @param townHall                      MM6 town hall.
 * @return                              Slot of the party's bounty arrays the town hall keeps its bounty in. The three
 *                                      MM6 town halls take the first three, which `Actor::Die` marks killed.
 */
static HouseId bountySlot(HouseId townHall) {
    const int index = std::to_underlying(townHall) - kFirstTownHall;
    assert(index >= 0 && index < 3);
    return static_cast<HouseId>(std::to_underlying(HOUSE_FIRST_TOWN_HALL) + index);
}

/**
 * @offset 0x4A3238 (MM6)
 *
 * @return                              A monster to hunt, from MM6's first 171 monsters without the Varn guardians,
 *                                      merchants, peasants and robots.
 */
static MonsterId randomBountyMonster() {
    while (true) {
        const int monster = grng->random(171) + 1;
        if ((monster < 88 || monster > 90) && (monster < 103 || monster > 105) && (monster < 121 || monster > 126) &&
            (monster < 133 || monster > 135) && (monster < 148 || monster > 150))
            return static_cast<MonsterId>(monster);
    }
}

static constexpr HouseId kJail = static_cast<HouseId>(167);
static constexpr int kJailSentenceText = 173; // npctext.txt "For your numerous crimes and evil deeds...".
static constexpr int kPrisonTermsAward = 83; // awards.txt "Served %u Prison Terms".

static HouseId jailedFrom = HOUSE_INVALID; // Throne room that `mm6EnterHouse` last turned into the jail.

/**
 * @offset 0x43C598
 *
 * @param house                         House the party enters.
 * @return                              Whether MM6 sends the party to jail instead. The stored reputation is compared,
 *                                      hirelings don't change it here.
 */
static bool sendsToJail(const mm6::HouseServiceRow &house) {
    return house.type == HOUSE_TYPE_THRONE_ROOM && pParty->mm6Reputation <= -1000;
}

/**
 * @offset 0x43C5C4
 *
 * A year passes in jail. Recovery and the daily casts are cleared, but the party doesn't rest, so nobody heals.
 * Reputation is cleared, and every character gets the prison terms award.
 */
static void serveJailSentence() {
    pParty->GetPlayingTime() += Duration::fromYears(1);
    for (Character &character : pParty->pCharacters) {
        character.timeToRecovery = 0_ticks;
        character.uNumDivineInterventionCastsThisDay = 0;
        character.uNumArmageddonCasts = 0;
        character.uNumFireSpikeCasts = 0;
    }
    pParty->mm6Reputation = 0;
    ++pParty->uNumPrisonTerms;
    for (Character &character : pParty->pCharacters)
        mm6::writeCharacterEventVariable(character, EVENT_Set, std::to_underlying(VAR_Award), kPrisonTermsAward);
}

static Pointi portraitPosition(size_t count, size_t index) {
    return kPortraitPositions[count - 1][index];
}

/**
 * @param font                          Font the text is drawn in.
 * @param text                          Text to measure.
 * @param width                         Width the text wraps to.
 * @return                              Height of the text as MM6 counts it, the font height minus 3 for every line.
 */
static int mm6TextHeight(GUIFont *font, std::string_view text, int width) {
    return text.empty() ? 0 : font->CalcTextHeight(text, width, 0) + 3;
}

static bool isResidentNpc(const NPCData &npc, HouseId houseId) {
    return npc.house == houseId && !(npc.flags & NPC_HIRED);
}

/**
 * @param text                          What the NPC says, with dialogue codes.
 * @param npc                           NPC who says it.
 * @return                              The text with its codes filled in for the NPC and the active character.
 */
static std::string npcLine(std::string_view text, NPCData *npc) {
    return BuildDialogueString(text, pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : 0, npc);
}

/**
 * @param hour                          Hour of the day, 0 to 23.
 * @return                              The hour on MM6's 12-hour clock, and whether it's pm. MM6 keeps 12 as 12 am.
 */
static std::pair<int, bool> amPmHour(int hour) {
    return hour > 12 ? std::pair(hour - 12, true) : std::pair(hour, false);
}

static bool hasResidentNpc(HouseId houseId) {
    for (int i = 1; i < pNPCStats->uNumNewNPCs; ++i)
        if (isResidentNpc(pNPCStats->pNPCData[i], houseId))
            return true;
    return false;
}

static bool carriesTanirsBell() {
    return std::ranges::any_of(pParty->pCharacters, [](const Character &character) {
        return mm6::hasEventItem(character, pParty->pPickedItem, 17, 461);
    });
}

/**
 * @param houseId                       House the party enters.
 * @param videoName                     Room's own movie.
 * @return                              Movie the room plays, and whether it loops.
 */
static std::pair<std::string, bool> roomMovie(HouseId houseId, const std::string &videoName) {
    if (std::optional<std::string_view> once = mm6::oneShotRoomMovie(std::to_underlying(houseId), carriesTanirsBell()))
        return {std::string(*once), false};
    return {videoName, true};
}

/**
 * @return                              Region of the map the party is on, see `mm6::tavernTipNews`.
 */
static int newsRegion() {
    const std::string &map = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    const size_t baseMaps = pGames_LOD->directoryEntryCount() / 2;
    for (size_t i = 1; i <= baseMaps; ++i)
        if (ascii::toLower(pGames_LOD->entryNameAtDirectoryIndex(i)) == map)
            return static_cast<int>(i);
    return 1;
}

/**
 * Plays the room's greeting, or its members only line at a guild the active character hasn't joined. A stable or boat
 * with no route today stays silent.
 *
 * @offset 0x43C71C
 * @param houseId                       House the party enters.
 */
static void playHouseEntrySound(HouseId houseId) {
    if (mm6::isTransportIdleToday(houseId))
        return;
    const Character &character = pParty->hasActiveCharacter() ? pParty->activeCharacter() : pParty->pCharacters[0]; // MM6.exe asks the first character with nobody active.
    if (mm6::guildMembershipAward(std::to_underlying(houseId)) && !mm6::isGuildMember(houseId, character)) {
        mm6PlayHouseSound(houseId, HOUSE_SOUND_MAGIC_GUILD_MEMBERS_ONLY);
        return;
    }
    mm6PlayHouseSound(houseId, HOUSE_SOUND_GENERAL_GREETING);
}

static std::string exitLabel(MapId map) {
    return localization->format(LSTR_ENTER_S, pMapTable->pInfos[map].name);
}

GUIWindow_MM6House::GUIWindow_MM6House(HouseId houseId, const mm6::HousePresentationState &presentation)
    : GUIWindow_House(houseId), _house(mm6::houseServiceData().at(std::to_underlying(houseId))) {
    _panel = _house.room.room ? assets->getIcon(fmt::format("evpan{:03}", _house.room.room->background)) : assets->getIcon("backevt");
    if (presentation.proprietorIconName)
        _residents.push_back({nullptr, assets->getIcon(*presentation.proprietorIconName),
                              houseTable[houseId].pProprieterName, houseTable[houseId].pProprieterTitle});
    for (int i = 1; i < pNPCStats->uNumNewNPCs; ++i) {
        NPCData &npc = pNPCStats->pNPCData[i];
        if (isResidentNpc(npc, houseId) && _residents.size() < kPortraitPositions.size()) {
            const NPCData &original = pNPCStats->pOriginalNPCData[i];
            if (original.field_24 && !npc.field_24 && npc.newsTopic == original.field_24) { // Old EC6 RESC stored News in the cache field.
                npc.field_24 = original.field_24;
                npc.newsTopic = 0;
            }
            mm6::pickStreetNpcNews(&npc, pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
            _residents.push_back({&npc, assets->getIcon(fmt::format("npc{:03}", npc.portraitId)), npc.name, ""});
        }
    }
    if (mm6::isHouseExitOffered(_house.exit, pParty->_questBits) && _residents.size() < kPortraitPositions.size()) // The original lays out at most six portraits.
        _residents.push_back({nullptr, assets->getIcon(mm6::houseExitIcon(_house.exit.picture)), "", "", true});
    _services = mm6::houseServiceOptions(_house.type);
    if (_house.type == HOUSE_TYPE_TAVERN)
        _services.push_back(mm6::HouseServiceOption::Arcomage);

    bool loops = false;
    std::tie(_roomMovie, loops) = roomMovie(houseId, presentation.videoName);
    _roomMovieStart = platform->tickCount();
    if (!loops)
        _roomMovieEnd = _roomMovieStart + mm6::roomMovieLength(pMediaPlayer->houseMoviePayload(_roomMovie));

    CreateCharacterButtons();
    if (_residents.size() == 1) {
        selectResident(0);
    } else {
        showResidentButtons();
    }
}

void GUIWindow_MM6House::Update() {
    const int screenHeight = render->GetRenderDimensions().h;
    render->DrawQuad2D(assets->getIcon(mm6TopPanelIconForHour(GameTitle::MM6, pParty->uCurrentHour)), {468, 0}); // Only its edges show around the panel.
    render->DrawQuad2D(_panel, {481, 0});
    if (isExitSelected()) {
        pBtn_ExitCancel->label = localization->str(LSTR_MM6_CANCEL);
        drawExit();
        drawMM6CharacterScreenBorders();
        return;
    }
    pBtn_ExitCancel->label = localization->str(_selected == -1 ? LSTR_MM6_EXIT_BUILDING : LSTR_MM6_END_CONVERSATION);
    DrawTitleText(assets->pFontCreate.get(), 490, 2, colorTable.White, houseTable[houseId()].name, 3, Recti(0, 0, 622, screenHeight));

    if (_selected == -1 && _house.type == HOUSE_TYPE_JAIL) {
        const std::string_view sentence = pNPCTopics[kJailSentenceText - 1].pText;
        drawPanelText(sentence, (310 - panelTextHeight(sentence)) / 2 + 18, colorTable.PaleCanary);
    } else if (_selected == -1) {
        drawResidents();
    } else {
        const Resident &resident = _residents[_selected];
        render->DrawQuad2D(resident.icon, kSelectedPortrait);
        DrawTitleText(assets->pFontCreate.get(), kOptionTextX, 108, colorTable.EasternBlue,
                      resident.npc ? NameAndTitle(resident.npc) : NameAndTitle(resident.name, resident.title), 3,
                      Recti(0, 0, kPanelTextRight, screenHeight));

        updateBankTransfer();
        const Pointi mouse = EngineIocContainer::ResolveMouse()->position();
        for (size_t i = 0; i < _optionButtons.size(); ++i)
            if (_optionButtons[i]->rect.h > 0 && _optionButtons[i]->Contains(mouse))
                _focusedOption = static_cast<int>(i);

        const bool turnedAway = turnsAwayActiveCharacter();
        std::vector<std::string> labels;
        for (GUIButton *button : _optionButtons) {
            if (turnedAway) {
                labels.emplace_back();
            } else if (resident.npc && _membershipOffer) {
                labels.push_back(membershipLabel());
            } else if (resident.npc && _teacherOffer) {
                bool approved = false;
                labels.push_back(teacherLabel(&approved));
            } else if (resident.npc) {
                labels.push_back(npcDialogueOptionString(static_cast<DialogueId>(button->msg_param), resident.npc));
            } else {
                labels.push_back(serviceLabel(button->msg_param));
            }
        }
        if (!_bankTransfer)
            drawOptionLabels(labels); // MM6 keeps the bank's buttons but draws the how much prompt instead of their lines.
        if (isProprietorSelected() && _house.type == HOUSE_TYPE_BANK)
            drawPanelText(fmt::format("{}: {}", localization->str(LSTR_BALANCE), pParty->GetBankGold()), 220, colorTable.PaleCanary);
        if (turnedAway) {
            const std::string refusal = localization->format(LSTR_S_IS_IN_NO_CONDITION_TO_S, pParty->activeCharacter().name, localization->str(LSTR_DO_ANYTHING));
            drawPanelText(refusal, (212 - panelTextHeight(refusal)) / 2 + 101, colorTable.PaleCanary);
        }
    }

    DrawDialoguePanel(current_npc_text);
    render->DrawQuad2D(assets->getIcon("buttesc1"), kExitPicture);
    drawMM6CharacterScreenBorders();
}

void GUIWindow_MM6House::selectResident(int index) {
    if (index < 0 || index >= static_cast<int>(_residents.size()))
        return;
    current_npc_text.clear();
    _arcomageMenu = false;
    _membershipOffer.reset();
    _teacherOffer.reset();
    _bountyShown = false;
    _joinOffer = false;
    _selected = index;
    if (_residents[index].npc) {
        refreshTopics();
    } else {
        clearOptionButtons();
        if (_residents[index].exit) {
            showExitButtons();
        } else {
            showServiceButtons();
        }
    }
}

void GUIWindow_MM6House::selectService(int index) {
    if (!isProprietorSelected() || turnsAwayActiveCharacter() || index < 0 || index >= static_cast<int>(_services.size()))
        return;
    if (_arcomageMenu) {
        if (index == 0) {
            if (!engine->resources()->hasArcomageArt()) {
                engine->_statusBar->setEvent("Arcomage requires the configured original MM7 assets.");
                return;
            }
            current_npc_text.clear();
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_PlayArcomage, 0, 0);
        } else if (index == 1) {
            current_npc_text = mm6::arcomageChampionshipText();
        } else if (index == 2 && std::to_underlying(houseId()) == 92) {
            mm6::openArcomageRewardChest(houseId());
        }
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::Arcomage) {
        _arcomageMenu = true;
        clearOptionButtons();
        showServiceButtons();
        current_npc_text = "Win Arcomage at all 21 taverns. The championship chest at A Lonely Knight in New Sorpigal unlocks for the champion.";
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::TempleHeal) {
        healActiveCharacter();
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::Train) {
        mm6::trainActiveCharacter(std::to_underlying(houseId()), _house.value.value_or(0), &_trainingTimePassed);
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::TempleDonate) {
        donate();
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::RentRoom) {
        rentRoom();
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::FillPacks) {
        fillPacks();
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::HaveADrink) {
        haveDrink();
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::TipBarkeep) {
        tipBarkeep();
        return;
    }
    if (_services[index] == mm6::HouseServiceOption::Deposit || _services[index] == mm6::HouseServiceOption::Withdraw) {
        if (!_bankTransfer) {
            _bankTransfer = _services[index];
            keyboardInputHandler->StartTextInput(TEXT_INPUT_NUMBER, 10, this);
        }
        return;
    }
    engine->_statusBar->setEvent("This service is not available yet.");
}

void GUIWindow_MM6House::refreshTopics() {
    NPCData *npc = selectedNpc();
    if (!npc)
        return;
    clearOptionButtons();
    _focusedOption = 0;
    if (_bountyShown)
        return;
    std::vector<DialogueId> topics;
    if (_membershipOffer) {
        topics = {DIALOGUE_MAGIC_GUILD_JOIN};
    } else if (_teacherOffer) {
        topics = {DIALOGUE_MASTERY_TEACHER_LEARN};
    } else if (_joinOffer) {
        if (!pNPCStats->pProfessions[npc->profession].pBenefits.empty())
            topics.push_back(DIALOGUE_PROFESSION_DETAILS);
        topics.push_back(DIALOGUE_HIRE_FIRE);
    } else {
        topics = prepareScriptedNPCDialogueTopics(npc);
    }
    for (size_t row = 0; row < topics.size(); ++row)
        _optionButtons.push_back(CreateButton(fmt::format("HouseNpcDialogue_Option{}", row), {480, 160 + 30 * static_cast<int>(row)}, {139, 29},
                                              BUTTON_TYPE_NORMAL, 0, UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(topics[row])));
}

void GUIWindow_MM6House::offerGuildMembership(int guild) {
    assert(guild >= 0 && guild < static_cast<int>(kMembershipPrices.size()));
    _membershipOffer = guild;
    current_npc_text = pNPCTopics[137 + guild].pText; // Text 138 and on of npctext.txt.
    refreshTopics();
}

void GUIWindow_MM6House::joinGuild() {
    if (!_membershipOffer || !pParty->hasActiveCharacter())
        return;
    const Character &character = pParty->activeCharacter();
    const AwardId award = membershipAward(*_membershipOffer);
    const int price = kMembershipPrices[*_membershipOffer];
    if (!character.CanAct() || character._achievedAwardsBits[award] || pParty->GetGold() < price)
        return;
    pParty->TakeGold(price);
    for (Character &member : pParty->pCharacters)
        mm6::writeCharacterEventVariable(member, EVENT_Set, std::to_underlying(VAR_Award), std::to_underlying(award));
    selectedNpc()->dialogue_3_evt_id = 0; // MM6 clears the third topic whichever one held the offer.
    _membershipOffer.reset();
    current_npc_text.clear();
    refreshTopics();
    pParty->activeCharacter().playReaction(SPEECH_JOINED_GUILD);
}

void GUIWindow_MM6House::offerTeacherTraining(int topic) {
    assert(topic >= kFirstTeacherTopic && topic <= kLastTeacherTopic);
    _teacherOffer = topic;
    current_npc_text = pNPCTopics[topic - 1].pText; // The text with the topic's number.
    refreshTopics();
}

void GUIWindow_MM6House::learnFromTeacher() {
    bool approved = false;
    teacherLabel(&approved);
    if (!approved)
        return;
    const Skill skill = teacherSkill(*_teacherOffer);
    Character &character = pParty->activeCharacter();
    pParty->TakeGold(*teacherPrice(character, *_teacherOffer));
    const Mastery mastery = *_teacherOffer % 2 ? MASTERY_MASTER : MASTERY_EXPERT;
    character.pActiveSkills[skill] = CombinedSkillValue(character.pActiveSkills[skill].level(), mastery);
    character.playReaction(SPEECH_SKILL_MASTERY_INC);
    _teacherOffer.reset();
    current_npc_text.clear();
    refreshTopics();
}

void GUIWindow_MM6House::huntBounty() {
    const HouseId slot = bountySlot(houseId());
    if (pParty->PartyTimes.bountyHuntNextGenTime[slot] <= pParty->GetPlayingTime()) {
        pParty->monster_for_hunting_killed[slot] = false;
        pParty->PartyTimes.bountyHuntNextGenTime[slot] = Time::fromMonths(pParty->GetPlayingTime().toMonths() + 1);
        pParty->monster_id_for_hunting[slot] = randomBountyMonster();
    }
    const MonsterId monster = pParty->monster_id_for_hunting[slot];
    int text = monster == MONSTER_INVALID ? 369 : 367; // "Someone has already claimed the bounty", or "This month's bounty is on a %s".
    if (pParty->monster_for_hunting_killed[slot]) {
        if (monster != MONSTER_INVALID) {
            const int level = pMonsterStats->infos[monster].level;
            pParty->partyFindsGold(100 * level, GOLD_RECEIVE_SHARE);
            for (Character &character : pParty->pCharacters)
                mm6::writeCharacterEventVariable(character, EVENT_Set, std::to_underlying(VAR_Award), kBountiesAward);
            pParty->mm6Reputation += level;
            ++pParty->uNumBountiesCollected;
            pParty->monster_id_for_hunting[slot] = MONSTER_INVALID;
            pParty->monster_for_hunting_killed[slot] = false;
        }
        text = 368; // "Congratulations on defeating the %s!"
    }
    showBounty(text, monster);
    openBountyRerollPopup(slot);
}

void GUIWindow_MM6House::rerollBounty() {
    const HouseId slot = bountySlot(houseId());
    pParty->monster_id_for_hunting[slot] = randomBountyMonster();
    showBounty(367, pParty->monster_id_for_hunting[slot]);
}

void GUIWindow_MM6House::showBounty(int text, MonsterId monster) {
    if (monster == MONSTER_INVALID) {
        current_npc_text = pNPCTopics[text].pText;
    } else {
        const std::string name = fmt::format("{::}{}{::}", colorTable.PaleCanary.tag(), pMonsterStats->infos[monster].name, colorTable.White.tag());
        current_npc_text = fmt::sprintf(pNPCTopics[text].pText, name, 100 * pMonsterStats->infos[monster].level); // NOLINT: this is not ::sprintf.
    }
    _bountyShown = true;
    refreshTopics();
}

void GUIWindow_MM6House::offerToJoin() {
    NPCData *npc = selectedNpc();
    _joinOffer = true;
    dialogue_show_profession_details = false;
    current_npc_text = npcLine(pNPCStats->pProfessions[npc->profession].pJoinText, npc);
    refreshTopics();
}

void GUIWindow_MM6House::toggleJoinDetails() {
    NPCData *npc = selectedNpc();
    const NPCProfession &profession = pNPCStats->pProfessions[npc->profession];
    dialogue_show_profession_details = !dialogue_show_profession_details;
    current_npc_text = npcLine(dialogue_show_profession_details ? profession.pBenefits : profession.pJoinText, npc);
}

void GUIWindow_MM6House::hireResident() {
    NPCData *npc = selectedNpc();
    const bool partyFull = !pParty->pHirelings[0].name.empty() && !pParty->pHirelings[1].name.empty();
    selectSpecialNPCTopicSelection(DIALOGUE_HIRE_FIRE, npc);
    if (!npc->Hired()) {
        if (!partyFull)
            current_npc_text = npcLine(pNPCStats->pProfessions[npc->profession].pJoinText, npc);
        return;
    }
    _joinOffer = false;
    std::erase_if(_residents, [](const Resident &resident) { return resident.npc && resident.npc->Hired(); }); // `_selected` stays until the hire's Escape reaches `goBack`.
}

NPCData *GUIWindow_MM6House::selectedNpc() const {
    return _selected == -1 ? nullptr : _residents[_selected].npc;
}

void GUIWindow_MM6House::playHouseGoodbyeSpeech() {
    // MM6.exe 0x496310: shops distinguish a purchase from browsing. Bank and magic-shop farewells need a transaction.
    switch (_house.type) {
    case HOUSE_TYPE_WEAPON_SHOP:
    case HOUSE_TYPE_ARMOR_SHOP:
    case HOUSE_TYPE_GENERAL_STORE:
        if (pParty->GetGold() > 10000 || _transactionPerformed)
            mm6PlayHouseSound(houseId(), _transactionPerformed ? HOUSE_SOUND_SHOP_GOODBYE_POLITE : HOUSE_SOUND_SHOP_GOODBYE_RUDE);
        if (pParty->GetGold() > 10000 && !_transactionPerformed && !pParty->_delayedReactionTimer) {
            const int character = pParty->getRandomActiveCharacterId(vrng);
            if (character != -1)
                pParty->setDelayedReaction(SPEECH_SHOP_RUDE, character);
        }
        break;
    case HOUSE_TYPE_MAGIC_SHOP:
    case HOUSE_TYPE_BANK:
        if (_transactionPerformed)
            mm6PlayHouseSound(houseId(), HOUSE_SOUND_BANK_GOODBYE);
        break;
    case HOUSE_TYPE_TEMPLE:
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_TEMPLE_GOODBYE);
        break;
    default:
        break;
    }
}

bool GUIWindow_MM6House::goBack() {
    current_npc_text.clear();
    if (_arcomageMenu) {
        _arcomageMenu = false;
        clearOptionButtons();
        showServiceButtons();
        return true;
    }
    if (_membershipOffer || _teacherOffer || _bountyShown || _joinOffer) {
        _membershipOffer.reset();
        _teacherOffer.reset();
        _bountyShown = false;
        _joinOffer = false;
        refreshTopics();
        return true;
    }
    if (_selected == -1 || _residents.size() == 1) // MM6 leaves a house of one person, and stays in one whose only resident was hired.
        return false;
    _selected = -1;
    clearOptionButtons();
    showResidentButtons();
    return true;
}

void GUIWindow_MM6House::confirmExit() {
    if (!isExitSelected() || uGameState == GAME_STATE_CHANGE_LOCATION)
        return;
    startMapTransition(mm6::houseExitDestination(_house.exit));
    pAudioPlayer->playUISound(SOUND_StartMainChoice02); // After the transition, which stops every sound.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
}

void GUIWindow_MM6House::stopRoomMovieLoop() {
    if (_roomMovieEnd)
        return;
    const int64_t length = mm6::roomMovieLength(pMediaPlayer->houseMoviePayload(_roomMovie));
    const int64_t played = platform->tickCount() - _roomMovieStart;
    _roomMovieEnd = _roomMovieStart + (length ? (played / length + 1) * length : 0);
}

std::optional<HouseId> GUIWindow_MM6House::roomAfterMovie() const {
    if (!_roomMovieEnd || platform->tickCount() < *_roomMovieEnd)
        return std::nullopt;
    if (std::optional<int> next = mm6::roomAfterMovie(std::to_underlying(houseId())))
        return static_cast<HouseId>(*next);
    return std::nullopt;
}

bool GUIWindow_MM6House::isProprietorSelected() const {
    return _selected != -1 && !_residents[_selected].npc && !_residents[_selected].exit;
}

void GUIWindow_MM6House::clearOptionButtons() {
    for (GUIButton *button : _optionButtons)
        button->Release();
    _optionButtons.clear();
}

bool GUIWindow_MM6House::isExitSelected() const {
    return _selected != -1 && _residents[_selected].exit;
}

Color GUIWindow_MM6House::optionFocusColor() const {
    if (!isProprietorSelected() || _house.family == mm6::HouseServiceFamily::Shop || _house.type == HOUSE_TYPE_TRAINING_GROUND)
        return colorTable.Sunflower;
    return colorTable.PaleCanary;
}

std::string GUIWindow_MM6House::teacherLabel(bool *approved) const {
    *approved = false;
    if (!pParty->hasActiveCharacter())
        return {};
    const Character &character = pParty->activeCharacter();
    const Skill skill = teacherSkill(*_teacherOffer);
    const bool master = *_teacherOffer % 2;
    const CombinedSkillValue value = character.pActiveSkills[skill];
    if (!character.CanAct())
        return pNPCTopics[263].pText; // "Not in your condition!"
    if (!value.level())
        return pNPCTopics[261].pText; // "You must know the skill before you can become an expert in it!"
    if (value.mastery() >= (master ? MASTERY_MASTER : MASTERY_EXPERT))
        return pNPCTopics[master ? 265 : 264].pText; // "You are already a master in this skill." or an expert.
    if (master && value.mastery() < MASTERY_EXPERT)
        return pNPCTopics[262].pText; // "You must first be an expert in the skill before you can become a master."
    const std::optional<int> price = teacherPrice(character, *_teacherOffer);
    if (!price)
        return pNPCTopics[260].pText; // "You don't meet the requirements, and cannot be taught until you do."
    if (*price > pParty->GetGold())
        return pNPCTopics[259].pText; // "You don't have enough gold!"
    *approved = true;
    return localization->format(LSTR_BECOME_S_IN_S_FOR_LU_GOLD, localization->str(master ? LSTR_MASTER : LSTR_EXPERT), localization->skillName(skill), *price);
}

std::string GUIWindow_MM6House::membershipLabel() const {
    if (!pParty->hasActiveCharacter())
        return {};
    const Character &character = pParty->activeCharacter();
    if (!character.CanAct())
        return pNPCTopics[263].pText; // "Not in your condition!"
    if (character._achievedAwardsBits[membershipAward(*_membershipOffer)])
        return pNPCTopics[136].pText; // "You're already a member of this guild."
    if (pParty->GetGold() < kMembershipPrices[*_membershipOffer])
        return pNPCTopics[259].pText; // "You don't have enough gold!"
    return pNPCTopics[154 + *_membershipOffer].pText; // "Join the Elemental Guild for 100 gold" and on.
}

void GUIWindow_MM6House::showResidentButtons() {
    for (size_t i = 0; i < _residents.size(); ++i) {
        const std::string label = _residents[i].exit ? exitLabel(static_cast<MapId>(_house.exit.map))
                                                     : localization->format(LSTR_CONVERSE_WITH_S, _residents[i].name);
        _optionButtons.push_back(CreateButton(fmt::format("House_Npc{}", i), portraitPosition(_residents.size(), i), {62, 72},
                                              BUTTON_TYPE_NORMAL, 0, UIMSG_ClickHouseNPCPortrait, i, INPUT_ACTION_INVALID, label));
    }
}

void GUIWindow_MM6House::showExitButtons() {
    const std::string label = exitLabel(static_cast<MapId>(_house.exit.map));
    _optionButtons.push_back(CreateButton("HouseExit_Cancel", {566, 313}, {74, 32}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0,
                                          INPUT_ACTION_TRANSITION_NO, localization->str(LSTR_MM6_CANCEL), {assets->getIcon("buttesc2")}));
    _optionButtons.push_back(CreateButton("HouseExit_Yes", {486, 313}, {74, 32}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseTransitionConfirmation, 1,
                                          INPUT_ACTION_TRANSITION_YES, label, {assets->getIcon("buttyes2")}));
    _optionButtons.push_back(CreateButton("HouseExit_Portrait", kSelectedPortrait, {62, 72}, BUTTON_TYPE_NORMAL, 0,
                                          UIMSG_HouseTransitionConfirmation, 1, INPUT_ACTION_INTERACT, label));
    _optionButtons.push_back(CreateButton("HouseExit_Room", {8, 8}, {459, 343}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseTransitionConfirmation, 1,
                                          INPUT_ACTION_TRANSITION_YES, label));
}

void GUIWindow_MM6House::drawResidents() {
    const int screenHeight = render->GetRenderDimensions().h;
    for (size_t i = 0; i < _residents.size(); ++i) {
        const Resident &resident = _residents[i];
        render->DrawQuad2D(resident.icon, portraitPosition(_residents.size(), i));
        if (_residents.size() >= 4)
            continue;
        std::string label = resident.npc ? resident.npc->name : resident.title;
        if (resident.exit)
            label = pMapTable->pInfos[static_cast<MapId>(_house.exit.map)].name;
        DrawTitleText(assets->pFontCreate.get(), kOptionTextX, 108 + 94 * static_cast<int>(i), colorTable.EasternBlue, label, 3,
                      Recti(0, 0, kPanelTextRight, screenHeight));
    }
}

void GUIWindow_MM6House::drawExit() {
    const MapId map = static_cast<MapId>(_house.exit.map);
    const std::string &mapName = pMapTable->pInfos[map].name;
    render->DrawQuad2D(_residents[_selected].icon, kSelectedPortrait);
    render->DrawQuad2D(assets->getIcon("buttesc1"), {566, 313});
    render->DrawQuad2D(assets->getIcon("buttyes1"), {486, 313});
    DrawTitleText(assets->pFontCreate.get(), 0, 2, colorTable.White, mapName, 3, Recti(493, 0, 126, render->GetRenderDimensions().h));

    const Recti sidePanel(SIDE_TEXT_BOX_POS_X, 0, SIDE_TEXT_BOX_WIDTH, render->GetRenderDimensions().h);
    const std::string &transition = pTransitionStrings[std::to_underlying(map)]; // The original looks trans.txt up by map, not by house.
    const std::string text = transition.empty() ? exitLabel(map) : transition;
    const int y = (212 - assets->pFontCreate->CalcTextHeight(text, sidePanel.w, 0)) / 2 + 101;
    DrawTitleText(assets->pFontCreate.get(), 0, y, colorTable.White, text, 3, sidePanel);
}

void GUIWindow_MM6House::showServiceButtons() {
    _focusedOption = 0;
    const size_t count = _arcomageMenu ? (std::to_underlying(houseId()) == 92 ? 3 : 2) : _services.size();
    for (size_t i = 0; i < count; ++i)
        _optionButtons.push_back(CreateButton(fmt::format("HouseDialogue_Option{}", i), {480, 146 + 30 * static_cast<int>(i)}, {139, 29},
                                              BUTTON_TYPE_NORMAL, 0, UIMSG_SelectProprietorDialogueOption, i));
}

void GUIWindow_MM6House::updateBankTransfer() {
    if (!_bankTransfer)
        return;
    const bool deposit = *_bankTransfer == mm6::HouseServiceOption::Deposit;
    if (keyboard_input_status == WINDOW_INPUT_IN_PROGRESS) {
        const std::string &typed = keyboardInputHandler->GetTextInput();
        drawPanelText(fmt::format("{}\n{}", localization->str(mm6::houseServiceOptionLabel(*_bankTransfer)), localization->str(LSTR_MM6_HOW_MUCH)), 146, colorTable.PaleCanary);
        drawPanelText(typed, 186, colorTable.White);
        DrawFlashingInputCursor(assets->pFontArrus->GetLineWidth(typed) / 2 + 80, 185, assets->pFontArrus.get(),
                                Recti(kOptionTextX, 0, kOptionTextWidth, render->GetRenderDimensions().h));
        return;
    }
    if (keyboard_input_status == WINDOW_INPUT_CONFIRMED) {
        int amount = std::strtol(keyboardInputHandler->GetTextInput().c_str(), nullptr, 10);
        const int available = deposit ? pParty->GetGold() : pParty->GetBankGold();
        if (amount > available) {
            mm6PlayHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
            amount = available;
        }
        if (amount > 0 && deposit) {
            _transactionPerformed = true;
            pParty->TakeGold(amount);
            pParty->AddBankGold(amount);
            if (pParty->hasActiveCharacter())
                pParty->activeCharacter().playReaction(SPEECH_BANK_DEPOSIT);
        } else if (amount > 0) {
            _transactionPerformed = true;
            pParty->TakeBankGold(amount);
            pParty->AddGold(amount);
        }
    }
    keyboard_input_status = WINDOW_INPUT_NONE;
    _bankTransfer.reset();
}

void GUIWindow_MM6House::healActiveCharacter() {
    if (!pParty->hasActiveCharacter())
        return;
    Character &character = pParty->activeCharacter();
    const int house = std::to_underlying(houseId());
    if (!mm6::templeOffersHeal(house, character))
        return;
    const int price = mm6::templeHealPrice(character, _house.value.value_or(0));
    if (pParty->GetGold() < price) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
        return;
    }
    pParty->TakeGold(price);
    mm6::templeHeal(house, &character);
    pAudioPlayer->playExclusiveSound(SOUND_heal);
    character.playReaction(SPEECH_TEMPLE_HEAL);
}

void GUIWindow_MM6House::donate() {
    if (!pParty->hasActiveCharacter())
        return;
    const int price = _house.value.value_or(0);
    if (pParty->GetGold() < price) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
        return;
    }
    pParty->TakeGold(price);
    if (pParty->mm6Reputation < 200)
        pParty->mm6Reputation = std::min(pParty->mm6Reputation + 200, 200);
    const int day = pParty->GetPlayingTime().toDays() % 28;
    uint8_t &donations = _donationCounts[pParty->activeCharacterIndex()];
    if (donations == day % 7)
        mm6::applyTempleDonationBlessings(pParty, mm6::effectiveReputation(pParty->mm6Reputation, CheckHiredNPCSpeciality), day % 7 + 1);
    ++donations;
    if (houseId() == static_cast<HouseId>(78) && pParty->mm6Reputation > -800)
        pParty->mm6Reputation -= 200; // Temple Baa.
    pParty->activeCharacter().playReaction(SPEECH_TEMPLE_DONATE);
    engine->_statusBar->setEvent(LSTR_THANK_YOU);
}

void GUIWindow_MM6House::rentRoom() {
    if (!pParty->hasActiveCharacter())
        return;
    const int price = mm6::tavernRoomPrice(_house.value.value_or(0), mm6::merchantPercent(pParty->activeCharacter()));
    if (pParty->GetGold() < price) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
        return;
    }
    pParty->TakeGold(price);
    mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_RENT_ROOM);
    pMediaPlayer->Unload();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_RentRoom, std::to_underlying(houseId()), 1);
    window_SpeakInHouse = nullptr; // Destroys this window.
}

void GUIWindow_MM6House::fillPacks() {
    if (!pParty->hasActiveCharacter())
        return;
    const float value = _house.value.value_or(0);
    if (pParty->GetFood() >= value) {
        engine->_statusBar->setEvent(LSTR_YOUR_PACKS_ARE_ALREADY_FULL);
        pParty->activeCharacter().playReaction(SPEECH_PACKS_FULL);
        return;
    }
    const int price = mm6::tavernFoodPrice(value, mm6::merchantPercent(pParty->activeCharacter()));
    if (pParty->GetGold() < price) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
        return;
    }
    pParty->TakeGold(price);
    pParty->SetFood(static_cast<int>(value));
    mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_BUY_FOOD);
}

void GUIWindow_MM6House::haveDrink() {
    if (!pParty->hasActiveCharacter())
        return;
    if (pParty->GetGold() < 1) {
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
        return;
    }
    Character &character = pParty->activeCharacter();
    pParty->TakeGold(1);
    engine->_statusBar->setEvent(LSTR_HIC);
    mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_BUY_FOOD);
    pParty->mm6TavernDrinks[std::to_underlying(houseId()) - mm6::kFirstTavern] = true;
    current_npc_text.clear(); // A drink hides the tip.
    if (grng->random(2) == 1) {
        character.playReaction(SPEECH_TAVERN_GOT_DRUNK);
        if (grng->random(3) == 1)
            character.conditions.set(CONDITION_DRUNK, pParty->GetPlayingTime());
        return;
    }
    if (grng->random(4) == 1) {
        const Attribute stat = static_cast<Attribute>(grng->random(7)); // Might to Luck.
        character._statBonuses[stat] += grng->random(6) + 5;
    }
    character.playReaction(SPEECH_TAVERN_DRINK);
}

void GUIWindow_MM6House::tipBarkeep() {
    const int tavern = std::to_underlying(houseId()) - mm6::kFirstTavern;
    if (!pParty->mm6TavernDrinks[tavern]) {
        engine->_statusBar->setEvent(LSTR_HAVE_A_DRINK_FIRST);
        return;
    }
    if (pParty->GetGold() < 1) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        mm6PlayHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
        return;
    }
    pParty->TakeGold(1);
    int &tip = pParty->mm6TavernTips[tavern];
    if (!tip) {
        const std::vector<int> regions = mm6::tavernNewsRegions(engine->resources()->eventsData("npcnews.txt").str());
        const auto [first, count] = mm6::tavernTipNews(regions, newsRegion());
        tip = first + grng->random(count);
        if (pParty->hasActiveCharacter())
            pParty->activeCharacter().playReaction(SPEECH_TAVERN_TIP);
    }
    current_npc_text = tip ? pNPCStats->pCatchPhrases[tip + 1] : std::string(); // MM6 shows nothing for the first entry, which is New Sorpigal's.
}

std::string GUIWindow_MM6House::serviceLabel(int index) const {
    if (_arcomageMenu) {
        if (index == 0)
            return "Play Arcomage";
        if (index == 1)
            return "Championship";
        return pParty->magisterRingClaimed ? "Reward chest (claimed)" :
            mm6::isArcomageChampion(pParty->mm6ArcomageWins) ? "Reward chest (unlocked)" : "Reward chest (locked)";
    }
    if (_services[index] == mm6::HouseServiceOption::Arcomage)
        return "Arcomage";
    const mm6::HouseServiceOption option = _services[index];
    if (option == mm6::HouseServiceOption::Train)
        return pParty->hasActiveCharacter() ? mm6::trainingLabel(std::to_underlying(houseId()), pParty->activeCharacter(), _house.value.value_or(0)) : std::string();
    if (option == mm6::HouseServiceOption::RentRoom || option == mm6::HouseServiceOption::FillPacks) {
        if (!pParty->hasActiveCharacter())
            return {};
        const float value = _house.value.value_or(0);
        const int merchant = mm6::merchantPercent(pParty->activeCharacter());
        if (option == mm6::HouseServiceOption::RentRoom)
            return localization->format(mm6::houseServiceOptionLabel(option), mm6::tavernRoomPrice(value, merchant));
        return localization->format(mm6::houseServiceOptionLabel(option), static_cast<int>(value), mm6::tavernFoodPrice(value, merchant));
    }
    if (option != mm6::HouseServiceOption::TempleHeal)
        return localization->str(mm6::houseServiceOptionLabel(option));
    if (!pParty->hasActiveCharacter() || !mm6::templeOffersHeal(std::to_underlying(houseId()), pParty->activeCharacter()))
        return {};
    const int price = mm6::templeHealPrice(pParty->activeCharacter(), _house.value.value_or(0));
    return fmt::format("{} {} {}", localization->str(mm6::houseServiceOptionLabel(option)), price, localization->str(LSTR_GOLD));
}

int GUIWindow_MM6House::stackedMenuTop() const {
    return 146;
}

bool GUIWindow_MM6House::menuNeedsActingCharacter() const {
    return isProprietorSelected() && (_house.type == HOUSE_TYPE_TAVERN || _house.type == HOUSE_TYPE_TRAINING_GROUND);
}

bool GUIWindow_MM6House::turnsAwayActiveCharacter() const {
    return menuNeedsActingCharacter() && pParty->hasActiveCharacter() && !pParty->activeCharacter().CanAct();
}

int GUIWindow_MM6House::panelTextHeight(std::string_view text) {
    return mm6TextHeight(assets->pFontArrus.get(), text, kOptionTextWidth);
}

void GUIWindow_MM6House::drawPanelText(std::string_view text, int y, Color color) {
    DrawTitleText(assets->pFontArrus.get(), 0, y, color, text, 3, Recti(kOptionTextX, 0, kOptionTextWidth, render->GetRenderDimensions().h));
}

void GUIWindow_MM6House::drawOptionLabels(const std::vector<std::string> &labels) {
    GUIFont *font = assets->pFontArrus.get();
    std::vector<int> heights;
    int total = 0;
    int shown = 0;
    for (const std::string &label : labels) {
        heights.push_back(panelTextHeight(label));
        total += heights.back();
        shown += !label.empty();
    }

    const bool proprietor = isProprietorSelected();
    const bool stacked = proprietor && (_house.type == HOUSE_TYPE_TAVERN || _house.family == mm6::HouseServiceFamily::Transport);
    const bool fixed = proprietor && _house.type == HOUSE_TYPE_BANK; // The bank leaves its lines where it created their buttons.
    int spacing = 0;
    int y = 0;
    if (stacked) {
        y = stackedMenuTop();
        spacing = font->GetHeight() - 3;
        if (_house.type == HOUSE_TYPE_TAVERN && shown > 1)
            spacing = std::max(0, std::min(spacing, (kExitPicture.y - 2 - y - total) / (shown - 1)));
    } else if (proprietor && _house.type == HOUSE_TYPE_TRAINING_GROUND && shown == 1) {
        y = (212 - total) / 2 + 101;
    } else if (shown > 0) {
        const bool skillCostLine = _house.family == mm6::HouseServiceFamily::MagicGuild || _house.type == HOUSE_TYPE_MERCENARY_GUILD ||
                                   _house.type == HOUSE_TYPE_SHADOW_GUILD;
        const bool guild = proprietor && skillCostLine; // Leaves room for the skill cost line.
        const int area = guild ? 149 : 174;
        int base = guild ? 162 : 138;
        if (proprietor && _house.type == HOUSE_TYPE_GENERAL_STORE)
            base = 130;
        spacing = std::min((area - total) / shown, 32);
        y = (area - shown * spacing - total) / 2 - spacing / 2 + base;
    }

    for (size_t i = 0; i < labels.size(); ++i) {
        GUIButton *button = _optionButtons[i];
        if (labels[i].empty()) {
            button->rect.h = 0;
            continue;
        }
        button->label = labels[i];
        const Color color = static_cast<int>(i) == _focusedOption ? optionFocusColor() : colorTable.White;
        if (fixed) {
            drawPanelText(labels[i], button->rect.y, color);
            continue;
        }
        if (stacked) {
            button->rect.y = y;
            y += heights[i] + spacing;
        } else {
            y += spacing;
            button->rect.y = y;
            y += heights[i] - 1;
        }
        button->rect.h = heights[i];
        drawPanelText(labels[i], button->rect.y, color);
    }
}

bool mm6EnterHouse(HouseId requestedHouse) {
    int id = std::to_underlying(requestedHouse);
    const mm6::HouseServiceData *houses = nullptr;
    try {
        houses = &mm6::houseServiceData();
    } catch (const std::exception &e) {
        MM_WARNING("MM6 house {} refused: {}", id, e.what());
        engine->_statusBar->setEvent("This place is unavailable.");
        return false;
    }
    mm6::HouseEntryPlan entry = mm6::planHouseEntry(*houses, id);
    if (entry.kind != mm6::HouseEntryKind::TableBacked) {
        if (entry.kind == mm6::HouseEntryKind::Terminal) {
            engine->_statusBar->setEvent("This passage is unavailable.");
        } else {
            engine->_statusBar->setEvent("This place is unavailable.");
        }
        return false;
    }
    if (!mm6::isHouseOpen(entry.openHour, entry.closeHour, pParty->GetPlayingTime().toCivilTime().hour)) {
        const auto [open, openPm] = amPmHour(*entry.openHour);
        const auto [close, closePm] = amPmHour(*entry.closeHour);
        engine->_statusBar->setEvent(LSTR_THIS_PLACE_IS_OPEN_FROM_DS_TO_DS, open, localization->amPm(openPm), close, localization->amPm(closePm));
        if (pParty->hasActiveCharacter())
            pParty->activeCharacter().playReaction(SPEECH_STORE_CLOSED);
        return false;
    }
    const bool jailed = sendsToJail(houses->at(id));
    const HouseId houseId = jailed ? kJail : requestedHouse;
    if (jailed) {
        id = std::to_underlying(houseId);
        entry = mm6::planHouseEntry(*houses, id);
    }
    const mm6::HousePresentationState presentation = mm6::planHousePresentation(GameTitle::MM6, *houses, id);
    const auto [movie, loops] = roomMovie(houseId, presentation.videoName);
    const bool iconMissing = entry.proprietorIconName && engine->resources()->iconSize(*entry.proprietorIconName).isEmpty();
    if (iconMissing || !pMediaPlayer->hasHouseMoviePayload(movie)) {
        MM_WARNING("MM6 house {} refused: its room media is unavailable", id);
        engine->_statusBar->setEvent("This place is unavailable.");
        return false;
    }
    if (pMediaPlayer->IsMoviePlaying())
        return false;

    engine->_statusBar->clearAll();
    engine->_messageQueue->clear();
    current_npc_text.clear();
    houseNpcs.clear();
    currentHouseNpc = -1;
    uCurrentHouse_Animation = 0; // The MM7 jail sentinel in event dispatch must not remap this house.
    const bool showsExit = mm6::isHouseExitOffered(houses->at(id).exit, pParty->_questBits);
    if (!pMediaPlayer->tryOpenHouseMovie(movie, loops) && !presentation.proprietorIconName && !hasResidentNpc(houseId) && !showsExit && !jailed) {
        engine->_statusBar->setEvent("This place is unavailable.");
        return false;
    }
    jailedFrom = jailed ? requestedHouse : HOUSE_INVALID;
    if (jailed)
        serveJailSentence();
    playHouseEntrySound(houseId);
    if (id >= 204 && id <= 550 && pParty->hasActiveCharacter()) // MM6.exe 0x43C7A5, the residences.
        pParty->activeCharacter().playReaction(SPEECH_HELLO_HOUSE);
    return true;
}

void mm6CreateHouseUI(HouseId houseId) {
    if (houseId == jailedFrom)
        houseId = kJail;
    const mm6::HousePresentationState presentation =
        mm6::planHousePresentation(GameTitle::MM6, mm6::houseServiceData(), std::to_underlying(houseId));
    const mm6::HouseServiceRow &house = mm6::houseServiceData().at(std::to_underlying(houseId));
    const mm6::HouseServiceFamily family = house.family;
    if (family == mm6::HouseServiceFamily::Shop) {
        window_SpeakInHouse = std::make_unique<GUIWindow_MM6Shop>(houseId, presentation);
    } else if (family == mm6::HouseServiceFamily::MagicGuild) {
        window_SpeakInHouse = std::make_unique<GUIWindow_MM6Guild>(houseId, presentation);
    } else if (family == mm6::HouseServiceFamily::Transport) {
        window_SpeakInHouse = std::make_unique<GUIWindow_MM6Transport>(houseId, presentation);
    } else if (house.type == HOUSE_TYPE_MERCENARY_GUILD || house.type == HOUSE_TYPE_SHADOW_GUILD) {
        window_SpeakInHouse = std::make_unique<GUIWindow_MM6SkillGuild>(houseId, presentation);
    } else {
        window_SpeakInHouse = std::make_unique<GUIWindow_MM6House>(houseId, presentation);
    }
    window_SpeakInHouse->onHouseEntered();
}

void mm6SelectHouseTopic(DialogueId topic) {
    GUIWindow_MM6House *house = mm6HouseWindow();
    NPCData *npc = house->selectedNpc();
    if (npc && topic == DIALOGUE_WEEKDAY_TOPIC) {
        current_npc_text = mm6::streetNpcWeekdayText(*npc, pParty->uCurrentDayOfMonth);
        return;
    }
    if (npc && topic == DIALOGUE_NEWS) {
        current_npc_text = mm6::streetNpcNewsText(*npc);
        return;
    }
    if (npc && topic == DIALOGUE_MAGIC_GUILD_JOIN) {
        house->joinGuild();
        return;
    }
    if (npc && topic == DIALOGUE_MASTERY_TEACHER_LEARN) {
        house->learnFromTeacher();
        return;
    }
    if (npc && topic == DIALOGUE_13_hiring_related) {
        house->offerToJoin();
        return;
    }
    if (npc && topic == DIALOGUE_PROFESSION_DETAILS) {
        house->toggleJoinDetails();
        return;
    }
    if (npc && topic == DIALOGUE_HIRE_FIRE) {
        house->hireResident();
        return;
    }
    if (!npc || topic < DIALOGUE_SCRIPTED_LINE_1 || topic > DIALOGUE_SCRIPTED_LINE_6)
        return;
    const std::array<unsigned, 6> events = {npc->dialogue_1_evt_id, npc->dialogue_2_evt_id, npc->dialogue_3_evt_id,
                                            npc->dialogue_4_evt_id, npc->dialogue_5_evt_id, npc->dialogue_6_evt_id};
    const int event = events[std::to_underlying(topic) - std::to_underlying(DIALOGUE_SCRIPTED_LINE_1)];
    if (event >= kFirstMembershipTopic && event < kFirstMembershipTopic + static_cast<int>(kMembershipPrices.size())) { // MM6.exe answers these topics itself.
        house->offerGuildMembership(event - kFirstMembershipTopic);
        return;
    }
    if (event >= kFirstTeacherTopic && event <= kLastTeacherTopic) {
        house->offerTeacherTraining(event);
        return;
    }
    if (event == kBountyHuntTopic) {
        house->huntBounty();
        return;
    }
    if (event == mm6::SEER_PILGRIMAGE_TOPIC) {
        current_npc_text = mm6::seerPilgrimage(*pParty);
        return;
    }
    if (event == mm6::SEER_LOST_ITEM_TOPIC) {
        current_npc_text = mm6::seerReturnLostItem(*pParty, pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1);
        return;
    }
    handleScriptedNPCTopicSelection(topic, npc);
    if (GUIWindow_MM6House *house = mm6HouseWindow())
        house->refreshTopics(); // The event may have closed the house.
}

GUIWindow_MM6House *mm6HouseWindow() {
    if (engine->gameTitle() != GameTitle::MM6)
        return nullptr;
    return dynamic_cast<GUIWindow_MM6House *>(window_SpeakInHouse.get());
}

void mm6UpdateHouseRoom() {
    GUIWindow_MM6House *house = mm6HouseWindow();
    if (!house || uGameState == GAME_STATE_CHANGE_LOCATION)
        return;
    const std::optional<HouseId> next = house->roomAfterMovie();
    if (!next)
        return;

    const int yaw = pParty->_viewYaw; // Closing a house turns the party around with flip_on_exit, and it stays inside.
    pMediaPlayer->Unload();
    if (!mm6EnterHouse(*next)) {
        window_SpeakInHouse = nullptr;
        current_screen_type = SCREEN_GAME;
        return;
    }
    mm6CreateHouseUI(*next);
    pParty->_viewYaw = yaw;
    pCamera3D->_viewYaw = yaw;
}

void mm6OnNpcMoved() {
    GUIWindow_MM6House *house = mm6HouseWindow();
    if (house && mm6::npcMoveStopsRoomLoop(std::to_underlying(house->houseId())))
        house->stopRoomMovieLoop();
}

SoundId mm6PlayHouseSound(HouseId houseId, HouseSoundType type) {
    const mm6::HouseServiceRow &house = mm6::houseServiceData().at(std::to_underlying(houseId));
    if (!house.room.room || !house.room.room->soundGroup)
        return SOUND_Invalid;
    const SoundId sound = static_cast<SoundId>(30000 + 100 * house.room.room->soundGroup + std::to_underlying(type));
    pAudioPlayer->playHouseSound(sound, true);
    return sound;
}
