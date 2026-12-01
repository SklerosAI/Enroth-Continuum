#include <algorithm>
#include <array>
#include <memory>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyHeader.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Utility/Exception.h"

UNIT_TEST(MM8SessionBacking, FreshReceiptIsMintedExplicitlyAndBoundToItsOriginalParty) {
    clearMM8SessionBacking();
    auto source = std::make_unique<Party>();
    source->pCharacters.configureForTitle(GameTitle::MM8);
    source->height = 180;
    source->mm8DefaultHeight = 192;
    EXPECT_THROW(retainMM8NewSessionBacking(*source), Exception);
    EXPECT_THROW(retainMM8SessionPacket(*source), Exception);
    beginMM8NewSessionBacking(*source);
    EXPECT_FALSE(retainMM8SessionPacket(*source));
    const auto backing = retainMM8NewSessionBacking(*source);
    EXPECT_EQ(readMM8PartyHeader(backing).height, 180);
    EXPECT_EQ(readMM8PartyHeader(backing).defaultHeight, 192);
    source->height = 150;
    EXPECT_EQ(readMM8PartyHeader(retainMM8NewSessionBacking(*source)).height, 180); // Receipt owns reset-phase bytes.
    EXPECT_THROW(retainMM8ImportedSessionBacking(*source), Exception);
    auto copy = std::make_unique<Party>(*source);
    EXPECT_THROW(retainMM8ImportedSessionBacking(*copy), Exception);
    EXPECT_THROW(retainMM8NewSessionBacking(*copy), Exception);
    EXPECT_THROW(retainMM8SessionPacket(*copy), Exception);
    source->pCharacters.setActiveRosterIds(std::array<size_t, 3>{0, 49, 7});
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*source)); // Subsequent recruitment does not change the session origin.
    clearMM8SessionBacking();
    EXPECT_THROW(retainMM8NewSessionBacking(*source), Exception);
    EXPECT_THROW(retainMM8SessionPacket(*source), Exception);
}

UNIT_TEST(MM8SessionBacking, ImportedAndForeignOwnersCannotUseTheFreshCapturePath) {
    clearMM8SessionBacking();
    auto source = std::make_unique<Party>();
    source->pCharacters.configureForTitle(GameTitle::MM8);
    beginMM8NewSessionBacking(*source);
    auto backing = retainMM8NewSessionBacking(*source);
    beginMM8ImportedSessionBacking(*source, backing);
    EXPECT_THROW(retainMM8SessionPacket(*source), Exception); // Partial imported backing never becomes fresh.
    EXPECT_TRUE(std::ranges::equal(retainMM8ImportedSessionBacking(*source).bytes(), backing.bytes()));
    EXPECT_THROW(retainMM8NewSessionBacking(*source), Exception);
    auto foreign = std::make_unique<Party>();
    foreign->pCharacters.configureForTitle(GameTitle::MM7);
    EXPECT_THROW(beginMM8NewSessionBacking(*foreign), Exception);
    EXPECT_THROW(beginMM8ImportedSessionBacking(*foreign, backing), Exception);
    EXPECT_THROW(retainMM8NewSessionBacking(*foreign), Exception);
    EXPECT_THROW(retainMM8NewSessionBacking(*source), Exception);
    clearMM8SessionBacking();
}

UNIT_TEST(MM8SessionBacking, InvalidNewGameBoundaryCannotReplaceAnExistingReceipt) {
    clearMM8SessionBacking();
    auto source = std::make_unique<Party>();
    source->pCharacters.configureForTitle(GameTitle::MM8);
    beginMM8NewSessionBacking(*source);
    auto other = std::make_unique<Party>(*source);
    other->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 1});
    EXPECT_THROW(beginMM8NewSessionBacking(*other), Exception);
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*source));
    clearMM8SessionBacking();
}
