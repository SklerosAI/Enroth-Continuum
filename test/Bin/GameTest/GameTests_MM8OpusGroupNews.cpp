#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Interaction.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIDialogue.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

struct GroupNewsActor {
    int id = -1;
    Vec3f offset;
    int yaw = 0;
};

static bool hasGroupNews(const Actor &actor) {
    if (actor.npcId != 0 || actor.group >= pNPCStats->pGroups.size())
        return false;
    const uint16_t phrase = pNPCStats->pGroups[actor.group];
    return phrase && phrase < pNPCStats->pCatchPhrases.size() && !pNPCStats->pCatchPhrases[phrase].empty();
}

static void approachGroupNewsActor(EngineController &game, const GroupNewsActor &target) {
    game.teleportTo(engine->_currentLoadedMapId, pActors[target.id].pos - target.offset, target.yaw); // Declared spatial fixture.
}

static bool keyboardPicksActor(int id) {
    return engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter,
        &vis_door_filter).pid == Pid::actor(id);
}

static bool mousePicksActorInRange(int id) {
    const auto picked = engine->PickMouseForTargeting();
    return picked.pid == Pid::actor(id) && picked.depth < engine->config->gameplay.MouseInteractionDepth.value();
}

static std::optional<GroupNewsActor> reachableAuthoredGroupNewsActor(EngineController &game) {
    std::vector<std::pair<float, int>> candidates;
    for (Actor &actor : pActors) {
        if (actor.aiState == Summoned || !hasGroupNews(actor) || !CanInteractWithActor(actor.id))
            continue;
        float nearest = std::numeric_limits<float>::max();
        for (Actor &other : pActors)
            if (other.id != actor.id && other.CanAct())
                nearest = std::min(nearest, (other.pos - actor.pos).length());
        candidates.emplace_back(-nearest, actor.id); // Most isolated first, so another billboard is least likely to win a pick.
    }
    std::ranges::sort(candidates);
    constexpr float distance = 180;
    const std::array<std::pair<Vec3f, int>, 4> sides = {{
        {Vec3f(distance, 0, 0), 0}, {Vec3f(0, distance, 0), 90}, {Vec3f(-distance, 0, 0), 180}, {Vec3f(0, -distance, 0), 270}}};
    for (const auto &[isolation, id] : candidates) {
        for (const auto &[offset, yaw] : sides) {
            const GroupNewsActor target{id, offset, yaw};
            approachGroupNewsActor(game, target);
            if (!keyboardPicksActor(id))
                continue;
            try {
                game.pointMouseAtActor(id);
            } catch (const std::exception &) {
                continue;
            }
            if (mousePicksActorInRange(id) && hasGroupNews(pActors[id]) && CanInteractWithActor(id))
                return target;
        }
    }
    return std::nullopt;
}

static std::vector<std::array<int, 3>> npcPayloadWords() {
    std::vector<std::array<int, 3>> result;
    for (const NPCData &npc : pNPCStats->pNPCData)
        result.push_back({npc.fame, npc.field_24, npc.newsTopic});
    return result;
}

static std::string withoutWhitespace(std::string_view text) {
    std::string result;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            result.push_back(c);
    return result;
}

static void closeGroupNews(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    for (int frame = 0; frame < 4 && pGUIWindow_BranchlessDialogue; ++frame)
        game.tick(); // The window queues its own close, which the following message pass releases.
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8OpusGroupNews, StreetActorWithoutNpcSpeaksOnlyItsGroupsCurrentNews) {
    // A friendly street actor with no NPC record speaks the news its group holds at that moment. A changed group speaks
    // its new phrase, a group without news opens nothing, and the NPC records' own fame and news words never take part.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true); // Isolated dialogue witness, not a combat journey.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_TRUE(pParty->hasActiveCharacter());

    const std::optional<GroupNewsActor> found = reachableAuthoredGroupNewsActor(game);
    ASSERT_TRUE(found) << "No authored out01 friendly npcId0 actor with selected group news accepted both click and Space picks";
    const GroupNewsActor target = *found;
    const int id = target.id;
    const unsigned int group = pActors[id].group;
    const uint16_t authoredNews = pNPCStats->pGroups[group];
    const std::string authoredPhrase = pNPCStats->pCatchPhrases[authoredNews];
    uint16_t changedNews = 0;
    for (size_t i = 1; i < pNPCStats->pCatchPhrases.size() && !changedNews; ++i)
        if (!pNPCStats->pCatchPhrases[i].empty() &&
            withoutWhitespace(pNPCStats->pCatchPhrases[i]) != withoutWhitespace(authoredPhrase))
            changedNews = static_cast<uint16_t>(i);
    ASSERT_NE(changedNews, 0) << "The selected news table needs a second distinct nonempty definition";
    const std::string changedPhrase = pNPCStats->pCatchPhrases[changedNews];

    const auto originalPayload = npcPayloadWords();
    ScopeGuard restore([&] {
        pNPCStats->pGroups[group] = authoredNews;
        for (size_t row = 0; row < pNPCStats->pNPCData.size(); ++row) {
            pNPCStats->pNPCData[row].fame = originalPayload[row][0];
            pNPCStats->pNPCData[row].field_24 = originalPayload[row][1];
            pNPCStats->pNPCData[row].newsTopic = originalPayload[row][2];
        }
    });
    // Declared personal-payload canary on every record past the neutral row0 sentinel. Each claims to tell the changed
    // news, so a consumer reading personal storage instead of the group would show it in the first and last steps.
    for (size_t row = 1; row < pNPCStats->pNPCData.size(); ++row) {
        pNPCStats->pNPCData[row].fame = -static_cast<int>(row);
        pNPCStats->pNPCData[row].field_24 = 1;
        pNPCStats->pNPCData[row].newsTopic = changedNews;
    }

    auto screen = tapes.screen();
    auto messages = tapes.uiMessages();
    auto drawn = tapes.allGUIWindowsText();
    auto shown = tapes.custom([] {
        const bool catchphrase = pGUIWindow_BranchlessDialogue && current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG &&
            pGUIWindow_BranchlessDialogue->opcode() == EVENT_Invalid && !pGUIWindow_BranchlessDialogue->continuation() &&
            !pGUIWindow_BranchlessDialogue->mm8Question();
        return catchphrase ? branchless_dialogue_str : std::string();
    });
    auto retained = tapes.custom([] { return branchless_dialogue_str; });
    auto news = tapes.custom([group] { return pNPCStats->pGroups[group]; });
    auto otherGroups = tapes.custom([group] {
        std::vector<uint16_t> result;
        for (size_t other = 0; other < pNPCStats->pGroups.size(); ++other)
            if (other != group)
                result.push_back(pNPCStats->pGroups[other]);
        return result;
    });
    auto speaker = tapes.custom([] { return speakingNpcId; });
    auto actorNpc = tapes.custom([id] { return pActors[id].npcId; });
    auto actorGroup = tapes.custom([id] { return pActors[id].group; });
    auto payload = tapes.custom([] { return npcPayloadWords(); });
    test.startTaping();

    approachGroupNewsActor(game, target);
    game.pointMouseAtActor(id);
    ASSERT_TRUE(mousePicksActorInRange(id));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    ASSERT_NO_FATAL_FAILURE(closeGroupNews(game));

    pNPCStats->pGroups[group] = changedNews; // Declared group fixture, the value a SetNPCGroupNews script stores.
    approachGroupNewsActor(game, target);
    ASSERT_TRUE(keyboardPicksActor(id));
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    ASSERT_NO_FATAL_FAILURE(closeGroupNews(game));

    pNPCStats->pGroups[group] = 0; // Declared group fixture, a group whose news a script cleared.
    approachGroupNewsActor(game, target);
    ASSERT_TRUE(keyboardPicksActor(id));
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();

    EXPECT_EQ(shown, tape(std::string(), authoredPhrase, std::string(), changedPhrase, std::string()));
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BRANCHLESS_NPC_DIALOG, SCREEN_GAME, SCREEN_BRANCHLESS_NPC_DIALOG, SCREEN_GAME));
    for (const std::string &phrase : {authoredPhrase, changedPhrase})
        EXPECT_TRUE(drawn.flatten().contains([&](const std::string &text) { return withoutWhitespace(text) == withoutWhitespace(phrase); }));
    ASSERT_GE(retained.size(), 2);
    EXPECT_EQ(retained[retained.size() - 2], authoredPhrase);
    EXPECT_EQ(retained.back(), changedPhrase); // The closed window's text outlives it, and the cleared group never shows it.
    EXPECT_EQ(messages.flatten().count(UIMSG_Game_Action), 2);
    EXPECT_MISSES(messages.flatten(), UIMSG_StartNPCDialogue);
    EXPECT_EQ(news, tape(authoredNews, changedNews, static_cast<uint16_t>(0)));
    EXPECT_EQ(otherGroups.size(), 1);
    EXPECT_EQ(speaker, tape(0));
    EXPECT_EQ(actorNpc, tape(static_cast<int16_t>(0)));
    EXPECT_EQ(actorGroup, tape(group));
    EXPECT_EQ(payload.size(), 1);
}

GAME_TEST(MM8OpusGroupNews, ClosingStreetNewsDoesNotSayNothingHere) {
    // "Nothing here" showed on the status bar after a street actor's news window was closed.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const std::optional<GroupNewsActor> found = reachableAuthoredGroupNewsActor(game);
    ASSERT_TRUE(found);
    auto status = tapes.statusBar();
    auto screen = tapes.screen();
    auto shown = tapes.custom([] { return pGUIWindow_BranchlessDialogue ? branchless_dialogue_str : std::string(); });
    test.startTaping();
    approachGroupNewsActor(game, *found);
    game.pointMouseAtActor(found->id);
    ASSERT_TRUE(mousePicksActorInRange(found->id));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    ASSERT_NO_FATAL_FAILURE(closeGroupNews(game));
    test.stopTaping();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BRANCHLESS_NPC_DIALOG, SCREEN_GAME));
    EXPECT_EQ(shown, tape(std::string(), pNPCStats->pCatchPhrases[pNPCStats->pGroups[pActors[found->id].group]], std::string()));
    EXPECT_MISSES(status, "Nothing here");
}

GAME_TEST(MM8OpusGroupNews, StreetNewsPanelSpansTheViewAndSitsOnTheBaseBar) {
    // A street actor's news panel stopped two thirds across the view and 15 pixels above the base bar, with descenders on its edge.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const std::optional<GroupNewsActor> found = reachableAuthoredGroupNewsActor(game);
    ASSERT_TRUE(found);
    auto quads = tapes.hudQuads();
    auto textBounds = tapes.textBounds();
    test.startTaping();
    approachGroupNewsActor(game, *found);
    game.pointMouseAtActor(found->id);
    ASSERT_TRUE(mousePicksActorInRange(found->id));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    const auto leather = std::ranges::find_if(quads.back(), [](const DrawnQuad &quad) { return ascii::noCaseEquals(quad.texture, "leather"); });
    ASSERT_NE(leather, quads.back().end());
    const int top = leather->position.y;
    EXPECT_EQ(leather->position.x, 8);
    EXPECT_TRUE(quads.back().contains([&](const DrawnQuad &quad) {
        return ascii::noCaseEquals(quad.texture, "endcap") && quad.position == Pointi(8, top - 5);
    }));
    const int bottom = mm8HudViewport.y + mm8HudViewport.h;
    const auto news = std::ranges::find(textBounds.back(), Recti(0, 0, 632, bottom), &DrawnTextBounds::frame);
    ASSERT_NE(news, textBounds.back().end());
    EXPECT_EQ(withoutWhitespace(news->text), withoutWhitespace(branchless_dialogue_str));
    EXPECT_GE(news->bounds.x, 12);
    EXPECT_LE(news->bounds.x + news->bounds.w, 632);
    EXPECT_GE(news->bounds.y, top);
    EXPECT_EQ(news->bounds.y + news->bounds.h, bottom - 2);
}

GAME_TEST(MM8OpusGroupNews, StreetNewsCoversTheStripLeftOfTheView) {
    // The 3D world showed in the strip left of the view under a street actor's news.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const std::optional<GroupNewsActor> found = reachableAuthoredGroupNewsActor(game);
    ASSERT_TRUE(found);
    auto quads = tapes.hudQuads();
    auto screen = tapes.screen();
    test.startTaping();
    approachGroupNewsActor(game, *found);
    game.pointMouseAtActor(found->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BRANCHLESS_NPC_DIALOG));
    EXPECT_FALSE(quads.front().contains([](const DrawnQuad &quad) { return quad.texture == "ib-8pxbar"; }));
    const auto &frame = quads.back();
    const auto bar = std::ranges::find(frame, DrawnQuad("ib-8pxbar", {0, 23}));
    ASSERT_NE(bar, frame.end());
    EXPECT_NE(std::find(bar, frame.end(), DrawnQuad("topbar", {0, 0})), frame.end()); // The top bar covers the side bar's first rows.
}

GAME_TEST(MM8OpusGroupNews, DISABLED_CaptureStreetNews) {
    // A street actor's news panel over the 3D view.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const std::optional<GroupNewsActor> found = reachableAuthoredGroupNewsActor(game);
    ASSERT_TRUE(found);
    approachGroupNewsActor(game, *found);
    game.pointMouseAtActor(found->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
