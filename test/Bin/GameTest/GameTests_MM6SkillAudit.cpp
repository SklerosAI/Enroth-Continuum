#include <algorithm>
#include <array>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6Calendar.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM6/MM6Executable.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Item.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/Houses/MM6House.h"
#include "GUI/UI/MM6CharacterScreen.h"
#include "GUI/UI/MM6HouseServiceData.h"
#include "GUI/UI/UIHouses.h"

#include "Media/MediaPlayer.h"

#include "MM6SideQuests.h"

namespace {

Skill sourceSkill(int slot) {
    return slot == 30 ? SKILL_LEARNING : static_cast<Skill>(slot);
}

bool sourceAvailability(int classId, int slot) {
    // Independent oracle: read the owner's original executable, not the decoded production CreationRules table.
    const int family = classId < 18 ? classId / 3 : 1;
    bool allowed = mm6::executable().u8(0x4C2694 + 31 * family + slot) != 0;
    if (classId >= 18) {
        if (sourceSkill(slot) == SKILL_AXE || sourceSkill(slot) == SKILL_MACE || sourceSkill(slot) == SKILL_PLATE ||
            sourceSkill(slot) == SKILL_SWORD || sourceSkill(slot) == SKILL_DAGGER)
            allowed = true;
        if (sourceSkill(slot) == SKILL_SHIELD)
            allowed = false;
    }
    return allowed;
}

void clearSkills(Character &character) {
    for (CombinedSkillValue &value : character.pActiveSkills)
        value = CombinedSkillValue::none();
}

void prepareStudent() {
    for (Character &member : pParty->pCharacters) {
        member.conditions.resetAll();
        member.experience = 0;
        member.health = 100;
    }
    pParty->pHirelings = {};
    pParty->mm6Reputation = 0;
    pParty->setActiveCharacterIndex(0);
    Character &student = pParty->pCharacters[0];
    student.classType = static_cast<Class>(0);
    student.inventory.clear();
    clearSkills(student);
    student._achievedAwardsBits.reset();
    student.uBirthYear = mm6::characterBirthYearBase;
    student.sAgeModifier = 0;
    student.uSkillPoints = 37;
    for (Attribute stat : allStatAttributes()) {
        student._stats[stat] = 40;
        student._statBonuses[stat] = 0;
    }
    for (SpellBuff &buff : student.pCharacterBuffs)
        buff.Reset();
    for (SpellBuff &buff : pParty->pPartyBuffs)
        buff.Reset();
}

void leaveAuditScreen(EngineController &game) {
    for (int i = 0; i < 8 && current_screen_type != SCREEN_GAME; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void enterAuditHouse(EngineController &game, HouseId house, std::string_view context = {}) {
    leaveAuditScreen(game);
    // Let the normal Escape path release the previous room before another entry. Do not forcibly unload media:
    // a persistent playing movie after returning to the game should be reported rather than hidden by this fixture.
    for (int frame = 0; frame < 4; ++frame) {
        game.tick();
        if (!pMediaPlayer->IsMoviePlaying())
            break;
    }
    const int id = std::to_underlying(house);
    const auto &row = mm6::houseServiceData().at(id);
    const Time before = pParty->GetPlayingTime();
    std::optional<Time> safeGameTime;
    for (int hoursAhead = 0; hoursAhead < 24; ++hoursAhead) {
        const Time candidate = before + Duration::fromHours(hoursAhead);
        if (mm6::isHouseOpen(row.openHour, row.closeHour, candidate.toCivilTime().hour)) {
            safeGameTime = candidate;
            break;
        }
    }
    const std::string diagnostic = fmt::format("{} class={} house={} time={}h open={} close={} movie={}",
        context, static_cast<int>(pParty->pCharacters[0].classType), id, before.toHours(),
        row.openHour.value_or(-1), row.closeHour.value_or(-1), pMediaPlayer->IsMoviePlaying());
    ASSERT_TRUE(safeGameTime) << diagnostic;
    ASSERT_FALSE(pMediaPlayer->IsMoviePlaying()) << diagnostic;
    bool entered = false;
    game.runGameRoutine([&] {
        // This is a prerequisite fixture, not a test of waiting or resting. Advance only forwards to a native open
        // hour and keep regeneration's timestamp coherent, avoiding catch-up ticks caused by arranging the clock.
        pParty->GetPlayingTime() = *safeGameTime;
        pParty->last_regenerated = *safeGameTime;
        entered = enterHouse(house);
        if (entered)
            createHouseUI(house);
    });
    // Assert outside the game routine so a failed fixture does not cancel the remaining GameTest suite.
    ASSERT_TRUE(entered) << diagnostic << " selected=" << safeGameTime->toHours() << "h";
    game.tick();
    ASSERT_NE(mm6HouseWindow(), nullptr) << diagnostic;
    pParty->setActiveCharacterIndex(0);
    game.tick();
}

std::array<unsigned, 6> topics(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

void clickTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(window_SpeakInHouse, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : window_SpeakInHouse->vButtons)
        if (button->id.starts_with("HouseNpcDialogue_Option") && button->rect.h > 0 &&
            button->msg_param == std::to_underlying(topic))
            center = button->rect.center();
    ASSERT_TRUE(center) << "Missing visible topic " << std::to_underlying(topic);
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

void openTeacher(EngineController &game, Skill skill, Mastery mastery) {
    const int nativeSlot = skill == SKILL_LEARNING ? 30 : static_cast<int>(skill);
    ASSERT_NE(nativeSlot, 28); // MM6 has no Thievery teachers.
    const int teacherIndex = nativeSlot > 28 ? nativeSlot - 1 : nativeSlot;
    const int event = 200 + 2 * teacherIndex + (mastery == MASTERY_MASTER);
    NPCData *teacher = nullptr;
    int topicSlot = -1;
    for (NPCData &npc : pNPCStats->pNPCData) {
        if (npc.house == HOUSE_INVALID)
            continue;
        const auto events = topics(npc);
        const auto found = std::ranges::find(events, static_cast<unsigned>(event));
        if (found != events.end()) {
            teacher = &npc;
            topicSlot = static_cast<int>(found - events.begin());
            break;
        }
    }
    ASSERT_NE(teacher, nullptr) << "No native NPC topic " << event;
    enterAuditHouse(game, teacher->house, fmt::format("teacher skill={} target={}", static_cast<int>(skill), static_cast<int>(mastery)));
    if (mm6HouseWindow()->selectedNpc() != teacher) {
        std::optional<Pointi> portrait;
        for (GUIButton *button : window_SpeakInHouse->vButtons)
            if (button->id.starts_with("House_Npc") && button->label.contains(teacher->name))
                portrait = button->rect.center();
        ASSERT_TRUE(portrait) << "Teacher has no house portrait";
        game.pressAndReleaseButton(BUTTON_LEFT, *portrait);
        game.tick();
    }
    ASSERT_EQ(mm6HouseWindow()->selectedNpc(), teacher);
    // Exercise the native topic event and the learn line, rather than invoking the training methods directly.
    clickTopic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + topicSlot));
}

void expectTraining(EngineController &game, Skill skill, Mastery target, int gold, bool succeeds) {
    Character &student = pParty->pCharacters[0];
    const CombinedSkillValue before = student.getSkillValue(skill);
    const int points = student.uSkillPoints;
    const bool incapacitated = !student.CanAct();
    pParty->SetGold(gold);
    openTeacher(game, skill, target);
    if (incapacitated)
        ASSERT_FALSE(student.CanAct()) << "Student recovered before the training attempt";
    clickTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(student.getSkillValue(skill), succeeds ? CombinedSkillValue(before.level(), target) : before);
    EXPECT_EQ(student.uSkillPoints, points);
    // Successful fixtures supply the exact fee; rejected attempts spend nothing.
    EXPECT_EQ(pParty->GetGold(), succeeds ? 0 : gold);
}

void unlockAxeMaster(EngineController &game) {
    // The native Axe Master topic does not exist until this quest is handed in. Reuse the real door/NPC event path;
    // only the far-away quest item is a fixture, as in MM6SideQuestsDarkmoor.SnerglesAxe.
    askMM6SideQuestNpc(game, "outc3.odm", 10, 32, 290);
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(498));
    askMM6SideQuestNpc(game, "outc3.odm", 10, 32, 291);
    EXPECT_EQ(mm6SideQuestTopics(32)[0], 207u);
}

void focusCreationStat(EngineController &game, Attribute stat) {
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    for (int i = 0; i < 7; ++i) {
        const int selected = pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem;
        if (selected % 7 == static_cast<int>(stat))
            break;
        game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    EXPECT_EQ(pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem,
              static_cast<int>(stat));
}

void creationStep(EngineController &game, bool increase) {
    game.pressAndReleaseButton(BUTTON_LEFT, increase ? Pointi(591, 410) : Pointi(491, 410));
    game.tick();
}

void chooseCreationClass(EngineController &game, int classId) {
    std::optional<Pointi> center;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
        if (button->msg == UIMSG_PlayerCreationSelectClass && button->msg_param == classId && button->rect.h > 0)
            center = button->rect.center();
    ASSERT_TRUE(center) << "Missing class choice " << classId;
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
    ASSERT_EQ(static_cast<int>(pParty->pCharacters[0].classType), classId);
}

void clickSkillRow(EngineController &game, Skill skill) {
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
        if (button->msg == UIMSG_SkillUp && button->msg_param == static_cast<int>(skill))
            center = button->rect.center();
    ASSERT_TRUE(center) << "Missing skill row " << static_cast<int>(skill);
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

std::vector<std::vector<std::string>> skillTabScreens(const TestMultiTape<DrawnText> &texts, std::initializer_list<Skill> skills) {
    // Frames that drew a row for any of the skills, each reduced to "<skill> <rank>" rows, with repeats folded.
    std::vector<std::vector<std::string>> result;
    for (const auto &frame : texts) {
        std::vector<std::string> rows;
        for (Skill skill : skills) {
            const std::string name(localization->skillName(skill));
            for (const DrawnText &text : frame) {
                const size_t rank = text.text.rfind('\r'); // The rank follows a carriage return and a 3-digit margin.
                const bool row = text.text.starts_with(name) && text.text.size() > name.size() &&
                                 (text.text[name.size()] == ' ' || text.text[name.size()] == '\r');
                if (row && rank != std::string::npos && rank + 4 <= text.text.size())
                    rows.push_back(fmt::format("{} {}", name, text.text.substr(rank + 4)));
            }
        }
        if (!rows.empty() && (result.empty() || result.back() != rows))
            result.push_back(std::move(rows));
    }
    return result;
}

} // namespace

GAME_TEST(MM6SkillAudit, NativeAvailabilityAndGrowthAcrossAllTwentyOneClasses) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    Character &character = pParty->pCharacters[0];
    clearSkills(character);
    character.inventory.clear();
    const auto &rules = mm6::creationRules();
    for (int classId = 0; classId < 21; ++classId) {
        SCOPED_TRACE(fmt::format("class={}", classId));
        character.classType = static_cast<Class>(classId);
        const int nativeClass = classId < 18 ? classId : classId - 15;
        const int family = nativeClass / 3;
        EXPECT_EQ(rules.hpBase[classId / 3], mm6::executable().u8(0x4C2630 + family));
        EXPECT_EQ(rules.spBase[classId / 3], mm6::executable().u8(0x4C2638 + family));
        EXPECT_EQ(rules.hpFactor[classId], mm6::executable().u8(0x4C2640 + nativeClass));
        EXPECT_EQ(rules.spFactor[classId], mm6::executable().u8(0x4C2654 + nativeClass));
        for (int slot = 0; slot < 31; ++slot) {
            const Skill skill = sourceSkill(slot);
            SCOPED_TRACE(fmt::format("native-slot={}", slot));
            const bool allowed = sourceAvailability(classId, slot);
            EXPECT_EQ(mm6::classLearnsSkill(character, skill), allowed);
            EXPECT_EQ(character.maxSkillMastery(skill), allowed ? MASTERY_MASTER : MASTERY_NONE);
            if (slot != 28) {
                // A retained skill remains trainable after a class change, without enabling Grandmaster in MM6.
                character.setSkillValue(skill, CombinedSkillValue::novice());
                EXPECT_EQ(character.maxSkillMastery(skill), MASTERY_MASTER);
                character.setSkillValue(skill, CombinedSkillValue::none());
            }
        }
        for (Skill skill : {SKILL_DODGE, SKILL_UNARMED, SKILL_MONSTER_ID, SKILL_ARMSMASTER, SKILL_STEALING,
                            SKILL_ALCHEMY, SKILL_CLUB, SKILL_MISC}) {
            EXPECT_FALSE(mm6::classLearnsSkill(character, skill));
            EXPECT_EQ(character.maxSkillMastery(skill), MASTERY_NONE);
        }
    }
}

GAME_TEST(MM6SkillAudit, EveryCreationFamilyKeepsNativeFloorsCapsAndSharedFiftyPoints) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    Character &character = pParty->pCharacters[0];
    const int families = minotaur::ready(GameTitle::MM6) ? 7 : 6;
    for (int family = 0; family < families; ++family) {
        SCOPED_TRACE(fmt::format("family={}", family));
        chooseCreationClass(game, family * 3);
        ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
        for (Attribute stat : allStatAttributes()) {
            SCOPED_TRACE(fmt::format("stat={}", static_cast<int>(stat)));
            focusCreationStat(game, stat);
            const int sourceFamily = family == 6 ? 1 : family;
            const int baseline = mm6::executable().u8(0x4C2668 + 7 * sourceFamily + static_cast<int>(stat)) +
                                 (family == 6 && stat == ATTRIBUTE_ENDURANCE ? 2 : 0);
            ASSERT_EQ(character.GetBaseStat(stat), baseline);
            for (int i = 0; i < 3; ++i)
                creationStep(game, false);
            EXPECT_EQ(character.GetBaseStat(stat), baseline - 2);
            EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 52);
            for (int i = 0; i < 2; ++i)
                creationStep(game, true);
            EXPECT_EQ(character.GetBaseStat(stat), baseline);
            EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
            for (int i = baseline; i < 26; ++i)
                creationStep(game, true);
            EXPECT_EQ(character.GetBaseStat(stat), 25);
            EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50 - (25 - baseline));
            for (int i = baseline; i < 25; ++i)
                creationStep(game, false);
            EXPECT_EQ(character.GetBaseStat(stat), baseline);
            EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
        }
        for (Attribute stat : allStatAttributes()) {
            focusCreationStat(game, stat);
            for (int i = character.GetBaseStat(stat); i < 25 && CharacterCreation_GetUnspentAttributePointCount(); ++i)
                creationStep(game, true);
        }
        ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
        const int luck = character.GetBaseLuck();
        creationStep(game, true);
        EXPECT_EQ(character.GetBaseLuck(), luck);
        EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
        // Changing the class through its real button refunds every allocation, including on reselection.
        chooseCreationClass(game, family * 3);
        EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    }
}

GAME_TEST(MM6SkillAudit, GuildPurchaseCatalogRespectsEveryClassAndChargesOnlyGold) {
    startMM6SideQuestGame(game);
    struct Route { int house; int price; };
    std::array<std::optional<Route>, 31> routes;
    for (int id = 1; id < 558; ++id) {
        if (!mm6::guildMembershipAward(id))
            continue;
        const auto &row = mm6::houseServiceData().at(id);
        const bool skillGuild = row.type == HOUSE_TYPE_MERCENARY_GUILD || row.type == HOUSE_TYPE_SHADOW_GUILD;
        std::vector<Skill> skills = mm6::guildSkills(row.type);
        if (skillGuild) {
            const auto catalog = mm6::skillGuildSkills(row.type, id);
            skills.assign(catalog.begin(), catalog.end());
        }
        const int unit = row.type == HOUSE_TYPE_MERCENARY_GUILD ? 250 : skillGuild ? 100 : 500;
        const int price = static_cast<int>(row.value.value_or(0) * unit);
        ASSERT_GT(price, 0);
        for (Skill skill : skills) {
            const int slot = skill == SKILL_LEARNING ? 30 : static_cast<int>(skill);
            ASSERT_GE(slot, 0);
            ASSERT_LT(slot, 31);
            if (!routes[slot])
                routes[slot] = Route{id, price};
        }
    }
    EXPECT_FALSE(routes[7]); // Blaster is learned through an event, not a guild purchase.
    EXPECT_FALSE(routes[28]); // Thievery is an unused native skill column.
    EXPECT_EQ(std::ranges::count_if(routes, [](const auto &route) { return route.has_value(); }), 29);
    for (int slot = 0; slot < 31; ++slot) {
        if (!routes[slot])
            continue;
        const auto [id, price] = *routes[slot];
        const Skill skill = sourceSkill(slot);
        const AwardId membership = *mm6::guildMembershipAward(id);
        for (int classId = 0; classId < 21; ++classId) {
            SCOPED_TRACE(fmt::format("class={} slot={} house={}", classId, slot, id));
            prepareStudent();
            Character &student = pParty->pCharacters[0];
            student.classType = static_cast<Class>(classId);
            student._achievedAwardsBits[membership] = true;
            pParty->SetGold(price - 1);
            enterAuditHouse(game, static_cast<HouseId>(id), fmt::format("purchase slot={}", slot));
            // A guild with a single proprietor selects that portrait itself; a shared house has a real portrait
            // button to click first.
            std::optional<Pointi> proprietor;
            for (GUIButton *button : window_SpeakInHouse->vButtons)
                if (button->id == "House_Npc0")
                    proprietor = button->rect.center();
            if (proprietor) {
                game.pressAndReleaseButton(BUTTON_LEFT, *proprietor);
                game.tick();
            }
            auto visibleSkill = [&]() -> std::optional<Pointi> {
                for (GUIButton *button : window_SpeakInHouse->vButtons)
                    if (button->rect.h > 0 && button->id.contains("Dialogue_Option") &&
                        button->label == localization->skillName(skill))
                        return button->rect.center();
                return std::nullopt;
            };
            const auto line = visibleSkill();
            ASSERT_EQ(line.has_value(), sourceAvailability(classId, slot));
            if (!line)
                continue;
            game.pressAndReleaseButton(BUTTON_LEFT, *line);
            game.tick();
            EXPECT_EQ(student.getSkillValue(skill), CombinedSkillValue::none());
            EXPECT_EQ(pParty->GetGold(), price - 1);
            pParty->SetGold(price);
            game.pressAndReleaseButton(BUTTON_LEFT, *line);
            game.tick();
            EXPECT_EQ(student.getSkillValue(skill), CombinedSkillValue::novice());
            EXPECT_EQ(student.uSkillPoints, 37);
            EXPECT_EQ(pParty->GetGold(), 0);
            EXPECT_FALSE(visibleSkill()); // An already learned skill is not offered a second time.
        }
    }
}

GAME_TEST(MM6SkillAudit, EveryExpertTeacherUsesRankFourAndItsNativeFeeThroughNpcTopics) {
    startMM6SideQuestGame(game);
    for (int slot = 0; slot < 31; ++slot) {
        if (slot == 28)
            continue;
        const Skill skill = sourceSkill(slot);
        const bool thousand = slot >= 9 && slot <= 18;
        const bool fiveHundred = slot == 21 || slot >= 23 && slot <= 27 || slot == 29;
        const int price = thousand ? 1000 : fiveHundred ? 500 : 2000;
        for (int scenario = 0; scenario < 7; ++scenario) {
            SCOPED_TRACE(fmt::format("slot={} scenario={}", slot, scenario));
            prepareStudent();
            Character &student = pParty->pCharacters[0];
            // Acquisition is covered separately. This fixture is a retained learned skill, which native trainers
            // do not remove when a mod changes the character's class.
            CombinedSkillValue value(4, MASTERY_NOVICE);
            int gold = price;
            if (scenario == 0)
                value = CombinedSkillValue::none();
            if (scenario == 1)
                value = CombinedSkillValue(3, MASTERY_NOVICE);
            if (scenario == 2)
                gold = price - 1;
            if (scenario == 3)
                value = CombinedSkillValue(4, MASTERY_EXPERT);
            if (scenario == 4)
                value = CombinedSkillValue(4, MASTERY_MASTER);
            if (scenario == 5) {
                // Native regeneration wakes a positive-HP unconscious character. Match a real knockout fixture.
                student.health = 0;
                student.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
            }
            student.setSkillValue(skill, value);
            expectTraining(game, skill, MASTERY_EXPERT, gold, scenario == 6);
        }
    }
}

GAME_TEST(MM6SkillAudit, EveryMasterTeacherKeepsItsDistinctNativeRequirements) {
    startMM6SideQuestGame(game);
    unlockAxeMaster(game);
    struct Requirement { Skill skill; int rank; int price; Attribute stat = ATTRIBUTE_MIGHT; int minimumStat = 0; int award = 0; };
    // These boundaries are checked against MM6.exe's original trainer dispatch (0x496D67), not a universal rank cap.
    const std::array cases = {
        Requirement{SKILL_STAFF, 8, 5000}, Requirement{SKILL_SWORD, 8, 0, ATTRIBUTE_MIGHT, 0, 17},
        Requirement{SKILL_DAGGER, 8, 5000, ATTRIBUTE_SPEED, 40}, Requirement{SKILL_AXE, 4, 0},
        Requirement{SKILL_SPEAR, 8, 5000, ATTRIBUTE_MIGHT, 0, 17}, Requirement{SKILL_BOW, 8, 0, ATTRIBUTE_MIGHT, 0, 29},
        Requirement{SKILL_MACE, 8, 5000, ATTRIBUTE_MIGHT, 40}, Requirement{SKILL_BLASTER, 4, 5000},
        Requirement{SKILL_SHIELD, 10, 5000}, Requirement{SKILL_LEATHER, 10, 3000},
        Requirement{SKILL_CHAIN, 10, 0, ATTRIBUTE_MIGHT, 0, 9}, Requirement{SKILL_PLATE, 4, 0, ATTRIBUTE_MIGHT, 0, 11},
        Requirement{SKILL_FIRE, 12, 4000}, Requirement{SKILL_AIR, 4, 4000, ATTRIBUTE_MIGHT, 0, 15},
        Requirement{SKILL_WATER, 12, 4000}, Requirement{SKILL_EARTH, 12, 4000},
        Requirement{SKILL_SPIRIT, 4, 0, ATTRIBUTE_MIGHT, 0, 23}, Requirement{SKILL_MIND, 12, 4000},
        Requirement{SKILL_BODY, 12, 4000}, Requirement{SKILL_LIGHT, 4, 0}, Requirement{SKILL_DARK, 4, 0},
        Requirement{SKILL_ITEM_ID, 7, 2500, ATTRIBUTE_INTELLIGENCE, 30},
        Requirement{SKILL_MERCHANT, 7, 4000, ATTRIBUTE_PERSONALITY, 30},
        Requirement{SKILL_REPAIR, 7, 2500, ATTRIBUTE_ACCURACY, 30},
        Requirement{SKILL_BODYBUILDING, 7, 2500, ATTRIBUTE_ENDURANCE, 30},
        Requirement{SKILL_MEDITATION, 7, 2500, ATTRIBUTE_PERSONALITY, 30},
        Requirement{SKILL_PERCEPTION, 7, 2500, ATTRIBUTE_LUCK, 30}, Requirement{SKILL_DIPLOMACY, 4, 2500},
        Requirement{SKILL_TRAP_DISARM, 7, 2500, ATTRIBUTE_ACCURACY, 30},
        Requirement{SKILL_LEARNING, 7, 5000, ATTRIBUTE_INTELLIGENCE, 30}};
    ItemId blaster = ITEM_NULL;
    for (int id = 1; id <= 580; ++id)
        if (pItemTable->items[static_cast<ItemId>(id)].skill == SKILL_BLASTER) {
            blaster = static_cast<ItemId>(id);
            break;
        }
    ASSERT_NE(blaster, ITEM_NULL);
    for (const Requirement &rule : cases) {
        for (int scenario = 0; scenario < 9; ++scenario) {
            if (scenario == 1 && rule.rank == 4 || scenario == 2 && !rule.minimumStat ||
                scenario == 3 && !rule.award && rule.skill != SKILL_BLASTER && rule.skill != SKILL_DIPLOMACY &&
                                 rule.skill != SKILL_LIGHT && rule.skill != SKILL_DARK || scenario == 4 && rule.price == 0)
                continue;
            SCOPED_TRACE(fmt::format("skill={} scenario={}", static_cast<int>(rule.skill), scenario));
            prepareStudent();
            Character &student = pParty->pCharacters[0];
            int rank = rule.rank;
            Mastery mastery = MASTERY_EXPERT;
            int gold = rule.price;
            if (rule.minimumStat)
                student._stats[rule.stat] = rule.minimumStat;
            if (rule.award)
                student._achievedAwardsBits[static_cast<AwardId>(rule.award)] = true;
            if (rule.skill == SKILL_BLASTER)
                ASSERT_TRUE(student.inventory.add(Item(blaster)));
            if (rule.skill == SKILL_DIPLOMACY)
                pParty->pCharacters[1].experience = 200000; // Party fame, not only the student's experience.
            if (rule.skill == SKILL_LIGHT)
                pParty->mm6Reputation = 1000;
            if (rule.skill == SKILL_DARK)
                pParty->mm6Reputation = -1000;
            if (scenario == 0)
                mastery = MASTERY_NOVICE;
            if (scenario == 1)
                --rank;
            if (scenario == 2)
                --student._stats[rule.stat];
            if (scenario == 3) {
                student._achievedAwardsBits.reset();
                student.inventory.clear();
                if (rule.skill == SKILL_DIPLOMACY)
                    pParty->pCharacters[1].experience = 199999;
                if (rule.skill == SKILL_LIGHT)
                    pParty->mm6Reputation = 999;
                if (rule.skill == SKILL_DARK)
                    pParty->mm6Reputation = -999;
            }
            if (scenario == 4)
                --gold;
            if (scenario == 5)
                mastery = MASTERY_MASTER;
            if (scenario == 6) {
                // Native regeneration wakes a positive-HP unconscious character. Match a real knockout fixture.
                student.health = 0;
                student.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
            }
            student.setSkillValue(rule.skill, scenario == 7 ? CombinedSkillValue::none() : CombinedSkillValue(rank, mastery));
            if (rule.minimumStat && scenario != 6)
                ASSERT_EQ(student.GetActualStat(rule.stat), rule.minimumStat - (scenario == 2));
            expectTraining(game, rule.skill, MASTERY_MASTER, gold, scenario == 8);
        }
    }
}

GAME_TEST(MM6SkillAudit, PromotionAndHonoraryTeacherRoutesPreserveNativeAndMinotaurClasses) {
    startMM6SideQuestGame(game);
    struct Promotion { Skill skill; int rank; int price; std::vector<int> classes; std::vector<int> awards; };
    const std::array cases = {
        Promotion{SKILL_SWORD, 8, 0, {1, 2}, {17, 19}}, Promotion{SKILL_SPEAR, 8, 5000, {1, 2}, {17, 19}},
        Promotion{SKILL_BOW, 8, 0, {13, 14}, {29, 31}}, Promotion{SKILL_CHAIN, 10, 0, {10, 11}, {9, 11}},
        Promotion{SKILL_PLATE, 4, 0, {11}, {11}}, Promotion{SKILL_AIR, 4, 4000, {8}, {15}},
        Promotion{SKILL_SPIRIT, 4, 0, {5, 20}, {23}}};
    for (const Promotion &rule : cases) {
        for (int classId = 0; classId < 21; ++classId) {
            SCOPED_TRACE(fmt::format("skill={} class={}", static_cast<int>(rule.skill), classId));
            prepareStudent();
            Character &student = pParty->pCharacters[0];
            student.classType = static_cast<Class>(classId);
            student.setSkillValue(rule.skill, CombinedSkillValue(rule.rank, MASTERY_EXPERT));
            const bool allowed = std::ranges::find(rule.classes, classId) != rule.classes.end();
            expectTraining(game, rule.skill, MASTERY_MASTER, rule.price, allowed);
        }
        for (int classId : {0, 18, 19, 20})
            for (int award : rule.awards) {
                SCOPED_TRACE(fmt::format("skill={} class={} honorary={}", static_cast<int>(rule.skill), classId, award));
                prepareStudent();
                Character &student = pParty->pCharacters[0];
                student.classType = static_cast<Class>(classId);
                student.setSkillValue(rule.skill, CombinedSkillValue(rule.rank, MASTERY_EXPERT));
                student._achievedAwardsBits[static_cast<AwardId>(award)] = true;
                expectTraining(game, rule.skill, MASTERY_MASTER, rule.price, true);
            }
    }
}

GAME_TEST(MM6SkillAudit, OrdinarySkillPointCostsUseInvestedRanksForEveryClass) {
    startMM6SideQuestGame(game);
    for (int classId = 0; classId < 21; ++classId)
        for (Skill skill : {SKILL_AXE, SKILL_SWORD, SKILL_DAGGER, SKILL_BODY, SKILL_MEDITATION, SKILL_REPAIR, SKILL_LEARNING}) {
            SCOPED_TRACE(fmt::format("class={} skill={}", classId, static_cast<int>(skill)));
            leaveAuditScreen(game);
            prepareStudent();
            Character &student = pParty->pCharacters[0];
            student.classType = static_cast<Class>(classId);
            student.setSkillValue(skill, CombinedSkillValue(4, MASTERY_EXPERT));
            // A compatible Magister ring raises effective Body by five and grants effective Meditation. Neither
            // projection changes the cost of increasing the invested skill or its earned mastery.
            ASSERT_TRUE(student.inventory.equip(ITEM_SLOT_RING1, Item(static_cast<ItemId>(299))));
            if (skill == SKILL_BODY)
                ASSERT_EQ(student.getActualSkillValue(skill).level(), 9);
            if (skill == SKILL_MEDITATION)
                ASSERT_EQ(student.getActualSkillValue(skill), CombinedSkillValue(10, MASTERY_MASTER));
            student.uSkillPoints = 4;
            game.goToInventory(0);
            game.pressAndReleaseKey(PlatformKey::KEY_K);
            game.tick();
            clickSkillRow(game, skill);
            EXPECT_EQ(student.getSkillValue(skill), CombinedSkillValue(4, MASTERY_EXPERT));
            EXPECT_EQ(student.uSkillPoints, 4);
            student.uSkillPoints = 5;
            clickSkillRow(game, skill);
            EXPECT_EQ(student.getSkillValue(skill), CombinedSkillValue(5, MASTERY_EXPERT));
            EXPECT_EQ(student.uSkillPoints, 0);
        }
    leaveAuditScreen(game);
    prepareStudent();
    Character &student = pParty->pCharacters[0];
    ASSERT_TRUE(student.inventory.equip(ITEM_SLOT_RING1, Item(static_cast<ItemId>(299))));
    student.uSkillPoints = 100;
    ASSERT_EQ(student.getSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
    ASSERT_EQ(student.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(10, MASTERY_MASTER));
    game.goToInventory(0);
    game.pressAndReleaseKey(PlatformKey::KEY_K);
    game.tick();
    clickSkillRow(game, SKILL_MEDITATION);
    EXPECT_EQ(student.getSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
    EXPECT_EQ(student.uSkillPoints, 100);
}

GAME_TEST(MM6SkillAudit, CreationPrimaryAndAllNineChoicesMatchNativeClassAccess) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    Character &character = pParty->pCharacters[0];
    const int families = minotaur::ready(GameTitle::MM6) ? 7 : 6;
    for (int family = 0; family < families; ++family) {
        SCOPED_TRACE(fmt::format("family={}", family));
        chooseCreationClass(game, family * 3);
        std::array<int, 31> codes;
        std::vector<Skill> primary;
        std::vector<Skill> choices;
        for (int slot = 0; slot < 31; ++slot) {
            codes[slot] = mm6::executable().u8(0x4C2694 + 31 * (family == 6 ? 1 : family) + slot);
            // Owned custom creation contract: Cleric with mandatory Axe instead of Mace, optional Plate, no Shield.
            if (family == 6) {
                if (sourceSkill(slot) == SKILL_MACE || sourceSkill(slot) == SKILL_SHIELD)
                    codes[slot] = 0;
                if (sourceSkill(slot) == SKILL_AXE)
                    codes[slot] = 1;
                if (sourceSkill(slot) == SKILL_PLATE)
                    codes[slot] = 2;
            }
            const Skill skill = sourceSkill(slot);
            EXPECT_EQ(character.getSkillValue(skill), codes[slot] == 1 ? CombinedSkillValue::novice() : CombinedSkillValue::none());
            if (codes[slot] == 1)
                primary.push_back(skill);
            if (codes[slot] == 2)
                choices.push_back(skill);
        }
        ASSERT_EQ(primary.size(), 2u);
        ASSERT_EQ(choices.size(), 9u);
        EXPECT_EQ(character.GetSkillIdxByOrder(0), primary[0]);
        EXPECT_EQ(character.GetSkillIdxByOrder(1), primary[1]);
        EXPECT_EQ(character.GetSkillIdxByOrder(2), SKILL_INVALID);
        EXPECT_EQ(character.GetSkillIdxByOrder(3), SKILL_INVALID);
        for (int option = 0; option < 9; ++option) {
            SCOPED_TRACE(fmt::format("option={}", option));
            EXPECT_EQ(character.GetSkillIdxByOrder(4 + option), choices[option]);
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", option));
            game.tick();
            EXPECT_EQ(character.GetSkillIdxByOrder(2), choices[option]);
            EXPECT_EQ(character.GetSkillIdxByOrder(3), SKILL_INVALID);
            EXPECT_EQ(character.getSkillValue(choices[option]), CombinedSkillValue::novice());
            for (int slot = 0; slot < 31; ++slot) {
                const Skill skill = sourceSkill(slot);
                const bool expected = codes[slot] == 1 || skill == choices[option];
                EXPECT_EQ(character.getSkillValue(skill), expected ? CombinedSkillValue::novice() : CombinedSkillValue::none());
            }
            game.pressGuiButton("PartyCreation_RemoveSkill3_0");
            game.tick();
            EXPECT_EQ(character.getSkillValue(choices[option]), CombinedSkillValue::none());
            EXPECT_EQ(character.GetSkillIdxByOrder(2), SKILL_INVALID);
            EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
        }
        game.pressGuiButton("PartyCreation_Skill0");
        game.tick();
        game.pressGuiButton("PartyCreation_Skill1");
        game.tick();
        ASSERT_EQ(character.GetSkillIdxByOrder(2), choices[0]);
        ASSERT_EQ(character.GetSkillIdxByOrder(3), choices[1]);
        game.pressGuiButton("PartyCreation_Skill2");
        game.tick();
        EXPECT_EQ(character.getSkillValue(choices[2]), CombinedSkillValue::none()); // Exactly two optional slots.
        game.pressGuiButton("PartyCreation_RemoveSkill4_0");
        game.tick();
        EXPECT_EQ(character.getSkillValue(choices[1]), CombinedSkillValue::none());
        game.pressGuiButton("PartyCreation_Skill2");
        game.tick();
        EXPECT_EQ(character.GetSkillIdxByOrder(2), choices[0]);
        EXPECT_EQ(character.GetSkillIdxByOrder(3), choices[2]);
        EXPECT_EQ(character.getSkillValue(primary[0]), CombinedSkillValue::novice());
        EXPECT_EQ(character.getSkillValue(primary[1]), CombinedSkillValue::novice());
        EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    }
}

GAME_TEST(MM6SkillAudit, RingOnlyMeditationDoesNotTeachOrTrainAnUnlearnedSkill) {
    startMM6SideQuestGame(game);
    for (int classId = 0; classId < 21; ++classId) {
        SCOPED_TRACE(fmt::format("class={}", classId));
        leaveAuditScreen(game);
        prepareStudent();
        Character &student = pParty->pCharacters[0];
        student.classType = static_cast<Class>(classId);
        const Mastery cap = student.maxSkillMastery(SKILL_MEDITATION);
        ASSERT_TRUE(student.inventory.equip(ITEM_SLOT_RING1, Item(static_cast<ItemId>(299))));
        ASSERT_EQ(student.getSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
        ASSERT_EQ(student.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(10, MASTERY_MASTER));
        EXPECT_EQ(student.maxSkillMastery(SKILL_MEDITATION), cap); // Equipment does not rewrite native class access.
        // A temporary effective Master skill is neither learned rank four for Expert training nor an invested
        // Expert skill for Master training. Both real NPC offers must reject it without spending gold or points.
        expectTraining(game, SKILL_MEDITATION, MASTERY_EXPERT, 500, false);
        expectTraining(game, SKILL_MEDITATION, MASTERY_MASTER, 2500, false);
        EXPECT_EQ(student.getSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
        EXPECT_EQ(student.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(10, MASTERY_MASTER));
        EXPECT_EQ(student.maxSkillMastery(SKILL_MEDITATION), cap);
        student.inventory.take(student.inventory.entry(ITEM_SLOT_RING1));
        EXPECT_EQ(student.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
        EXPECT_EQ(student.getSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
        EXPECT_EQ(student.maxSkillMastery(SKILL_MEDITATION), cap);
        EXPECT_EQ(student.uSkillPoints, 37);
    }
}

GAME_TEST(MM6SkillAudit, SkillsTabListsMeditationOnlyWhileTheMagistersRingIsWorn) {
    // The skills tab kept the rows it was opened with. A ring put on there didn't list the Meditation it grants, and
    // taking off a ring that was worn when the tab opened crashed the game.
    startMM6SideQuestGame(game);
    Character &student = pParty->pCharacters[0];
    student.inventory.clear();
    student.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(3));
    student.setSkillValue(SKILL_MEDITATION, CombinedSkillValue::none());
    Item ring(static_cast<ItemId>(299));
    ring.SetIdentified();
    ASSERT_TRUE(student.inventory.tryAdd(Pointi(0, 0), ring));
    const Pointi firstInventoryCell = MM6_INVENTORY_BACKGROUND_POSITION + Pointi(16, 16);
    const Pointi paperdollBody(520, 150);
    const Pointi firstRingSlot(506, 218);
    const std::string sword = fmt::format("{} 3", localization->skillName(SKILL_SWORD));
    const std::string meditation = fmt::format("{} 10", localization->skillName(SKILL_MEDITATION));
    game.goToInventory(0);
    auto textTape = tapes.drawnTexts();
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto trainedTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_MEDITATION); });
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_InventoryBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstInventoryCell);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollBody);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstRingSlot);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_InventoryBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstRingSlot);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstRingSlot);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(skillTabScreens(textTape, {SKILL_SWORD, SKILL_MEDITATION}),
              (std::vector<std::vector<std::string>>{{sword}, {sword, meditation}, {sword}, {sword, meditation}, {sword}}));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(299), ITEM_NULL, static_cast<ItemId>(299), ITEM_NULL,
                             static_cast<ItemId>(299)));
    EXPECT_EQ(trainedTape, tape(CombinedSkillValue::none()));
}
