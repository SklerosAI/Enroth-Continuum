#include "MM8QuestDataFixes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

namespace {
struct Record {
    int event;
    int step;
    int opcode;
    std::string bytes;
};
struct Script {
    std::string_view name;
    std::string_view hash;
    int reload = -1;
    int insert = -1;
    int exitJump = -1;
    int removeJump = -1;
    int leave = -1;
    int calmJump = -1;
};
constexpr std::array<Script, 7> scripts = {{
    {"d07.evt", "6543a9b20a091a1ae13f4326399ada7ef9361d99317c794dd45c9c6a51cffb83", 1, 4, -1, 17, 6, 3},
    {"d16.evt", "285fccb6d970404ae9e62ff42ba1932155b7296126ed0345097ad27c2a98cfa1", 5, 3, 7, -1, 10, 8},
    {"d17.evt", "f2f38863fc3384a062552a8be42a8c6a415c3bf34f33839a82039c25270d27d2", 5, 3, 9, -1, 8, 3},
    // D19's reload1 and recruit203 and D22's leave6/7/451 belong to other fixes and are deliberately untouched.
    {"d19.evt", "cc3b6da550a49f78953bb7113daed2d2148a061b7b9011f38df046db91e4a309", -1, -1, -1, -1, 6, 8},
    {"d22.evt", "d877e5131ffa01f44751b16c2fa617a9cdc62a8b6cf7a9bf69b9afa3a0886459", 5, 3, 12},
    {"d27.evt", "52bd79fe05df0484d10273eb673f7dfe953a765ca5788bcb08ca1120ae614681"},
    {"d29.evt", "f4c8f58a3e4d29384e699051b5f4313030f75d1fa2e7ce9aa4e3c928bc801f6f"},
}};
int byte(std::string_view bytes, size_t offset) { return static_cast<unsigned char>(bytes[offset]); }
std::optional<std::vector<Record>> parse(std::string_view bytes) {
    std::vector<Record> result;
    for (size_t pos = 0; pos < bytes.size();) {
        const size_t size = byte(bytes, pos) + 1;
        if (size < 5 || size > bytes.size() - pos)
            return std::nullopt;
        result.push_back({byte(bytes, pos + 1) | (byte(bytes, pos + 2) << 8), byte(bytes, pos + 3), byte(bytes, pos + 4),
                          std::string(bytes.substr(pos, size))});
        pos += size;
    }
    return result;
}
void appendUnsigned(std::string *bytes, unsigned value, int size) {
    for (int i = 0; i < size; ++i)
        bytes->push_back(static_cast<char>((value >> (8 * i)) & 255));
}
std::string instruction(int event, int step, int opcode, std::string operands) {
    std::string result;
    result.push_back(static_cast<char>(operands.size() + 4));
    appendUnsigned(&result, event, 2);
    result.push_back(static_cast<char>(step));
    result.push_back(static_cast<char>(opcode));
    result += operands;
    return result;
}
std::string exit(int event, int step) { return instruction(event, step, 1, std::string(1, '\0')); }
std::string variable(int event, int step, int opcode, int key, int value, int target = -1) {
    std::string operands;
    appendUnsigned(&operands, key, 2);
    appendUnsigned(&operands, value, 4);
    if (target >= 0)
        operands.push_back(static_cast<char>(target));
    return instruction(event, step, opcode, std::move(operands));
}
std::string topic(int event, int step) {
    std::string operands;
    appendUnsigned(&operands, 65, 4);
    operands.push_back(0);
    appendUnsigned(&operands, 116, 4);
    return instruction(event, step, 39, std::move(operands));
}
std::optional<std::string> remapped(const Record &record, const std::function<int(int)> &step) {
    std::string result = record.bytes;
    result[3] = static_cast<char>(step(record.step));
    if (record.opcode == 14 || record.opcode == 36 || record.opcode == 68) {
        const size_t required = record.opcode == 14 ? 12 : record.opcode == 36 ? 6 : 10;
        if (result.size() != required)
            return std::nullopt;
        result.back() = static_cast<char>(step(byte(result, result.size() - 1)));
    }
    return result;
}
std::string heartReward(bool air) {
    // Independent official D7/D8 rules. Native Heart items remain owned; completion bits prevent repeat experience.
    const int claimed = air ? 243 : 242;
    std::string result = variable(6, 1, 14, 16, claimed, 8);
    result += instruction(6, 2, 35, std::string(1, static_cast<char>(5))); // Native whole occupied party.
    result += variable(6, 3, 14, 17, air ? 608 : 606, 5);
    result += instruction(6, 4, 36, std::string(1, static_cast<char>(8)));
    result += variable(6, 5, 16, 16, claimed);
    result += variable(6, 6, 16, 13, 100000);
    result += variable(6, 7, 16, 16, air ? 207 : 205);
    result += exit(6, 8);
    return result;
}
} // namespace

std::optional<std::string> mm8::patchedQuestDataFile(GameTitle title, std::string_view filename, std::string_view original,
                                                   bool heartDepartureRewards, bool guardReload, bool dragonTopic) {
    if (title != GameTitle::MM8 || original.size() > 65536)
        return std::nullopt;
    const Script *script = nullptr;
    for (const auto &candidate : scripts)
        if (ascii::noCaseEquals(filename, candidate.name))
            script = &candidate;
    if (!script)
        return std::nullopt;
    const bool heart = heartDepartureRewards && (script->name == "d27.evt" || script->name == "d29.evt");
    const bool guard = guardReload && (script->reload >= 0 || script->leave >= 0);
    const bool dragon = dragonTopic && script->name == "d16.evt";
    if ((!heart && !guard && !dragon) || sha256(original) != script->hash)
        return std::nullopt;
    const auto records = parse(original);
    if (!records)
        return std::nullopt;
    std::string result;
    int heartEdits = 0, reloadEdits = 0, leaveEdits = 0, topicEdits = 0;
    for (const Record &record : *records) {
        if (heart && record.event == 6 && record.step == 1) {
            if (record.opcode != 1 || record.bytes.size() != 6)
                return std::nullopt;
            result += heartReward(script->name == "d27.evt");
            heartEdits++;
            continue;
        }
        if (guard && record.event == script->reload) {
            const auto step = [&](int old) {
                return old + (old >= script->insert) - (script->removeJump >= 0 && old > script->removeJump);
            };
            if (record.step == script->insert) {
                if (record.opcode != 57)
                    return std::nullopt;
                // D22 skips aggression rewrites but must continue its existing roster/door logic at old step10.
                result += script->name == "d22.evt"
                    ? instruction(record.event, script->insert, 36, std::string(1, static_cast<char>(step(10))))
                    : exit(record.event, script->insert);
                reloadEdits++;
            }
            if (record.step == script->removeJump) {
                if (record.opcode != 36)
                    return std::nullopt;
                continue;
            }
            if (record.step == script->exitJump) {
                if (record.opcode != 36)
                    return std::nullopt;
                result += exit(record.event, step(record.step));
                continue;
            }
            const auto changed = remapped(record, step);
            if (!changed)
                return std::nullopt;
            result += *changed;
            continue;
        }
        const bool calm = guard && record.event == script->leave;
        const bool bindTopic = dragon && record.event == 10;
        if (calm || bindTopic) {
            const auto step = [&](int old) {
                return old + (calm && old > script->calmJump) + (bindTopic && old >= 6);
            };
            if (bindTopic && record.step == 6) {
                if (record.opcode != 14)
                    return std::nullopt;
                result += topic(record.event, 6);
                topicEdits++;
            }
            if (calm && record.step == script->calmJump) {
                if (record.opcode != 36)
                    return std::nullopt;
                result += variable(record.event, step(record.step), 18, 134, 0); // Native map variable9, not its timer.
                result += exit(record.event, step(record.step) + 1);
                leaveEdits++;
                continue;
            }
            const auto changed = remapped(record, step);
            if (!changed)
                return std::nullopt;
            result += *changed;
            continue;
        }
        result += record.bytes;
    }
    if (heartEdits != static_cast<int>(heart) || topicEdits != static_cast<int>(dragon) ||
        reloadEdits != static_cast<int>(guard && script->reload >= 0) || leaveEdits != static_cast<int>(guard && script->leave >= 0))
        return std::nullopt;
    return result;
}
