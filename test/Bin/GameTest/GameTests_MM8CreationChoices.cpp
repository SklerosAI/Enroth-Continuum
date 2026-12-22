#include <algorithm>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/MM8PartyCreation.h"

// CLASS-02 native face/voice choices through one ordinary New Game panel.
// Declared prerequisites: Main Menu New Game with the selected native resources only. There is no registered
// appearance, no explicit player-creation form and no opt-in Minotaur default, so each face links its own native family.
// Expectations come from the immutable selected portrait definitions copied before any input. Native table facts
// still need the parent's private verification. The seven per-family completions in MM8CreationPoints are reused,
// not repeated here.

namespace creation_choices {

struct Choice {
    int face = -1;
    int voice = -1;
    Sex sex = SEX_MALE;
    Sex voiceSex = SEX_MALE;
    mm8::ClassFormIdentity identity;
    int nativeClassType = -1;
    bool appearance = false;
    bool operator==(const Choice &) const = default;
};

static Choice choice() {
    const auto &hero = pParty->pCharacters.rosterAt(0);
    const auto native = mm8::nativeClass(hero.classType);
    return {hero.uCurrentFace, hero.uVoiceID, hero.uSex, hero.GetSexByVoice(), mm8::characterClassIdentity(hero),
            native ? *native : -1, static_cast<bool>(hero.mm8Appearance)};
}

static Choice expectedChoice(const mm8::PortraitRules &portraits, int face, int voice) {
    const int native = portraits.nativeClasses.at(face);
    return {face, voice, portraits.sexes.at(face), portraits.sexes.at(voice), {native, std::nullopt}, native, false};
}

// Ascending starting voices of one sex. The arrows wrap at the last starting voice.
static std::vector<int> sameSexVoices(const mm8::PortraitRules &portraits, Sex sex) {
    std::vector<int> result;
    for (int voice = 0; voice < mm8::kStartingFaceCount; ++voice)
        if (portraits.sexes.at(voice) == sex)
            result.push_back(voice);
    return result;
}

// Unnamed quads drawn directly after the unnamed body-panel backdrop at its native corner, i.e. the fitted body layers.
static int bodyLayersDrawn(const AccessibleVector<DrawnQuad> &quads) {
    const auto backdrop = std::ranges::find_if(quads, [](const DrawnQuad &quad) {
        return quad.texture.empty() && quad.position == Pointi(454, 55);
    });
    if (backdrop == quads.end())
        return -1;
    int count = 0;
    for (auto quad = std::next(backdrop); quad != quads.end() && quad->texture.empty(); ++quad)
        ++count;
    return count;
}

} // namespace creation_choices

GAME_TEST(MM8CreationChoices, NativeFaceAndVoiceArrowsCycleEveryStartingChoiceBeforeOneChosenNewGame) {
    using creation_choices::Choice;
    using creation_choices::choice;
    using creation_choices::expectedChoice;
    using creation_choices::sameSexVoices;
    using creation_choices::bodyLayersDrawn;
    constexpr int count = mm8::kStartingFaceCount;

    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_NE(dynamic_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get()), nullptr);
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_FALSE(resources.enhancedMinotaurDefaultPath);
    ASSERT_TRUE(!resources.appearances || resources.appearances->registeredAppearances().empty());
    ASSERT_TRUE(!resources.classForms || resources.classForms->playerCreationForms().empty());
    const mm8::PortraitRules portraits = resources.portraits; // Immutable UI expectation basis, copied before input.
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");
    auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_FALSE(hero.mm8Appearance);
    const int initialFace = hero.uCurrentFace;
    ASSERT_LT(initialFace, count);
    // Completion requires the face-linked family, so the untouched hero must already match it.
    EXPECT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{portraits.nativeClasses[initialFace], std::nullopt}));
    EXPECT_EQ(hero.uSex, portraits.sexes[initialFace]);

    auto choices = tapes.custom(choice);
    auto quads = tapes.hudQuads();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();

    // One complete FaceNext cycle through all 24 starting faces, back to the initial face.
    std::set<int> families;
    std::vector<Choice> expectedFaces;
    const size_t faceStart = choices.size();
    for (int step = 1; step <= count; ++step) {
        const int face = (initialFace + step) % count;
        SCOPED_TRACE(face);
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick(2);
        const Choice expected = expectedChoice(portraits, face, face);
        expectedFaces.push_back(expected);
        ASSERT_EQ(choices.back(), expected);
        EXPECT_TRUE(mm8::isStartingClass(expected.nativeClassType));
        families.insert(expected.nativeClassType);
        EXPECT_EQ(pParty->pCharacters.size(), 1u);
        EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");

        EXPECT_TRUE(mm8PaperdollFaces().at(face).suppliedBody);
        const auto bare = makeMM8BarePaperdollLayers(face);
        ASSERT_EQ(bare.size(), 3u);
        EXPECT_EQ(bare[0].appearancePose, "body");
        EXPECT_EQ(bare[1].appearancePose, "right-free");
        EXPECT_EQ(bare[2].appearancePose, "left-free");
        const auto live = makeMM8PaperdollLayers(hero, false); // The input-selected live hero, not a detached copy.
        for (const auto &part : bare) {
            const auto found = std::ranges::find(live, part.appearancePose, &MM8PaperdollLayer::appearancePose);
            ASSERT_NE(found, live.end()) << part.appearancePose;
            EXPECT_EQ(found->image, part.image);
            EXPECT_EQ(found->position, part.position);
            EXPECT_TRUE(engine->resources()->icon(part.image)) << part.image;
        }
        EXPECT_EQ(bodyLayersDrawn(quads.back()), static_cast<int>(bare.size())); // Body and both relaxed arms in the panel.
    }
    EXPECT_EQ(std::vector<Choice>(choices.begin() + faceStart, choices.end()), expectedFaces);
    EXPECT_EQ(families, (std::set<int>{0, 2, 4, 6, 8, 10, 12}));
    ASSERT_EQ(hero.uCurrentFace, initialFace);

    // Exactly one complete VoiceNext cycle on the given face, visiting each same-sex starting voice once.
    const auto voiceCycle = [&](int face) {
        SCOPED_TRACE(face);
        ASSERT_EQ(choices.back(), expectedChoice(portraits, face, face));
        const auto voices = sameSexVoices(portraits, portraits.sexes[face]);
        const auto position = std::ranges::find(voices, face);
        ASSERT_NE(position, voices.end());
        const size_t origin = position - voices.begin();
        const auto stats = hero._stats;
        const auto skills = hero.mm8ActiveSkills;
        const size_t choiceStart = choices.size();
        const size_t speechStart = speeches.size();
        std::vector<Choice> expectedTape;
        std::set<int> visited;
        for (size_t step = 1; step <= voices.size(); ++step) {
            game.pressGuiButton("PartyCreation_VoiceNext");
            game.tick(2);
            const int voice = voices[(origin + step) % voices.size()];
            const Choice expected = expectedChoice(portraits, face, voice);
            ASSERT_EQ(choices.back(), expected);
            if (voices.size() > 1)
                expectedTape.push_back(expected);
            visited.insert(voice);
            EXPECT_EQ(hero._stats, stats);
            EXPECT_EQ(hero.mm8ActiveSkills, skills);
        }
        EXPECT_EQ(hero.uVoiceID, face);
        EXPECT_EQ(visited, std::set<int>(voices.begin(), voices.end()));
        EXPECT_EQ(std::vector<Choice>(choices.begin() + choiceStart, choices.end()), expectedTape);
        bool reacted = false;
        for (auto frame = speeches.begin() + speechStart; frame != speeches.end(); ++frame) {
            for (SpeechId speech : *frame) {
                EXPECT_EQ(speech, SPEECH_PICK_ME);
                reacted = true;
            }
        }
        EXPECT_TRUE(reacted);
    };

    // One representative of each sex: the initial face, then the first opposite-sex face in arrow order.
    ASSERT_NO_FATAL_FAILURE(voiceCycle(initialFace));
    const Sex firstSex = portraits.sexes[initialFace];
    int steps = 1;
    while (steps < count && portraits.sexes[(initialFace + steps) % count] == firstSex)
        ++steps;
    ASSERT_LT(steps, count); // Both native sexes occur among the starting faces.
    const int other = (initialFace + steps) % count;
    for (int step = 1; step <= steps; ++step) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick(2);
        const int face = (initialFace + step) % count;
        ASSERT_EQ(choices.back(), expectedChoice(portraits, face, face));
    }
    ASSERT_NO_FATAL_FAILURE(voiceCycle(other));

    // Final choice: the opposite-sex face with its next voice, which is not the face's default.
    const auto otherVoices = sameSexVoices(portraits, portraits.sexes[other]);
    ASSERT_GE(otherVoices.size(), 2u); // Declared expectation for a non-default final voice. Parent verifies native data.
    const size_t otherOrigin = std::ranges::find(otherVoices, other) - otherVoices.begin();
    const int chosenVoice = otherVoices[(otherOrigin + 1) % otherVoices.size()];
    ASSERT_NE(chosenVoice, other);
    game.pressGuiButton("PartyCreation_VoiceNext");
    game.tick(2);
    const Choice finalChoice = expectedChoice(portraits, other, chosenVoice);
    ASSERT_EQ(choices.back(), finalChoice);

    // Finish this one real New Game through ordinary optional-skill, stat and OK input.
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    ASSERT_NE(hero.GetSkillIdxByOrder(2), SKILL_INVALID);
    ASSERT_NE(hero.GetSkillIdxByOrder(3), SKILL_INVALID);
    for (int attempt = 0; attempt < 40 && CharacterCreation_GetUnspentAttributePointCount(); ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    ASSERT_EQ(choices.back(), finalChoice); // Skill and stat input leave face, voice, sex and family unchanged.
    EXPECT_EQ(hero.inventory.size(), 0); // Starting grants publish only at completion.
    const std::string name = hero.name;
    const size_t beforeOk = choices.size();
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(choices.size(), beforeOk); // No intermediate face/voice/sex/family value through publication and load.
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");
    const auto &created = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(choice(), finalChoice);
    EXPECT_EQ(created.uCurrentFace, other);
    EXPECT_EQ(created.uVoiceID, chosenVoice);
    EXPECT_EQ(created.uSex, portraits.sexes[other]);
    EXPECT_FALSE(created.mm8Appearance);
    EXPECT_EQ(created.name, name);
    EXPECT_GT(created.inventory.size(), 0);
}
