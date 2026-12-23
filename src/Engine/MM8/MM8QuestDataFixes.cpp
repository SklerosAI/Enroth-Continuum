#include "MM8QuestDataFixes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8DataFixes.h"
#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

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
struct CargoOffer {
    int event;
    int reopenBit;
};
constexpr std::array<CargoOffer, 4> cargoOffers = {{
    {250, 252}, {262, 258}, {264, 256}, {266, 257},
}};

constexpr std::array<Script, 15> scripts = {{
    {"global.evt", "ce9f2511a3ad2a1b442259df8e8e2d3e0e685987d02ef0e1dc6864159b353dac"},
    {"d05.evt", "4d927f8fe38c8e96f8a979bae2990b992d23e3a1c5ffd7d9699ea02ddf92a0d3"},
    {"out07.evt", "18aa1a08e4a24bd4ef87e653674d52baeafc2c16ffd1a62f36b0b5f1ad727328"},
    {"d07.evt", "6543a9b20a091a1ae13f4326399ada7ef9361d99317c794dd45c9c6a51cffb83", 1, 4, -1, 17, 6, 3},
    {"d16.evt", "285fccb6d970404ae9e62ff42ba1932155b7296126ed0345097ad27c2a98cfa1", 5, 3, 7, -1, 10, 8},
    {"d17.evt", "f2f38863fc3384a062552a8be42a8c6a415c3bf34f33839a82039c25270d27d2", 5, 3, 9, -1, 8, 3},
    {"d19.evt", "cc3b6da550a49f78953bb7113daed2d2148a061b7b9011f38df046db91e4a309", -1, -1, -1, -1, 6, 8}, // Reload event 1 has its own edits below.
    {"d22.evt", "d877e5131ffa01f44751b16c2fa617a9cdc62a8b6cf7a9bf69b9afa3a0886459", 5, 3, 12},
    {"d27.evt", "52bd79fe05df0484d10273eb673f7dfe953a765ca5788bcb08ca1120ae614681"},
    {"d29.evt", "f4c8f58a3e4d29384e699051b5f4313030f75d1fa2e7ce9aa4e3c928bc801f6f"},
    {"out01.evt", "7a36a7dcdbe4d58d3e7b39fbc3ac95ec80e4c68a84001ffbe22935433540608b"},
    {"out02.evt", "766b682edb8f76093a242b2f14cd096f8e3e6a61d7f8cc61496e358a742f2008"},
    {"out03.evt", "f02c91721c106a2036e7e61f33a3604b3d43b1dc702c0793ba08dc0911927f6f"},
    {"out04.evt", "5d395f1d5494b3dc4cde1c8db670ac3f93dab15c04a3eb76e188396ea340aa50"},
    {"out06.evt", "ff7a6c2bd2683e67917720b8b018822f7bca4d8910131b7fa053a674f6b126fb"},
}};
struct Entrance {
    std::string_view name;
    int event;
    int yaw;
};
constexpr std::array<Entrance, 2> entrances = {{
    {"out01.evt", 503, 0}, // Uplifted Library.
    {"out03.evt", 502, 1024}, // Ogre Raiding Fort.
}};
struct SecretStash {
    std::string_view name;
    int event;
};
constexpr std::array<SecretStash, 11> secretStashes = {{
    {"out01.evt", 494}, {"out01.evt", 495},
    {"out02.evt", 495}, {"out02.evt", 497},
    {"out03.evt", 495}, {"out03.evt", 496},
    {"out04.evt", 494}, {"out04.evt", 495},
    {"out06.evt", 494}, {"out06.evt", 495}, {"out06.evt", 496},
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
                                                   bool heartDepartureRewards, bool guardReload, bool dragonTopic,
                                                   bool cauriRescue, bool dysonRecruitment, bool trashPerception,
                                                   bool entranceFacing, bool secretPerception, bool blackmailWererats,
                                                   bool guardCalm, bool ravenshoreEvents, bool silverDustCargo,
                                                   bool cargoRefusal, bool templeProphecies, bool trollHomeClearing,
                                                   bool wyvernHornPrice) {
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
    const bool cauri = cauriRescue && (script->name == "global.evt" || script->name == "out07.evt");
    const bool dyson = dysonRecruitment && script->name == "d19.evt";
    const bool blackmail = blackmailWererats && script->name == "global.evt";
    const bool twoMonths = guardCalm && (script->name == "d19.evt" || script->name == "d22.evt");
    const bool ravenshore = ravenshoreEvents && script->name == "out02.evt";
    const bool cargo = silverDustCargo && script->name == "global.evt";
    const bool refusal = cargoRefusal && script->name == "global.evt";
    const bool prophecies = templeProphecies && script->name == "d05.evt";
    const bool trollHome = trollHomeClearing && script->name == "out07.evt" && !acceptanceRed("troll-home");
    const bool hornPrice = wyvernHornPrice && script->name == "global.evt";
    const Entrance *entrance = nullptr;
    for (const auto &candidate : entrances)
        if (entranceFacing && script->name == candidate.name)
            entrance = &candidate;
    const int stashes = static_cast<int>(std::ranges::count(secretStashes, script->name, &SecretStash::name));
    const bool secret = secretPerception && stashes > 0;
    if ((!heart && !guard && !dragon && !cauri && !dyson && !entrance && !secret && !blackmail && !twoMonths &&
         !ravenshore && !cargo && !refusal &&
         !prophecies && !trollHome && !hornPrice) || sha256(original) != script->hash)
        return std::nullopt;
    // Every optional global transform starts from the same proven original, never from a partially patched provider.
    const bool global = (cauri || blackmail || cargo || refusal || hornPrice) && script->name == "global.evt";
    const auto trash = global && trashPerception ? patchedDataFile(title, filename, original, false, true) : std::nullopt;
    if (global && trashPerception && !trash)
        return std::nullopt;
    const auto records = parse(trash ? std::string_view(*trash) : original);
    if (!records)
        return std::nullopt;
    std::string result;
    int heartEdits = 0, reloadEdits = 0, leaveEdits = 0, topicEdits = 0, cauriEdits = 0, dysonEdits = 0, facingEdits = 0;
    int secretEdits = 0, blackmailEdits = 0, necromancerEdits = 0, calmEdits = 0, ravenshoreEdits = 0, cargoEdits = 0;
    int refusalEdits = 0, propheciesEdits = 0, trollHomeEdits = 0, hornPriceEdits = 0;
    std::string cargoClear; // A cargo topic's quest bit clear, held back until the topic has checked the price.
    constexpr int vaultOpened = 126; // Map variable 1, which the original Ravenshore script never uses.
    for (const Record &record : *records) {
        if (blackmail && record.event == 32 && record.step == 14) {
            if (record.opcode != 1 || record.bytes.size() != 6)
                return std::nullopt;
            result += variable(32, 14, 17, 16, 231); // The quest bit d07's map reload reads as the guards' grudge.
            result += exit(32, 15);
            blackmailEdits++;
            continue;
        }
        if (cargo && record.event == 262 && (record.step == 12 || record.step == 13)) {
            const bool bought = record.step == 12;
            if (record.bytes != variable(262, record.step, 16, 16, bought ? 253 : 262))
                return std::nullopt;
            result += variable(262, record.step, 16, 16, bought ? 256 : 265); // Silver Dust's own bits, 253 and 262 are Heartwood's.
            cargoEdits++;
            continue;
        }
        if (refusal && record.event >= 250 && record.event <= 266 && record.event % 2 == 0 && record.step >= 7 &&
            record.step <= 9) {
            const int key = byte(record.bytes, 5) | (byte(record.bytes, 6) << 8);
            if (record.step == 7) {
                if (record.opcode != 17 || record.bytes.size() != 11 || key != 16)
                    return std::nullopt;
                cargoClear = record.bytes;
                if (const auto offer = std::ranges::find(cargoOffers, record.event, &CargoOffer::event); offer != cargoOffers.end() && !acceptanceRed("cargo"))
                    cargoClear = variable(record.event, 7, 17, 16, offer->reopenBit);
            } else if (record.step == 8) {
                if (record.opcode != 14 || record.bytes.size() != 12 || key != 21 || byte(record.bytes, 11) != 10)
                    return std::nullopt;
                std::string check = record.bytes;
                check[3] = 7;
                check[11] = 9;
                result += check;
            } else {
                if (record.bytes != instruction(record.event, 9, 36, std::string(1, static_cast<char>(15))) || cargoClear.empty())
                    return std::nullopt;
                result += instruction(record.event, 8, 36, std::string(1, static_cast<char>(15)));
                cargoClear[3] = 9;
                result += cargoClear;
                cargoClear.clear();
                refusalEdits++;
            }
            continue;
        }
        if (hornPrice && record.event == 243 && record.step == 5) {
            if (record.bytes != variable(243, 5, 16, 21, 500))
                return std::nullopt;
            result += variable(243, 5, 16, 21, (acceptanceRed("horn-price") ? 500 : 1500)); // The gold the topic's title and text promise for each horn.
            hornPriceEdits++;
            continue;
        }
        if (trollHome && record.event == 504 && record.step == 1) {
            if (record.bytes != variable(504, 1, 18, 16, 69))
                return std::nullopt;
            result += instruction(504, 1, 36, std::string(1, static_cast<char>(2))); // d43 event 10 sets the bit once the home is cleared.
            trollHomeEdits++;
            continue;
        }
        if (prophecies && record.event == 10 && record.step >= 1) {
            if (record.step == 2) {
                if (record.bytes != variable(10, 2, 14, 17, 652, 4))
                    return std::nullopt;
                result += instruction(10, 2, 35, std::string(1, static_cast<char>(5))); // The whole party carries the book.
                propheciesEdits++;
            }
            const auto changed = remapped(record, [](int step) { return step + (step >= 2); });
            if (!changed)
                return std::nullopt;
            result += *changed;
            continue;
        }
        if (entrance && record.event == entrance->event && record.opcode == 6) {
            if (record.bytes.size() != 40)
                return std::nullopt;
            std::string move = record.bytes.substr(0, 17);
            appendUnsigned(&move, entrance->yaw, 4); // MoveToMap yaw, 2048 units per turn, follows x, y and z.
            move += record.bytes.substr(21);
            result += move;
            facingEdits++;
            continue;
        }
        if (ravenshore && record.event == 4 && record.step == 6) {
            if (record.bytes != instruction(4, 6, 36, std::string(1, static_cast<char>(8))))
                return std::nullopt;
            result += instruction(4, 6, 36, std::string(1, static_cast<char>(12))); // Before two months the pirates stay hidden.
            ravenshoreEdits++;
            continue;
        }
        if (ravenshore && record.event == 100 && record.step >= 1 && record.step <= 7) {
            if (record.step == 1) {
                if (record.opcode != 14 || record.bytes.size() != 12 || byte(record.bytes, 11) != 4)
                    return std::nullopt;
                result += record.bytes.substr(0, 11) + static_cast<char>(5);
                result += variable(100, 2, 14, vaultOpened, 1, 5);
                ravenshoreEdits++;
            } else if (record.step <= 5) {
                const auto changed = remapped(record, [](int step) { return step + (step >= 2 && step <= 5); });
                if (!changed)
                    return std::nullopt;
                result += *changed;
            } else if (record.step == 6) {
                if (record.opcode != 23)
                    return std::nullopt;
                result += variable(100, 7, 18, vaultOpened, 1); // In place of the two face writes that hid the vault.
                ravenshoreEdits++;
            } else if (record.opcode != 23) {
                return std::nullopt;
            }
            continue;
        }
        const auto stash = [&](const SecretStash &candidate) {
            return candidate.name == script->name && candidate.event == record.event;
        };
        if (secret && record.step == 1 && std::ranges::any_of(secretStashes, stash)) {
            if (record.opcode != 14 || record.bytes.size() != 12 || (byte(record.bytes, 5) | (byte(record.bytes, 6) << 8)) != 94)
                return std::nullopt;
            std::string check = record.bytes;
            check[5] = 97; // MM8 skill selector 97 is Perception, 94 is Repair.
            result += check;
            secretEdits++;
            continue;
        }
        if (secret && script->name == "out03.evt" && record.event == 496 && record.step == 17) {
            if (record.bytes != variable(496, 17, 16, 16, 276))
                return std::nullopt;
            result += variable(496, 17, 16, 16, 275); // The bit step 0 checks. 276 belongs to the event 495 stash.
            secretEdits++;
            continue;
        }
        if (cauri && script->name == "global.evt") {
            if (record.event == 23) {
                if (record.step == 0) {
                    result += variable(23, 0, 14, 16, 40, 3);
                    cauriEdits++;
                    continue;
                }
                if (record.step == 1)
                    continue;
                const auto changed = remapped(record, [](int step) { return step - 1; });
                if (!changed)
                    return std::nullopt;
                result += *changed;
                continue;
            }
            if (record.event == 25 && record.step == 45) {
                if (record.opcode != 1)
                    return std::nullopt;
                std::string operands;
                appendUnsigned(&operands, 55, 4);
                appendUnsigned(&operands, 0, 4);
                result += instruction(25, 45, 40, operands);
                result += exit(25, 46);
                cauriEdits++;
                continue;
            }
            if (record.event == 733 && record.step == 3) {
                if (record.opcode != 30)
                    return std::nullopt;
                result += instruction(733, 3, 36, std::string(1, static_cast<char>(32)));
                cauriEdits++;
                continue;
            }
            if (record.event == 733 && record.step == 31) {
                result += record.bytes;
                result += variable(733, 32, 14, 16, 40, 35);
                std::string text;
                appendUnsigned(&text, 919, 4);
                result += instruction(733, 33, 30, text);
                result += exit(733, 34);
                text.clear();
                appendUnsigned(&text, 920, 4);
                result += instruction(733, 35, 30, text);
                result += exit(733, 36);
                cauriEdits++;
                continue;
            }
        }
        if (cauri && script->name == "out07.evt" && record.event == 132) {
            if (record.step == 6) { // The original premature rescue-completion write moves to the promotion owner.
                if (record.opcode != 16)
                    return std::nullopt;
                cauriEdits++;
                continue;
            }
            if (record.step == 7) {
                if (record.opcode != 13)
                    return std::nullopt;
                auto sound = record.bytes;
                sound[3] = 6;
                result += sound;
                std::string operands;
                appendUnsigned(&operands, 55, 4);
                appendUnsigned(&operands, 304, 4);
                result += instruction(132, 7, 40, operands);
                cauriEdits++;
                continue;
            }
        }
        if (guard && script->name == "d19.evt" && record.event == 1 && record.step == 3) {
            if (record.bytes != instruction(1, 3, 36, std::string(1, static_cast<char>(12))))
                return std::nullopt;
            result += instruction(1, 3, 36, std::string(1, static_cast<char>(17))); // Without the grudge bit the actors keep their saved state.
            necromancerEdits++;
            continue;
        }
        if (twoMonths && script->name == "d19.evt" && record.event == 1 && record.step == 11) {
            if (record.bytes != variable(1, 11, 17, 16, 229))
                return std::nullopt;
            result += variable(1, 11, 18, 134, 0); // Map leave restarts the grudge while map variable 9 is 2.
            calmEdits++;
            continue;
        }
        if (twoMonths && script->name == "d22.evt" && record.event == 6 && record.step >= 5) {
            if (record.step == 5) {
                if (record.opcode != 14)
                    return std::nullopt;
                result += exit(6, 5);
                calmEdits++;
            }
            continue;
        }
        if (twoMonths && script->name == "d22.evt" && (record.event == 7 || record.event == 451) && record.step >= 3) {
            if (record.step == 3) {
                if (record.opcode != 36)
                    return std::nullopt;
                result += exit(record.event, 3);
            } else if (record.step == 7) {
                if (record.bytes != variable(record.event, 7, 16, 16, 230))
                    return std::nullopt;
                result += variable(record.event, 7, 14, 16, 230, 9);
                result += variable(record.event, 8, 18, 254, 0); // Counter 8, the two months the map reload waits for.
                result += variable(record.event, 9, 16, 16, 230);
                calmEdits++;
            } else {
                const auto changed = remapped(record, [](int step) { return step + 2 * (step > 7); });
                if (!changed)
                    return std::nullopt;
                result += *changed;
            }
            continue;
        }
        if (dyson && record.event == 203) {
            if (record.step == 1 || record.step == 2) {
                if (record.opcode != 14)
                    return std::nullopt;
                result += variable(203, record.step, 14, 16, record.step == 1 ? 26 : 28, 17);
                dysonEdits++;
                continue;
            }
            if (record.step == 16) {
                result += record.bytes;
                result += variable(203, 17, 14, 16, 89, 19);
                result += instruction(203, 18, 36, std::string(1, static_cast<char>(15)));
                result += variable(203, 19, 14, 16, 90, 4);
                result += instruction(203, 20, 36, std::string(1, static_cast<char>(15)));
                dysonEdits++;
                continue;
            }
        }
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
    if (cauriEdits != (cauri ? (script->name == "global.evt" ? 4 : 2) : 0) || dysonEdits != (dyson ? 3 : 0) ||
        facingEdits != static_cast<int>(entrance != nullptr) ||
        secretEdits != (secret ? stashes + (script->name == "out03.evt") : 0) ||
        heartEdits != static_cast<int>(heart) || topicEdits != static_cast<int>(dragon) ||
        blackmailEdits != static_cast<int>(blackmail) ||
        reloadEdits != static_cast<int>(guard && script->reload >= 0) || leaveEdits != static_cast<int>(guard && script->leave >= 0) ||
        necromancerEdits != static_cast<int>(guard && script->name == "d19.evt") ||
        calmEdits != (twoMonths ? (script->name == "d19.evt" ? 1 : 3) : 0) || ravenshoreEdits != (ravenshore ? 3 : 0) ||
        cargoEdits != (cargo ? 2 : 0) || refusalEdits != (refusal ? 9 : 0) ||
        propheciesEdits != static_cast<int>(prophecies) || trollHomeEdits != static_cast<int>(trollHome) ||
        hornPriceEdits != static_cast<int>(hornPrice))
        return std::nullopt;
    return result;
}
