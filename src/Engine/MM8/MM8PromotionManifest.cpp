#include "MM8PromotionManifest.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Json/Json.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

namespace mm8 {
namespace {

constexpr size_t maximumManifestBytes = 1024 * 1024;

void requireTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 promotion manifest requires the MM8 title");
}

void keys(const Json &object, std::initializer_list<std::string_view> allowed, bool complete = false) {
    if (!object.is_object())
        throw Exception("MM8 promotion manifest requires an object");
    for (const auto &[key, value] : object.items())
        if (std::ranges::find(allowed, key) == allowed.end())
            throw Exception("Unknown MM8 promotion manifest property '{}'", key);
    if (complete)
        for (const auto key : allowed)
            if (!object.contains(key))
                throw Exception("Missing MM8 promotion manifest property '{}'", key);
}

std::string text(const Json &value) {
    if (!value.is_string())
        throw Exception("MM8 promotion manifest requires a string");
    return value.get<std::string>();
}

int64_t number(const Json &value, int64_t minimum, int64_t maximum) {
    if (!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(INT64_MAX)))
        throw Exception("MM8 promotion manifest requires an exact representable integer");
    const int64_t result = value.get<int64_t>();
    if (result < minimum || result > maximum)
        throw Exception("MM8 promotion manifest integer is outside its supported domain");
    return result;
}

ClassFormIdentity identity(const Json &value, bool registered) {
    keys(value, {"nativeShadow", "id", "version"});
    ClassFormIdentity result;
    result.nativeShadow = static_cast<int>(number(value.at("nativeShadow"), 0, 15));
    if (value.contains("id") != value.contains("version") || (registered && !value.contains("id")))
        throw Exception("MM8 promotion source requires an exact registered identity");
    if (value.contains("id")) {
        result.form = ClassFormRef{text(value.at("id")), static_cast<uint32_t>(number(value.at("version"), 1, UINT32_MAX))};
        if (!isValidClassFormRef(*result.form))
            throw Exception("MM8 promotion manifest has an invalid form reference");
    }
    return result;
}

PromotionQuestScope scope(const Json &value, const EvtProgram *selectedProgram) {
    keys(value, {"source", "eventId", "nativeNpcId", "surface", "surfaceHouseId", "npcHouseId", "loadedMapId",
                 "topicSlot", "mapFilename"}, true);
    const auto surface = text(value.at("surface"));
    if (text(value.at("source")) != "global" || (surface != "house" && surface != "street"))
        throw Exception("MM8 promotion manifest requires an audited global house or street scope");
    PromotionQuestScope result;
    result.surface = surface == "street" ? MM8NpcTopicSurface::STREET : MM8NpcTopicSurface::HOUSE;
    result.eventId = static_cast<int>(number(value.at("eventId"), 1, INT32_MAX));
    result.nativeNpcId = static_cast<int>(number(value.at("nativeNpcId"), 1, INT32_MAX));
    result.surfaceHouseId = static_cast<int>(number(value.at("surfaceHouseId"), result.surface == MM8NpcTopicSurface::STREET ? 0 : 1, INT32_MAX));
    result.npcHouseId = static_cast<int>(number(value.at("npcHouseId"), 0, INT32_MAX));
    result.loadedMapId = static_cast<int>(number(value.at("loadedMapId"), 1, INT32_MAX));
    result.topicSlot = static_cast<int>(number(value.at("topicSlot"), 0, 5));
    result.mapFilename = text(value.at("mapFilename"));
    (void)promotionQuestRouteSite(result, selectedProgram); // Parsing a street name or zero house never admits a new compiled site.
    return result;
}

} // namespace

std::vector<PromotionQuestBindingDefinition> parsePromotionQuestBindings(const Blob &manifest, GameTitle title, const EvtProgram *selectedProgram) {
    requireTitle(title);
    if (manifest.size() > maximumManifestBytes)
        throw Exception("MM8 promotion manifest exceeds its1MiB bounded input size");
    try {
        std::vector<std::set<std::string>> objectKeys;
        const auto callback = [&objectKeys](int depth, Json::parse_event_t event, Json &value) {
            if (depth > 32)
                throw Exception("MM8 promotion manifest exceeds its bounded nesting depth");
            if (event == Json::parse_event_t::object_start)
                objectKeys.emplace_back();
            else if (event == Json::parse_event_t::object_end)
                objectKeys.pop_back();
            else if (event == Json::parse_event_t::key && !objectKeys.back().insert(value.get<std::string>()).second)
                throw Exception("MM8 promotion manifest repeats a JSON property");
            return true;
        };
        const Json root = Json::parse(manifest.str(), callback);
        keys(root, {"version", "game", "contract", "bindings"}, true);
        const auto contract = text(root.at("contract"));
        const bool legacyKnight = contract == "native-knight-champion-house-v1";
        if (number(root.at("version"), 1, 1) != 1 || text(root.at("game")) != "mm8" ||
            (!legacyKnight && contract != "native-house-promotions-v1"))
            throw Exception("Unsupported MM8 promotion manifest version, game or contract");
        if (!root.at("bindings").is_array())
            throw Exception("MM8 promotion manifest bindings must be an array");
        std::vector<PromotionQuestBindingDefinition> result;
        for (const auto &row : root.at("bindings")) {
            keys(row, {"scope", "participants"}, true);
            PromotionQuestBindingDefinition definition;
            definition.scope = scope(row.at("scope"), selectedProgram);
            const auto family = promotionQuestFamilyForEvent(definition.scope.eventId);
            if (!family || (legacyKnight && (*family != PromotionQuestFamily::KNIGHT ||
                definition.scope.nativeNpcId != promotionQuestFamilyProfile(PromotionQuestFamily::KNIGHT).initial.sites.front().nativeNpcId)))
                throw Exception("MM8 promotion manifest contract does not admit this promotion family or scope");
            if (!row.at("participants").is_array())
                throw Exception("MM8 promotion manifest participants must be an array");
            for (const auto &participant : row.at("participants")) {
                keys(participant, {"source", "role", "target"});
                PromotionQuestParticipantDefinition policy;
                policy.source = identity(participant.at("source"), true);
                const auto role = text(participant.at("role"));
                if (role == "promote") {
                    policy.role = PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE;
                    policy.target = identity(participant.at("target"), false);
                } else if (role == "honorary" && !participant.contains("target")) {
                    policy.role = PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY;
                } else {
                    throw Exception("MM8 promotion manifest requires an explicit promote target or honorary policy");
                }
                definition.participants.push_back(std::move(policy));
            }
            result.push_back(std::move(definition));
        }
        return result;
    } catch (const Json::exception &error) {
        throw Exception("Invalid MM8 promotion manifest: {}", error.what());
    }
}

std::vector<PromotionQuestBindingDefinition> loadPromotionQuestBindings(const FileSystem &files, GameTitle title, const EvtProgram *selectedProgram) {
    requireTitle(title);
    const auto stat = files.stat(promotionManifestPath);
    if (!stat)
        return {};
    if (stat.type != FILE_REGULAR || stat.size < 0 || uint64_t(stat.size) > maximumManifestBytes)
        throw Exception("MM8 promotion manifest must be a bounded regular file");
    return parsePromotionQuestBindings(files.read(promotionManifestPath), title, selectedProgram);
}

} // namespace mm8
