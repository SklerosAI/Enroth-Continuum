#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>

#include "Testing/Game/CommonTapeRecorder.h"
#include "Testing/Game/TestController.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/MM8HudLayout.h"

#include "Library/Color/ColorTable.h"

#include "Utility/Math/TrigLut.h"

namespace artifact_minimap_test {

inline void grantWizardEye() {
    pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 0, 0, -1);
}

inline Pointi minimapPoint(Vec3f position) {
    Recti rect(488, 16, 137, 117);
    if (engine->gameTitle() == GameTitle::MM6)
        rect = mm6HudMinimapRect;
    else if (engine->gameTitle() == GameTitle::MM8)
        rect = mm8HudMinimapDrawRect(engine->config->gameplay.FixMM8MinimapCentering.value());
    const Pointi center = rect.center();
    const int zoom = viewparams->uMinimapZoom;
    return {static_cast<int>(center.x + (position.x - pParty->pos.x) * zoom / 65536.0f),
            static_cast<int>(center.y - (position.y - pParty->pos.y) * zoom / 65536.0f)};
}

inline std::optional<Color> artifactDotAt(const AccessibleVector<DrawnSegment> &frame, Vec3f position) {
    const Pointi point = minimapPoint(position);
    const auto found = std::ranges::find_if(frame, [&](const DrawnSegment &segment) {
        return segment.start.x == point.x && segment.end.x == point.x && segment.start.y <= point.y && segment.end.y > point.y &&
               (segment.color == colorTable.Lilac || segment.color == ui_game_minimap_artifact_color);
    });
    return found == frame.end() ? std::nullopt : std::optional(found->color);
}

inline bool hasArtifact(const Chest &chest) {
    return std::ranges::any_of(chest.inventory.entries(), [](auto entry) { return isArtifactOrRelicItem(entry->itemId); });
}

inline bool hasTierSixMarker(const Chest &chest) {
    return std::ranges::any_of(chest.inventory.entries(), [](auto entry) { return entry->itemId == ITEM_RANDOM_LEVEL_6; });
}

inline void checkCorpse(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const TestMultiTape<DrawnSegment> &lines,
                        MonsterId monster, ItemId artifact, bool modOn, bool showPotential = true) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *corpse = game.spawnMonster(pParty->pos + ahead * 450, monster, SPAWN_DUMMY);
    ASSERT_NE(corpse, nullptr);
    corpse->aiState = Dead;
    corpse->hp = 0;
    corpse->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_6;
    corpse->monsterInfo.treasureType = RANDOM_ITEM_ANY;
    corpse->monsterInfo.treasureDropChance = 50;
    corpse->monsterInfo.goldDiceRolls = 1;
    corpse->monsterInfo.goldDiceSides = 1;
    corpse->UpdateAnimation();
    const int id = corpse->id;
    const auto gold = tapes.custom([] { return pParty->GetGold(); });
    const auto state = tapes.custom([=] { return pActors[id].aiState; });
    const auto wizardEye = tapes.custom([] { return pParty->wizardEyeActive() ? pParty->wizardEyeSkillLevel() : MASTERY_NONE; });
    const auto lilac = modOn && showPotential ? std::optional(colorTable.Lilac) : std::nullopt;
    const auto purple = modOn ? std::optional(ui_game_minimap_artifact_color) : std::nullopt;
    test.startTaping();
    game.tick();
    EXPECT_EQ(artifactDotAt(lines.back(), corpse->pos), std::nullopt);
    grantWizardEye();
    game.tick();
    EXPECT_EQ(wizardEye, tape(MASTERY_NONE, MASTERY_NOVICE));
    EXPECT_EQ(artifactDotAt(lines.back(), corpse->pos), lilac);

    corpse->attributes |= ACTOR_CORPSE_LOOT_ROLLED; // Legacy saves can contain a resolved corpse with no item.
    game.tick();
    EXPECT_EQ(artifactDotAt(lines.back(), corpse->pos), std::nullopt);
    corpse->items[2] = Item(artifact);
    game.tick();
    EXPECT_EQ(artifactDotAt(lines.back(), corpse->pos), purple);

    corpse->items[2].Reset();
    game.pointMouseAtActor(id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(state, tape(Dead, Removed));
    EXPECT_EQ(gold.adjacentDeltas(), tape<int64_t>(1));
    EXPECT_EQ(artifactDotAt(lines.back(), corpse->pos), std::nullopt);
    test.stopTaping();
}

} // namespace artifact_minimap_test
