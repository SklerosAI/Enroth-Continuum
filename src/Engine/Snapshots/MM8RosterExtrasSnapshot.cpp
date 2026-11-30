#include "MM8RosterExtrasSnapshot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/PartyCharacters.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"

static constexpr std::array<char, 4> magic = {'E', 'C', '8', 'R'};
static constexpr uint32_t version = 1;

static_assert(std::to_underlying(SKILL_LAST_MM8) - std::to_underlying(SKILL_FIRST_MM8) + 1 <= 16);
static_assert(std::to_underlying(SPELL_LAST_MM8) - std::to_underlying(SPELL_FIRST_MM8) + 1 <= 64);
static_assert(std::to_underlying(CHARACTER_BUFF_LAST_MM8) - std::to_underlying(CHARACTER_BUFF_FIRST_MM8) + 1 == 3);

static void requireMM8Roster(const PartyCharacters &roster) {
    if (roster.gameTitle() != GameTitle::MM8 || roster.rosterSize() != 50)
        throw Exception("MM8 roster companion requires 50 MM8 roster records");
}

template<size_t N>
static void writeString(std::string_view src, std::array<char, N> *dst) {
    if (src.size() >= N || src.find('\0') != std::string_view::npos)
        throw Exception("MM8 roster companion cannot represent a string of length {}", src.size());
    std::ranges::copy(src, dst->begin());
}

template<size_t N>
static std::string readString(const std::array<char, N> &src) {
    auto end = std::ranges::find(src, '\0');
    bool trailingZeros = std::all_of(end, src.end(), [](char ch) { return ch == '\0'; });
    if (end == src.end() || !trailingZeros)
        throw Exception("MM8 roster companion has a noncanonical string");
    return std::string(src.begin(), end);
}

static MapId resolveMap(std::string_view name, const MapTable &maps) {
    MapId result = MAP_INVALID;
    if (!name.empty()) {
        for (MapId map : maps.pInfos.indices()) {
            if (maps.pInfos[map].fileName != name)
                continue;
            if (result != MAP_INVALID)
                throw Exception("MM8 roster companion beacon map '{}' is ambiguous", name);
            result = map;
        }
    }
    if (result == MAP_INVALID)
        throw Exception("MM8 roster companion beacon map '{}' is unknown", name);
    return result;
}

static void validateBuff(const SpellBuff_MM7 &buff) {
    if (buff.skillMastery > std::to_underlying(MASTERY_GRANDMASTER) || buff.isGM > 1 || buff.caster > 5)
        throw Exception("MM8 roster companion has an invalid buff");
}

static void validateBeacon(const MM8BeaconSnapshot &beacon) {
    const Vec3f position = beacon.position;
    if (beacon.present > 1 || !std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z))
        throw Exception("MM8 roster companion has an invalid beacon");
    if (!beacon.present && (beacon.time != 0 || position != Vec3f() || beacon.yaw || beacon.pitch ||
        beacon.unknown || !readString(beacon.mapName).empty()))
        throw Exception("MM8 roster companion has state in an absent beacon");
}

void snapshot(const PartyCharacters &src, MM8RosterExtrasSnapshot *dst, const MapTable &maps) {
    requireMM8Roster(src);
    MM8RosterExtrasSnapshot staged{};
    staged.magic = magic;
    staged.version = version;
    if (src.empty() || src.size() > staged.activeRosterIds.size())
        throw Exception("MM8 roster companion requires one to five occupied slots");
    staged.activeCount = src.size();
    for (size_t i = 0; i < src.size(); i++)
        staged.activeRosterIds[i] = src.rosterIdAt(i);

    for (size_t i = 0; i < src.rosterSize(); i++) {
        const Character &character = src.rosterAt(i);
        MM8CharacterExtrasSnapshot &record = staged.characters[i];
        writeString(character.name, &record.name);
        auto nativeClass = mm8::nativeClass(character.classType);
        auto nativeSpell = character.uQuickSpell == SPELL_NONE ? std::optional<int>(0) : mm8::nativeSpellNumber(character.uQuickSpell);
        if (!nativeClass || !nativeSpell || character.mm8SpellbookPage < 0 || character.mm8SpellbookPage >= 12)
            throw Exception("MM8 roster companion has an unsupported class, spell or book page at roster {}", i);
        record.nativeClass = *nativeClass;
        record.nativeQuickSpell = *nativeSpell;
        record.spellbookPage = character.mm8SpellbookPage;
        record.architectAlchemyTraining = character.architectAlchemyTraining;
        for (Skill skill : character.mm8ActiveSkills.indices())
            record.skills[std::to_underlying(skill) - std::to_underlying(SKILL_FIRST_MM8)] = character.mm8ActiveSkills[skill].joined();
        for (SpellId spell : character.mm8KnownSpells.indices())
            record.spells[std::to_underlying(spell) - std::to_underlying(SPELL_FIRST_MM8)] = character.mm8KnownSpells[spell];
        for (CharacterBuff buff : character.mm8CharacterBuffs.indices()) {
            const SpellBuff &source = character.mm8CharacterBuffs[buff];
            if (source.caster < -1 || source.caster > 4 || source.skillMastery < MASTERY_NONE ||
                source.skillMastery > MASTERY_GRANDMASTER)
                throw Exception("MM8 roster companion has an invalid buff at roster {}", i);
            snapshot(source, &record.buffs[std::to_underlying(buff) - std::to_underlying(CHARACTER_BUFF_FIRST_MM8)]);
        }
        for (size_t j = 0; j < character.vBeacons.size(); j++) {
            if (!character.vBeacons[j])
                continue;
            const LloydBeacon &source = *character.vBeacons[j];
            MM8BeaconSnapshot &beacon = record.beacons[j];
            if (!maps.pInfos.indices().contains(source.mapId))
                throw Exception("MM8 roster companion has an invalid beacon map at roster {}", i);
            beacon.present = 1;
            beacon.time = source.uBeaconTime.ticks();
            beacon.position = source._partyPos;
            beacon.yaw = source._partyViewYaw;
            beacon.pitch = source._partyViewPitch;
            beacon.unknown = source.unknown;
            writeString(maps.pInfos[source.mapId].fileName, &beacon.mapName);
            resolveMap(readString(beacon.mapName), maps);
            validateBeacon(beacon);
        }
    }
    *dst = staged;
}

void reconstruct(const MM8RosterExtrasSnapshot &src, PartyCharacters *dst, const MapTable &maps) {
    requireMM8Roster(*dst);
    if (src.magic != magic || src.version != version)
        throw Exception("Unsupported MM8 roster companion identity or version");
    if (src.activeCount < 1 || src.activeCount > src.activeRosterIds.size())
        throw Exception("MM8 roster companion has an invalid occupied slot count");
    std::array<size_t, 5> active{};
    for (size_t i = 0; i < src.activeRosterIds.size(); i++) {
        active[i] = src.activeRosterIds[i];
        if (i >= src.activeCount && active[i] != 0)
            throw Exception("MM8 roster companion has an unused occupied slot");
    }
    PartyCharacters staged = *dst;
    staged.setActiveRosterIds(std::span(active).first(src.activeCount));
    for (size_t i = 0; i < src.characters.size(); i++) {
        const MM8CharacterExtrasSnapshot &record = src.characters[i];
        Character &character = staged.rosterAt(i);
        character.name = readString(record.name);
        auto classType = mm8::engineClass(record.nativeClass);
        auto spell = record.nativeQuickSpell == 0 ? std::optional<SpellId>(SPELL_NONE) : mm8::engineSpell(record.nativeQuickSpell);
        if (!classType || !spell || record.spellbookPage >= 12 || record.architectAlchemyTraining > 1)
            throw Exception("MM8 roster companion has an invalid character at roster {}", i);
        character.classType = *classType;
        character.uQuickSpell = *spell;
        character.mm8SpellbookPage = record.spellbookPage;
        character.architectAlchemyTraining = record.architectAlchemyTraining;
        for (size_t j = 0; j < record.skills.size(); j++) {
            auto [level, mastery] = CombinedSkillValue::fromJoinedUnchecked(record.skills[j]);
            if (!CombinedSkillValue::isValid(level, mastery))
                throw Exception("MM8 roster companion has an invalid skill at roster {}", i);
            CombinedSkillValue value(level, mastery);
            if (value.joined() != record.skills[j])
                throw Exception("MM8 roster companion has a noncanonical skill at roster {}", i);
            if (j <= std::to_underlying(SKILL_LAST_MM8) - std::to_underlying(SKILL_FIRST_MM8))
                character.mm8ActiveSkills[static_cast<Skill>(std::to_underlying(SKILL_FIRST_MM8) + j)] = value;
            else if (record.skills[j])
                throw Exception("MM8 roster companion has an unknown skill at roster {}", i);
        }
        for (size_t j = 0; j < record.spells.size(); j++) {
            if (record.spells[j] > 1 || (j > std::to_underlying(SPELL_LAST_MM8) - std::to_underlying(SPELL_FIRST_MM8) && record.spells[j]))
                throw Exception("MM8 roster companion has an unknown spell at roster {}", i);
            if (j <= std::to_underlying(SPELL_LAST_MM8) - std::to_underlying(SPELL_FIRST_MM8))
                character.mm8KnownSpells[static_cast<SpellId>(std::to_underlying(SPELL_FIRST_MM8) + j)] = record.spells[j];
        }
        for (CharacterBuff buff : character.mm8CharacterBuffs.indices()) {
            const SpellBuff_MM7 &value = record.buffs[std::to_underlying(buff) - std::to_underlying(CHARACTER_BUFF_FIRST_MM8)];
            validateBuff(value);
            reconstruct(value, &character.mm8CharacterBuffs[buff]);
        }
        for (size_t j = 0; j < record.beacons.size(); j++) {
            const MM8BeaconSnapshot &beacon = record.beacons[j];
            validateBeacon(beacon);
            character.vBeacons[j].reset();
            if (!beacon.present)
                continue;
            LloydBeacon value;
            value.uBeaconTime = Time::fromTicks(beacon.time);
            value._partyPos = beacon.position;
            value._partyViewYaw = beacon.yaw;
            value._partyViewPitch = beacon.pitch;
            value.unknown = beacon.unknown;
            value.mapId = resolveMap(readString(beacon.mapName), maps);
            character.vBeacons[j] = std::move(value);
        }
    }
    *dst = std::move(staged);
}
