#include "MM8CharacterResources.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

MM8BeaconContext makeMM8BeaconContext(GameTitle title, const LodReader &originalGames, const MapTable &maps) {
    if (title != GameTitle::MM8 || !originalGames.isOpen())
        throw Exception("Native MM8 beacon binding requires the title's original open Games archive");
    std::unordered_map<std::string, MapId> names;
    for (MapId id : maps.pInfos.indices()) {
        const std::string name = ascii::toLower(maps.pInfos[id].fileName);
        if (name.empty())
            continue;
        if ((!name.ends_with(".blv") && !name.ends_with(".odm")) || !names.emplace(name, id).second)
            throw Exception("MM8 beacon MapStats must bind unique base-map filenames");
    }
    const size_t count = originalGames.directoryEntryCount();
    std::vector<MM8BeaconMapBinding> bindings;
    std::unordered_set<std::string> bound;
    for (size_t index = 0; index < count; ++index) {
        const std::string name = ascii::toLower(originalGames.entryNameAtDirectoryIndex(index + 1));
        const auto found = names.find(name);
        if (found == names.end())
            continue; // Unmapped entries remain outside this semantic context, including deltas and other resources.
        if (index > INT16_MAX || !bound.insert(name).second)
            throw Exception("MM8 beacon map has an ambiguous or unrepresentable native directory index");
        bindings.push_back({static_cast<int>(index), name, found->second});
    }
    if (bound.size() != names.size())
        throw Exception("MM8 beacon MapStats names a base map absent from its original Games archive");
    return MM8BeaconContext(title, count, bindings);
}

MM8CharacterPresentationContext makeMM8CharacterPresentationContext(GameTitle title, const PortraitFrameTable &frames) {
    if (title != GameTitle::MM8 || frames.pFrames.size() <= 24)
        throw Exception("MM8 presentation binding requires the title's complete portrait table");
    std::vector<MM8PresentationExpression> expressions = {{0, PORTRAIT_INVALID}};
    std::unordered_set<uint16_t> seen;
    for (const auto &frame : frames.pFrames) {
        if (frame.textureIndex < 1 || frame.textureIndex > 56)
            throw Exception("MM8 portrait table references a texture outside the native56-frame bank");
        if (frame.portrait == PORTRAIT_INVALID)
            continue;
        const auto expression = static_cast<uint16_t>(frame.portrait);
        if (!seen.insert(expression).second)
            throw Exception("MM8 portrait table has ambiguous expression heads");
        expressions.push_back({expression, frame.portrait});
    }
    // Native condition updates write these expressions directly. The HUD uses dedicated images, so neither
    // expression needs an animation head in the portrait table.
    for (const MM8PresentationExpression special : {MM8PresentationExpression{98, PORTRAIT_DEAD}, {99, PORTRAIT_ERADICATED}})
        if (seen.insert(special.nativeExpression).second)
            expressions.push_back(special);
    const std::array<PortraitId, 4> portraits = {PORTRAIT_TALK, PORTRAIT_MOUTH_OPEN_WIDE, PORTRAIT_MOUTH_OPEN_A, PORTRAIT_MOUTH_OPEN_O};
    std::array<MM8PresentationTalkFrame, 4> talkFrames;
    for (size_t index = 0; index < talkFrames.size(); ++index) {
        const auto &head = frames.pFrames[21 + index];
        if (head.portrait != portraits[index] || head.frameLength <= 0_ticks || head.animationLength <= 0_ticks)
            throw Exception("MM8 portrait table does not match its native talking heads");
        talkFrames[index] = {static_cast<uint32_t>(21 + index), portraits[index], head.frameLength, head.animationLength};
    }
    return MM8CharacterPresentationContext(title, expressions, talkFrames);
}
