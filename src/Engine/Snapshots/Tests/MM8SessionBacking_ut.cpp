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

UNIT_TEST(MM8SessionBacking, AdditionalBodiesRetainOriginalPartyProvenanceWithoutMintingAnotherReceipt) {
    clearMM8SessionBacking();
    auto source = std::make_unique<Party>();
    source->pCharacters.configureForTitle(GameTitle::MM8);
    beginMM8NewSessionBacking(*source);
    const auto original = retainMM8NewSessionBacking(*source);
    const std::array<Character, 1> bodies{};
    const std::array<MM8ForkCharacterBinding, 1> bindings{{{"example:recruit", "example:knight", 1, 50}}};
    const std::array<uint8_t, 1> paid{};
    source->pCharacters = source->pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
    source->pCharacters.setActiveRosterIds(std::array<size_t, 1>{50});
    EXPECT_TRUE(std::ranges::equal(retainMM8NewSessionBacking(*source).bytes(), original.bytes()));
    EXPECT_FALSE(retainMM8SessionPacket(*source));
    EXPECT_THROW(beginMM8NewSessionBacking(*source), Exception);
    EXPECT_THROW(beginMM8ImportedSessionBacking(*source, original), Exception); // Partial native bytes cannot own extras.
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*source)); // Failed replacement preserves the old receipt.
    auto foreign = std::make_unique<Party>(*source);
    EXPECT_THROW(retainMM8NewSessionBacking(*foreign), Exception);
    clearMM8SessionBacking();
    EXPECT_THROW(retainMM8NewSessionBacking(*source), Exception);
}
