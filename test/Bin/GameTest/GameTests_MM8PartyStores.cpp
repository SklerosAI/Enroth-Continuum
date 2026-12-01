#include <array>
#include <memory>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"

#include "Utility/Memory/Blob.h"

GAME_TEST(MM8PartyStores, DetachedCompositionFitsGameControlStackWithoutPublishing) {
    // Synthetic backing exercises the complete staged owner graph on the bounded game-control stack.
    // It is not a native new-game initializer or a campaign save fixture.
    MM8PartyRecord original(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        MM8CharacterRecord character;
        character.setName("Synthetic" + std::to_string(index));
        character.setClassType(CLASS_MM8_KNIGHT);
        character.setBaseLevel(1);
        original.replaceCharacter(index, character);
    }
    const std::array<int, 2> members = {0, 49};
    original.setActiveRosterIndexes(members);
    MM8PartyGlobals globals;
    globals.playingTimeTicks = Time::fromHours(9).ticks();
    replaceMM8PartyGlobals(globals, &original);
    const Party *liveParty = pParty;
    const size_t liveCount = pParty->pCharacters.size();
    const auto liveTime = pParty->GetPlayingTime();
    auto projected = std::make_unique<MM8PartyFieldProjection>(original, mm8::portraitRules(), mm8::liveInventoryContext());
    EXPECT_EQ(projected->party().pCharacters.rosterIdAt(1), 49);
    EXPECT_EQ(projected->party().mm8SpellBooksInGuilds.at(33).size(), 12);
    const auto captured = projected->capture();
    EXPECT_EQ(std::string(reinterpret_cast<const char *>(captured.bytes().data()), captured.bytes().size()),
              std::string(reinterpret_cast<const char *>(original.bytes().data()), original.bytes().size()));
    EXPECT_EQ(pParty, liveParty);
    EXPECT_EQ(pParty->pCharacters.size(), liveCount);
    EXPECT_EQ(pParty->GetPlayingTime(), liveTime);
}
