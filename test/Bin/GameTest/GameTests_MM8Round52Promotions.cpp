#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"

#include "MM8ClericPromotionTestHelpers.h"
#include "MM8DarkElfPromotionTestHelpers.h"
#include "MM8DragonPromotionTestHelpers.h"
#include "MM8KnightRelocationTestHelpers.h"
#include "MM8LichPromotionTestHelpers.h"
#include "MM8MinotaurPromotionTestHelpers.h"
#include "MM8TrollPromotionTestHelpers.h"
#include "MM8VampirePromotionTestHelpers.h"

#include "Engine/Localization.h"
#include "Engine/Tables/AwardTable.h"

class ScopedPromotionNoDamage {
 public:
    ScopedPromotionNoDamage() { engine->config->debug.NoDamage.setValue(true); }
    ~ScopedPromotionNoDamage() { engine->config->debug.NoDamage.setValue(_previous); }

 private:
    bool _previous = engine->config->debug.NoDamage.value();
};

struct CampaignPromotionReward {
    Class source;
    Class target;
    AwardId award;
    int reply;
    int experience = 0;
    ItemId handIn = ITEM_NULL;
    std::optional<QuestBit> completedJournal;
};

static void expectPromotion(EngineController &game, TestController &test, CommonTapeRecorder &tapes, TestMultiTape<DrawnText> &drawn,
                            size_t slot, const CampaignPromotionReward &reward, auto pressTopic) {
    SCOPED_TRACE(reward.reply);
    auto classes = tapes.custom([slot] { return pParty->pCharacters[slot].classType; });
    auto award = tapes.custom([slot, id = reward.award] { return pParty->pCharacters[slot]._achievedAwardsBits.test(id); });
    auto experience = tapes.custom([slot] { return pParty->pCharacters[slot].experience; });
    auto reply = tapes.custom([] { return current_npc_text; });
    auto gold = tapes.gold();
    auto items = tapes.totalItemCount();
    std::optional<TestTape<int>> handIn;
    if (reward.handIn != ITEM_NULL)
        handIn = tapes.totalItemCount(reward.handIn);
    std::optional<TestTape<bool>> journal;
    if (reward.completedJournal)
        journal = tapes.questBit(*reward.completedJournal);

    test.startTaping();
    ScopeGuard stop([&] { test.stopTaping(); });
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pressTopic());

    ASSERT_EQ(classes, tape(reward.source, reward.target));
    EXPECT_EQ(award, tape(false, true));
    EXPECT_EQ(experience.delta(), reward.experience);
    EXPECT_EQ(gold.size(), 1u);
    if (handIn) {
        EXPECT_EQ(*handIn, tape(1, 0));
        EXPECT_EQ(items.delta(), -1);
    } else {
        EXPECT_EQ(items.size(), 1u);
    }
    if (journal)
        EXPECT_EQ(*journal, tape(true, false));
    const auto &expectedReply = pNPCTopics.at(reward.reply - 1).pText;
    ASSERT_FALSE(expectedReply.empty());
    EXPECT_EQ(reply, tape(reply.front(), expectedReply));

    game.goToInventory(slot);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    const auto className = localization->expand(localization->className(reward.target));
    ASSERT_FALSE(className.empty());
    EXPECT_TRUE(std::ranges::any_of(drawn.back(), [&](const DrawnText &line) {
        return line.position == Pointi(16, 33) && line.text.find(className) != std::string::npos;
    }));
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    const auto &awardText = pAwards[reward.award].pText;
    ASSERT_FALSE(awardText.empty());
    EXPECT_TRUE(std::ranges::any_of(drawn.back(), [&](const DrawnText &line) {
        return line.text == awardText;
    }));
    game.goToGame();
}

static void prepareLaterRecruit(Class source, AwardId award) {
    auto &recruit = pParty->pCharacters.back();
    recruit.classType = source;
    recruit._achievedAwardsBits.reset(award);
}

enum class PromotionAlliance { DRAGON_HUNTERS, DRAGONS };

static void promoteThroughAlliance(EngineController &game, TestController &test, CommonTapeRecorder &tapes, PromotionAlliance alliance) {
    namespace knight = knight_relocation_test;
    namespace dragon = dragon_test;
    const bool alliedWithDragons = alliance == PromotionAlliance::DRAGONS;
    const auto knightSite = alliedWithDragons ? knight::Site::MAIN_ROOM : knight::Site::RELOCATED_COUNCIL;
    const auto dragonSite = alliedWithDragons ? dragon::Site::RELOCATED_COUNCIL : dragon::Site::MAIN_CAVE;
    constexpr auto dragonAlliance = static_cast<QuestBit>(22);
    constexpr auto hunterAlliance = static_cast<QuestBit>(21);
    ASSERT_NO_FATAL_FAILURE(createNativePromotionHero(game));
    ScopedPromotionNoDamage noDamage;
    auto drawn = tapes.drawnTexts();

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([&] {
        knight::initializeNative();
        knight::giveItem(knight::order[0]);
        pParty->_questBits.set(dragonAlliance, alliedWithDragons);
    }));
    ASSERT_NO_FATAL_FAILURE(knight::prepareSite(game, knightSite));
    ASSERT_NO_FATAL_FAILURE(knight::enterHouse(game, knightSite));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 0, {
        CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION, knight::promotedAward, alliedWithDragons ? 71 : 70, 50000, knight::questItem, knight::activeQuest
    }, [&] { knight::choose(game, knightSite, knight::initialEvent); }));
    prepareLaterRecruit(CLASS_MM8_KNIGHT, knight::promotedAward);
    ASSERT_NO_FATAL_FAILURE(knight::enterHouse(game, knightSite));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION, knight::promotedAward, 924
    }, [&] { knight::choose(game, knightSite, knight::followupEvent); }));

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([&] {
        dragon::initializeNative();
        dragon::giveItem(dragon::order[0]);
        pParty->_questBits.set(hunterAlliance, !alliedWithDragons);
    }));
    ASSERT_NO_FATAL_FAILURE(dragon::prepareSite(game, dragonSite));
    ASSERT_NO_FATAL_FAILURE(dragon::enterHouse(game, dragonSite));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 0, {
        CLASS_MM8_DRAGON, CLASS_MM8_GREAT_WYRM, dragon::promotedAward, alliedWithDragons ? 79 : 80, 35000, dragon::questItem, dragon::activeQuest
    }, [&] { dragon::choose(game, dragonSite, dragon::initialEvent); }));
    prepareLaterRecruit(CLASS_MM8_DRAGON, dragon::promotedAward);
    ASSERT_NO_FATAL_FAILURE(dragon::enterHouse(game, dragonSite));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_DRAGON, CLASS_MM8_GREAT_WYRM, dragon::promotedAward, 926
    }, [&] { dragon::choose(game, dragonSite, dragon::followupEvent); }));
}

GAME_TEST(MM8CampaignPromotions, DragonHunterAlliancePromotesKnightAtCouncilAndDragonAtCave) {
    // The Dragon Hunter alliance moves the Knight promoter and changes the Dragon's reward reply.
    ASSERT_NO_FATAL_FAILURE(promoteThroughAlliance(game, test, tapes, PromotionAlliance::DRAGON_HUNTERS));
}

GAME_TEST(MM8CampaignPromotions, DragonAlliancePromotesKnightAtRoomAndDragonAtCouncil) {
    // The Dragon alliance moves the Dragon promoter and changes the Knight's reward reply.
    ASSERT_NO_FATAL_FAILURE(promoteThroughAlliance(game, test, tapes, PromotionAlliance::DRAGONS));
}

GAME_TEST(MM8CampaignPromotions, LaterRecruitsUseTheResidentTopicsWithPriorPartyAwards) {
    // An award on the first party member opens the Dark Elf, Troll and Lich follow-up rewards.
    namespace de = dark_elf_test;
    namespace troll = troll_test;
    namespace lich = lich_test;
    ASSERT_NO_FATAL_FAILURE(createNativePromotionHero(game));
    ScopedPromotionNoDamage noDamage;
    auto drawn = tapes.drawnTexts();

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([] {
        de::initializeNative();
        pParty->pCharacters.front()._achievedAwardsBits.set(de::darkElfHonoraryAward);
    }));
    ASSERT_NO_FATAL_FAILURE(de::enterFollowup(game));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_DARK_ELF, CLASS_MM8_PATRIARCH, de::promotedAward, 920, 0, ITEM_NULL, de::activeQuest
    }, [&] { de::choose(game, de::followupEvent); }));

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([] {
        troll::initializeNative();
        pParty->pCharacters.front()._achievedAwardsBits.set(troll::trollHonoraryAward);
    }));
    ASSERT_NO_FATAL_FAILURE(troll::enterHouse(game, true));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_TROLL, CLASS_MM8_WAR_TROLL, troll::promotedAward, 922
    }, [&] { troll::choose(game, troll::followupEvent); }));

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([] {
        lich::initializeNative();
        for (size_t slot = 0; slot < 4; ++slot)
            pParty->pCharacters[slot].classType = CLASS_MM8_CLERIC;
        pParty->pCharacters.front()._achievedAwardsBits.set(lich::lichHonoraryAward);
        lich::giveItem(lich::order[4], lich::jar);
    }));
    ASSERT_NO_FATAL_FAILURE(lich::enterHouse(game, true));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_NECROMANCER, CLASS_MM8_LICH, lich::promotedAward, 930, 0, lich::jar
    }, [&] { lich::choose(game, lich::followupEvent); }));
}

GAME_TEST(MM8CampaignPromotions, LaterRecruitsUseTheTopicsUnlockedByTheFirstPromotion) {
    // Cleric, Vampire and Minotaur promoters offer their follow-up only after the party's initial hand-in.
    namespace cleric = cleric_test;
    namespace vampire = vampire_test;
    namespace minotaur = minotaur_test;
    ASSERT_NO_FATAL_FAILURE(createNativePromotionHero(game));
    ScopedPromotionNoDamage noDamage;
    auto drawn = tapes.drawnTexts();

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([] {
        cleric::initializeNative();
        cleric::giveItem(cleric::order[0]);
    }));
    ASSERT_NO_FATAL_FAILURE(cleric::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(cleric::choose(game, cleric::initialEvent));
    prepareLaterRecruit(CLASS_MM8_CLERIC, cleric::promotedAward);
    ASSERT_NO_FATAL_FAILURE(cleric::enterHouse(game));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_CLERIC, CLASS_MM8_PRIEST_OF_LIGHT, cleric::promotedAward, 928
    }, [&] { cleric::choose(game, cleric::followupEvent); }));

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([] {
        vampire::initializeNative();
        vampire::giveItem(vampire::order[0]);
        vampire::giveItem(vampire::order[0], vampire::secondQuestItem);
    }));
    ASSERT_NO_FATAL_FAILURE(vampire::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(vampire::choose(game, vampire::initialEvent));
    prepareLaterRecruit(CLASS_MM8_VAMPIRE, vampire::promotedAward);
    ASSERT_NO_FATAL_FAILURE(vampire::enterHouse(game));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_VAMPIRE, CLASS_MM8_NOSFERATU, vampire::promotedAward, 932
    }, [&] { vampire::choose(game, vampire::followupEvent); }));

    ASSERT_NO_FATAL_FAILURE(game.runGameRoutine([] {
        minotaur::initializeNative();
        minotaur::giveItem(minotaur::order[0]);
        minotaur::giveItem(minotaur::order[0], minotaur::secondQuestItem);
    }));
    ASSERT_NO_FATAL_FAILURE(minotaur::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(minotaur::choose(game, minotaur::initialEvent));
    prepareLaterRecruit(CLASS_MM8_MINOTAUR, minotaur::promotedAward);
    ASSERT_NO_FATAL_FAILURE(minotaur::enterHouse(game));
    ASSERT_NO_FATAL_FAILURE(expectPromotion(game, test, tapes, drawn, 4, {
        CLASS_MM8_MINOTAUR, CLASS_MM8_MINOTAUR_LORD, minotaur::promotedAward, 934
    }, [&] { minotaur::choose(game, minotaur::followupEvent); }));
}
