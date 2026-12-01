#pragma once

#include <cassert>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <vector>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Random/Random.h"
#include "Utility/Exception.h"

namespace bookshelf_test {

// Position before replacing grng, so world loading/approach draws cannot consume shelf choices.
inline bool pointAtBookshelf(EngineController &game, int eventId) {
    const MapId map = engine->_currentLoadedMapId;
    for (float distance : {150.0f, 250.0f, 100.0f, 350.0f}) {
        for (int faceId = 0; faceId < static_cast<int>(pIndoor->faces.size()); ++faceId) {
            const BLVFace &face = pIndoor->faces[faceId];
            const Vec2f normal = face.facePlane.normal.xy();
            if (face.eventId != eventId || !face.Clickable() || normal.length() <= 0.5f)
                continue;
            const Vec2f offset = normal / normal.length() * distance;
            Vec3f position = face.boundingBox.center() + Vec3f(offset.x, offset.y, 0);
            int sectorId = 0;
            position.z = GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
            if (position.z <= -29000 || position.z > face.boundingBox.z2 + 50 || position.z + 400 < face.boundingBox.z1)
                continue;
            const int yaw = std::lround(std::atan2(-offset.y, -offset.x) * 180 / std::numbers::pi);
            for (int pitch : {0, -25, 25}) {
                game.teleportTo(map, position, yaw, pitch);
                try {
                    game.pointMouseAtFace(faceId);
                    return true;
                } catch (const Exception &) {
                    // Another native face can occlude this approach; try the next one.
                }
            }
        }
    }
    return false;
}

class ScopedBookshelfRng : public RandomEngine {
 public:
    explicit ScopedBookshelfRng(std::initializer_list<int> choices, std::optional<int> recipient = {}) :
        _previous(grng), _choices(choices), _recipient(recipient) {
        for (int choice : _choices)
            assert(choice >= 0 && choice < 6);
        assert(!_recipient || (*_recipient >= 0 && *_recipient < 2));
        grng = this;
    }
    ~ScopedBookshelfRng() override { grng = _previous; }
    ScopedBookshelfRng(const ScopedBookshelfRng &) = delete;
    ScopedBookshelfRng &operator=(const ScopedBookshelfRng &) = delete;

    float randomFloat() override { return _previous->randomFloat(); }
    int random(int hi) override {
        _bounds.push_back(hi);
        if (hi == 6 && _next < _choices.size()) {
            return _choices[_next++];
        }
        if (hi == 2 && _recipient) {
            const int result = *_recipient;
            _recipient.reset();
            return result;
        }
        return _previous->random(hi);
    }
    int peek(int hi) const override {
        if (hi == 6 && _next < _choices.size())
            return _choices[_next];
        return hi == 2 && _recipient ? *_recipient : _previous->peek(hi);
    }
    void seed(int seedValue) override { _previous->seed(seedValue); }
    bool consumed() const { return _next == _choices.size() && !_recipient; }
    const std::vector<int> &bounds() const { return _bounds; }

 private:
    RandomEngine *_previous;
    std::vector<int> _choices;
    size_t _next = 0;
    std::optional<int> _recipient;
    std::vector<int> _bounds;
};

} // namespace bookshelf_test
