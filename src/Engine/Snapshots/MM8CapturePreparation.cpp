#include "MM8CapturePreparation.h"

#include <cmath>
#include <cstdint>
#include <memory>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"

static float prepareCoordinate(float source, bool position) {
    const double widened = source;
    if (!std::isfinite(widened))
        throw Exception("MM8 native capture requires finite coordinates");
    const double integral = position ? std::round(widened) : std::trunc(widened);
    if (integral < INT32_MIN || integral > INT32_MAX)
        throw Exception("MM8 capture coordinate exceeds signed32 native storage");
    const int32_t native = static_cast<int32_t>(integral);
    const float prepared = static_cast<float>(native);
    if (static_cast<double>(prepared) != integral)
        throw Exception("MM8 prepared coordinate is not exactly representable by runtime storage");
    return prepared;
}

static Vec3f prepareCoordinates(const Vec3f &source, bool position) {
    return Vec3f(prepareCoordinate(source.x, position), prepareCoordinate(source.y, position), prepareCoordinate(source.z, position));
}

std::unique_ptr<Party> prepareMM8CaptureCoordinates(const Party &source) {
    if (source.pCharacters.gameTitle() != GameTitle::MM8 ||
        source.pCharacters.rosterSize() < MM8PartyRecord::rosterSize || source.pCharacters.empty())
        throw Exception("MM8 capture preparation needs the native fifty retained records and an occupied party");
    auto prepared = std::make_unique<Party>(source);
    prepared->pos = prepareCoordinates(source.pos, true);
    prepared->velocity = prepareCoordinates(source.velocity, false);
    for (size_t roster = 0; roster < prepared->pCharacters.rosterSize(); ++roster)
        for (auto &beacon : prepared->pCharacters.rosterAt(roster).vBeacons)
            if (beacon)
                beacon->_partyPos = prepareCoordinates(beacon->_partyPos, true);
    return prepared;
}
