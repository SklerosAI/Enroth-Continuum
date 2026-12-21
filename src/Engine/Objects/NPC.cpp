#include "Engine/Objects/NPC.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MM6ItemUse.h"
#include "Engine/Party.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"

bool CheckPortretAgainstSex(int portret_num, int sex);

// All conditions for alive character excluding zombie
static const Segment<Condition> standardConditionsExcludeDead = {CONDITION_CURSED, CONDITION_UNCONSCIOUS};

// All conditions including dead character ones, but still excluding zombie
static const Segment<Condition> standardConditionsIncludeDead = {CONDITION_CURSED, CONDITION_ERADICATED};

mm6::NpcAddress mm6::resolveNpcAddress(int npcId, const NPCStats &stats, std::size_t followerCount) {
    if (npcId < 0) {
        std::size_t index = static_cast<std::size_t>(-static_cast<std::int64_t>(npcId) - 1);
        if (index >= followerCount)
            throw std::out_of_range("MM6 follower NPC id exceeds the roster");
        return {NpcAddressKind::Follower, index};
    }
    if (static_cast<std::size_t>(npcId) < stats.pNPCData.size())
        return {NpcAddressKind::Table, static_cast<std::size_t>(npcId)};
    if (npcId >= 5000 && static_cast<std::size_t>(npcId - 5000) < stats.pAdditionalNPC.size())
        return {NpcAddressKind::Generated, static_cast<std::size_t>(npcId - 5000)};
    throw std::out_of_range("MM6 NPC id exceeds the NPC arrays");
}

// Native443AE2 separates the authored table, the invalid gap and the5000-based pointer arm.
// The latter has no generated-record owner in an MM8 session. Never borrow the sibling's scratch bank.
static size_t mm8NpcTableIndex(int npcId) {
    if (!pNPCStats || pNPCStats->pNPCData.size() != MM8NpcBacking::npcCount ||
        pNPCStats->uNumNewNPCs != MM8NpcBacking::npcCount)
        throw std::out_of_range("MM8 NPC lookup requires its native551-row table");
    if (npcId >= 5000)
        throw std::out_of_range("MM8 generated NPC link has no owned generated-record source");
    if (npcId < 0 || static_cast<size_t>(npcId) >= MM8NpcBacking::npcCount)
        throw std::out_of_range("MM8 NPC link is outside the authored and generated namespaces");
    return static_cast<size_t>(npcId);
}

NPCData *getNPCData(int npcId) {
    if (engine && engine->gameTitle() == GameTitle::MM8) {
        const size_t index = mm8NpcTableIndex(npcId);
        return &pNPCStats->pNPCData.at(index);
    }
    if (engine && engine->gameTitle() == GameTitle::MM6) {
        if (npcId < 0) {
            FlatHirelings buf;
            buf.Prepare();
            return buf.Get(mm6::resolveNpcAddress(npcId, *pNPCStats, buf.Size()).index);
        }
        mm6::NpcAddress address = mm6::resolveNpcAddress(npcId, *pNPCStats, 0);
        return address.kind == mm6::NpcAddressKind::Table
            ? &pNPCStats->pNPCData[address.index] : &pNPCStats->pAdditionalNPC[address.index];
    }
    if (npcId >= 0) {
        if (npcId < 5000) {
            if (npcId >= 501) {
                MM_WARNING("NPC id exceeds MAX_DATA!");
            }
            return &pNPCStats->pNPCData[npcId];
        } else {
            return &pNPCStats->pAdditionalNPC[npcId - 5000];
        }
    } else {
        FlatHirelings buf;
        buf.Prepare();

        return buf.Get(std::abs(npcId) - 1);
    }
}

//----- (00476387) --------------------------------------------------------
bool PartyHasDragon() { return pNPCStats->pNPCData[57].Hired(); }

//----- (00476395) --------------------------------------------------------
// 0x26 Wizard eye at skill level 2
bool CheckHiredNPCSpeciality(NpcProfession prof) {
    if (engine && engine->gameTitle() == GameTitle::MM8)
        return false; // MM8 NPC_HIRED records roster/Inn registration, not a paid follower profession.
    if (isHirelingsBlockedOnMap(engine->gameTitle(), engine->_currentLoadedMapId))
        return false;

    for (unsigned i = 0; i < pNPCStats->uNumNewNPCs; ++i) {
        if (pNPCStats->pNPCData[i].profession == prof &&
            (pNPCStats->pNPCData[i].flags & NPC_HIRED)) {
            return true;
        }
    }
    return pParty->pHirelings[0].profession == prof
        || pParty->pHirelings[1].profession == prof;
}

NpcType getNPCType(int npcId) {
    if (engine && engine->gameTitle() == GameTitle::MM8) {
        (void) mm8NpcTableIndex(npcId);
        return NPC_TYPE_QUEST; // MM8 roster registration does not create a paid follower profession.
    }
    if (engine && engine->gameTitle() == GameTitle::MM6) {
        if (npcId >= 0)
            return mm6::resolveNpcAddress(npcId, *pNPCStats, 0).kind == mm6::NpcAddressKind::Table
                ? NPC_TYPE_QUEST : NPC_TYPE_HIREABLE;
        FlatHirelings buf;
        buf.Prepare();
        return buf.IsFollower(mm6::resolveNpcAddress(npcId, *pNPCStats, buf.Size()).index)
            ? NPC_TYPE_QUEST : NPC_TYPE_HIREABLE;
    }
    if (npcId >= 0) {
        if (npcId < 5000) {
            return NPC_TYPE_QUEST;
        }
        return NPC_TYPE_HIREABLE;
    }

    FlatHirelings buf;
    buf.Prepare();

    return buf.IsFollower(std::abs(npcId) - 1) ? NPC_TYPE_QUEST : NPC_TYPE_HIREABLE;
}

//----- (00445308) --------------------------------------------------------
const std::string &GetProfessionActionText(NpcProfession prof) {
    switch (prof) {
    case NPC_PROFESSION_HEALER:
    case NPC_PROFESSION_EXPERT_HEALER:
    case NPC_PROFESSION_MASTER_HEALER:
    case NPC_PROFESSION_COOK:
    case NPC_PROFESSION_CHEF:
    case NPC_PROFESSION_WIND_MASTER:
    case NPC_PROFESSION_WATER_MASTER:
    case NPC_PROFESSION_GATE_MASTER:
    case NPC_PROFESSION_CHAPLAIN:
    case NPC_PROFESSION_PIPER:
    case NPC_PROFESSION_FALLEN_WIZARD:
        return pNPCStats->pProfessions[prof].pActionText;
    default:
        // TODO(captainurist): This looks broken.
        // pNPCTopics[407].pTopic = "Mind Guild Membership"
        // pNPCTopics[407].pText = "With Expert Air Magic you can learn all of the Expert spells for this element...."
        // Double broken!
        return pNPCTopics[407].pTopic;
    }
}

//----- (004BB756) --------------------------------------------------------
int UseNPCSkill(NpcProfession profession, int id) {
    switch (profession) {
        case NPC_PROFESSION_HEALER: {
            for (Character &player : pParty->pCharacters) {
                player.health = player.GetMaxHealth();
                player.playReaction(SPEECH_TEMPLE_HEAL);
            }
            pAudioPlayer->playExclusiveSound(SOUND_heal);
        } break;

        case NPC_PROFESSION_EXPERT_HEALER: {
            for (Character &player : pParty->pCharacters) {
                player.health = player.GetMaxHealth();
                for (Condition condition : standardConditionsExcludeDead) {
                    player.conditions.reset(condition);
                }
                player.playReaction(SPEECH_TEMPLE_HEAL);
            }
            pAudioPlayer->playExclusiveSound(SOUND_heal);
        } break;

        case NPC_PROFESSION_MASTER_HEALER: {
            for (Character &player : pParty->pCharacters) {
                player.health = player.GetMaxHealth();
                for (Condition condition : standardConditionsIncludeDead) {
                    // Master healer heals all except Eradicated and zombie
                    if (condition != CONDITION_ERADICATED) {
                        player.conditions.reset(condition);
                    }
                }
                player.playReaction(SPEECH_TEMPLE_HEAL);
            }
            pAudioPlayer->playExclusiveSound(SOUND_heal);
        } break;

        case NPC_PROFESSION_COOK: {
            if (pParty->GetFood() >= 14) {
                return 1;
            }

            pParty->GiveFood(1);
        } break;

        case NPC_PROFESSION_CHEF: {
            if (pParty->GetFood() >= 14) {
                return 1;
            }

            if (pParty->GetFood() == 13) {
                pParty->GiveFood(1);
            } else {
                pParty->GiveFood(2);
            }
        } break;

        case NPC_PROFESSION_WIND_MASTER: {
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                engine->_statusBar->setEvent(LSTR_CAN_NOT_CAST_FLY_INDOORS);
                pAudioPlayer->playUISound(INTERFACE_SOUND_FIZZLE);
            } else {
                // Spell power was changed to 0 because it does not have meaning for this buff
                pParty->pPartyBuffs[PARTY_BUFF_FLY]
                    .Apply(pParty->GetPlayingTime() + Duration::fromHours(2), MASTERY_MASTER, 0, 0, -1);
                // Mark buff as GM because NPC buff does not drain mana
                pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM = true;
                pAudioPlayer->playSpellSound(SPELL_AIR_FLY, false, SOUND_MODE_UI);
            }
        } break;

        case NPC_PROFESSION_WATER_MASTER: {
            pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK]
                .Apply(pParty->GetPlayingTime() + Duration::fromHours(3), MASTERY_MASTER, 0, 0, -1);
            // Mark buff as GM because NPC buff does not drain mana
            pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].isGM = true;
            pAudioPlayer->playSpellSound(SPELL_WATER_WATER_WALK, false, SOUND_MODE_UI);
        } break;

        case NPC_PROFESSION_GATE_MASTER: {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
            engine->_messageQueue->addMessageNextFrame(UIMSG_OnCastTownPortal, Pid(OBJECT_Character, pParty->pCharacters.size() + id).packed(), 0);
        } break;

        case NPC_PROFESSION_CHAPLAIN: // The Acolyte in MM6.
            if (engine->gameTitle() == GameTitle::MM6) {
                mm6::castHirelingBuff(mm6::SPELL_BLESS);
            } else {
                pushNPCSpell(SPELL_SPIRIT_BLESS);
            }
            break;
        case NPC_PROFESSION_PIPER:
            if (engine->gameTitle() == GameTitle::MM6) {
                mm6::castHirelingBuff(mm6::SPELL_HEROISM);
            } else {
                pushNPCSpell(SPELL_SPIRIT_HEROISM);
            }
            break;
        case NPC_PROFESSION_FALLEN_WIZARD:
            pushNPCSpell(SPELL_LIGHT_HOUR_OF_POWER);
            break;

        case NPC_PROFESSION_TEACHER:
        case NPC_PROFESSION_INSTRUCTOR:
        case NPC_PROFESSION_ARMS_MASTER:
        case NPC_PROFESSION_WEAPONS_MASTER:
        case NPC_PROFESSION_APPRENTICE:
        case NPC_PROFESSION_MYSTIC:
        case NPC_PROFESSION_SPELL_MASTER:
        case NPC_PROFESSION_TRADER:
        case NPC_PROFESSION_MERCHANT:
        case NPC_PROFESSION_SCOUT:
        case NPC_PROFESSION_HERBALIST:
        case NPC_PROFESSION_APOTHECARY:
        case NPC_PROFESSION_TINKER:
        case NPC_PROFESSION_LOCKSMITH:
        case NPC_PROFESSION_FOOL:
        case NPC_PROFESSION_CHIMNEY_SWEEP:
        case NPC_PROFESSION_PORTER:
        case NPC_PROFESSION_QUARTER_MASTER:
        case NPC_PROFESSION_FACTOR:
        case NPC_PROFESSION_BANKER:
        case NPC_PROFESSION_HORSEMAN:
        case NPC_PROFESSION_BARD:
        case NPC_PROFESSION_ENCHANTER:
        case NPC_PROFESSION_CARTOGRAPHER:
        case NPC_PROFESSION_EXPLORER:
        case NPC_PROFESSION_PIRATE:
        case NPC_PROFESSION_SQUIRE:
        case NPC_PROFESSION_PSYCHIC:
        case NPC_PROFESSION_GYPSY:
        case NPC_PROFESSION_DIPLOMAT:
        case NPC_PROFESSION_DUPER:
        case NPC_PROFESSION_BURGLAR:
        case NPC_PROFESSION_ACOLYTE:
        case NPC_PROFESSION_INITIATE:
        case NPC_PROFESSION_PRELATE:
        case NPC_PROFESSION_MONK:
        case NPC_PROFESSION_SAGE:
        case NPC_PROFESSION_HUNTER:
            break;

        default:
            assert(false && "Invalid enum value");
    }
    return 0;
}

std::vector<std::uint16_t> mm6::collectFollowerIndices(const NPCData &first, const NPCData &second,
                                                       const NPCStats &stats) {
    if (stats.uNumNewNPCs < 0 || static_cast<size_t>(stats.uNumNewNPCs) > stats.pNPCData.size())
        throw std::out_of_range("MM6 active NPC count exceeds the NPC table");

    std::vector<std::uint16_t> result;
    result.reserve(2 + stats.uNumNewNPCs);
    if (!first.name.empty())
        result.push_back(0);
    if (!second.name.empty())
        result.push_back(1);

    for (size_t i = 0; i < stats.uNumNewNPCs; ++i) {
        const NPCData &npc = stats.pNPCData[i];
        if (!(npc.flags & NPC_HIRED))
            continue;
        if (npc.name.empty())
            throw std::invalid_argument("MM6 hired NPC table row has no name");
        if (npc.name != first.name && npc.name != second.name)
            result.push_back(static_cast<std::uint16_t>(i + 2));
    }
    return result;
}

void FlatHirelings::Prepare() {
    count = 0;
    mm6Roster = engine && engine->gameTitle() == GameTitle::MM6;
    if (engine && engine->gameTitle() == GameTitle::MM8)
        return; // Native table rows can exceed the legacy byte-sized follower indexes.
    if (mm6Roster) {
        std::vector<std::uint16_t> roster = mm6::collectFollowerIndices(
            pParty->pHirelings[0], pParty->pHirelings[1], *pNPCStats);
        std::copy(roster.begin(), roster.end(), mm6Ids.begin());
        count = roster.size();
        return;
    }

    for (size_t i = 0; i < 2; ++i)
        if (!pParty->pHirelings[i].name.empty())
            ids[count++] = i;

    for (size_t i = 0; i < pNPCStats->uNumNewNPCs; ++i) {
        NPCData *npc = &pNPCStats->pNPCData[i];
        if (npc->Hired()) {
            assert(!npc->name.empty()); // Important for the checks below.

            if (npc->name != pParty->pHirelings[0].name && npc->name != pParty->pHirelings[1].name) {
                assert(i + 2 < 256); // Won't fit into uint8_t otherwise.
                ids[count++] = i + 2;
            }
        }
    }
}

bool FlatHirelings::IsFollower(size_t index) const {
    assert(index < count);

    if (mm6Roster)
        return mm6Ids[index] >= 2;
    return ids[index] >= 2;
}

NPCData *FlatHirelings::Get(size_t index) const {
    assert(index < count);

    std::uint16_t id = mm6Roster ? mm6Ids[index] : static_cast<std::uint8_t>(ids[index]);

    if (id < 2) {
        return &pParty->pHirelings[id];
    } else {
        return &pNPCStats->pNPCData[id - 2];
    }
}

NPCSacrificeStatus *FlatHirelings::GetSacrificeStatus(size_t index) const {
    assert(index < count);

    std::uint16_t id = mm6Roster ? mm6Ids[index] : static_cast<std::uint8_t>(ids[index]);
    if (id < 2) {
        return &pParty->pHirelingsSacrifice[id];
    } else {
        return nullptr;
    }
}

void setNPCNamesOnLoad() {
    for (unsigned int i = 1; i < pNPCStats->uNumNewNPCs; ++i)
        pNPCStats->pNPCData[i].name = pNPCStats->pNPCUnicNames[i];

    if (!pParty->pHirelings[0].name.empty())
        pParty->pHirelings[0].name = pParty->pHireling1Name;
    if (!pParty->pHirelings[1].name.empty())
        pParty->pHirelings[1].name = pParty->pHireling2Name;
}
