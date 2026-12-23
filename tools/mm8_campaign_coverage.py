"""Join authored campaign events to exact game-test inputs."""

from collections import Counter, defaultdict
from pathlib import Path
import re


# A witness exercises an event in its listed context. Other paths through that event still need independent evidence.
WITNESSES = {
    "profile": {
        "MM8JourneyProfile.DISABLED_WriteProfile": "new-game out01:451 out01:452",
        "MM8DungeonJourneyProfile.DISABLED_BeginDungeon": "global:19 out01:453 out01:466 d05:10",
        "MM8DungeonJourneyProfile.DISABLED_ContinueDungeon": "global:19",
        "MM8EarlyQuestProfile.DISABLED_AcceptLetter": "global:20",
        "MM8EarlyQuestProfile.DISABLED_DeliverLetter": "global:28",
        "MM8CampaignEarnedProfile.DISABLED_A_BlackmailOffer": "global:29",
        "MM8CampaignEarnedProfile.DISABLED_B_BlackmailHandin": "global:32",
        "MM8CampaignEarnedProfile.DISABLED_C_BlackmailReward": "global:29",
        "MM8CampaignEarnedProfile.DISABLED_D_AlvarReport": "global:41 global:42",
        "MM8CampaignEarnedProfile.DISABLED_E_WitnessErrand": "global:46",
        "MM8SystemsJourney.DISABLED_B_WitnessRewardAndFullRefusal": "global:46",
        "MM8SystemsJourney.DISABLED_D_CouncilMembershipCapabilityAndReward": "out03:197",
        "MM8FreshCampaignProfile.DISABLED_00_FirstBoatToRavenshore": "out01:502 d06:6 d06:501 out01:183 out02:1",
        "MM8FreshCampaignProfile.DISABLED_01_MinotaurAlliance": "global:65 global:67 d24:22",
        "MM8FreshCampaignProfile.DISABLED_03N_NecromancerAlliance": "global:95 d19:201",
        "MM8FreshCampaignProfile.DISABLED_03S_SunOfferAndDyson": "global:98 global:103",
        "MM8FreshCampaignProfile.DISABLED_04S_SunAlliance": "d19:131 global:103",
        "MM8FreshCampaignProfile.DISABLED_05D_DragonAlliance": "global:49",
        "MM8FreshCampaignProfile.DISABLED_05H_HunterAlliance": "global:64",
        "MM8FreshCampaignProfile.DISABLED_06_CouncilFormed": "out02:4 out02:131 d09:171 global:107",
        "MM8FreshCampaignProfile.DISABLED_07_PirateKeyToRegna": "d06:451",
        "MM8FreshCampaignProfile.DISABLED_08_RegnanFleetSunk": "out13:452",
        "MM8FreshCampaignProfile.DISABLED_09_CouncilRewardAndHeartsQuest": "global:107 global:110 global:152 global:153",
        "MM8FreshCampaignProfile.DISABLED_12_ConfluxKeyAndCrystal": "out02:75 d10:502",
        "MM8FreshCampaignProfile.DISABLED_13_EscatonsRiddles": "global:159 global:163 global:164 global:165 global:166",
        "MM8FreshCampaignProfile.DISABLED_14_FourLords": "global:167 global:168 global:169 global:170",
        "MM8FreshCampaignProfile.DISABLED_15_Ending": "out02:3",
    },
    "earned-objective": {
        "MM8EarnedPromotions.ClericEarnsPriestOfLightWithTheTempleIdol": "global:78 global:81",
        "MM8EarnedPromotions.DarkElfEarnsPatriarchWithTheScrollIssuedForTheRescue": "global:22 global:25 global:27",
        "MM8EarnedPromotions.DragonEarnsGreatWyrmFromTheSlayerCampClearAndCorpseLoot": "global:60 global:62",
        "MM8EarnedPromotions.KnightEarnsChampionWithTheLabSwordAndItsWitness": "global:50 global:52 global:54 global:58",
        "MM8EarnedPromotions.MinotaurEarnsLordWithTheAxeAndDaderossLetter": "global:69 global:71 global:72 global:73",
        "MM8EarnedPromotions.NecromancerEarnsLichWithTheLibraryTomeAndAChestJar": "global:86 global:89",
        "MM8EarnedPromotions.TrollEarnsWarTrollAfterFindingTheHome": "global:35 global:36",
        "MM8EarnedPromotions.VampireEarnsNosferatuWithTheCoffinAndTheSarcophagus": "global:83 global:90",
        "MM8Recruitment.NativeFirstMapDeliveryUnlocksRecruitment": "global:8 global:21 global:12",
        "MM8Round52Bosses.CheeseConnoisseurPaysOnceForTheThreeTempleCheeses": "global:656",
        "MM8Round52QuestItems.AnointedHerbPotion": "global:177 global:178",
        "MM8Round52QuestItems.BoneOfDoom": "global:226 global:228",
        "MM8Round52QuestItems.DragonbaneFlower": "global:213 global:214",
        "MM8Round52QuestItems.DrumOfVictory": "global:223 global:225",
        "MM8Round52QuestItems.FalseReport": "global:188 global:298",
        "MM8Round52QuestItems.IdolOfTheSnake": "global:182 global:183",
        "MM8Round52QuestItems.NagaHide": "global:192",
        "MM8Round52QuestItems.PuzzleBox": "global:235 global:237",
        "MM8Round52QuestItems.RoyalWaspJelly": "global:197",
        "MM8Round52QuestItems.VialOfGraveEarth": "global:229 global:231",
        "MM8Round52QuestItems.WaspStingers": "global:205",
        "MM8Round52QuestItems.WyvernHorn": "global:243",
    },
    "bounded-input": {
        "MM8Alliances.NecromancersGuildRefusesTheBrazierFromAnAllyOfTheSun": "global:103",
        "MM8Alliances.TempleOfTheSunShutsOskarsDoorToAnAllyOfTheNecromancers": "d22:201",
        "MM8Arcomage.NativeTonkHandInAndRewardChestGate": "global:597",
        "MM8Arcomage.TonkHandsInOnlyAfterThePlayedLastInnWin": "global:597",
        "MM8CampaignQuestBreadth.DISABLED_AntidoteReward": "global:177 global:178",
        "MM8CampaignQuestBreadth.DISABLED_EclipseReward": "global:193 global:194",
        "MM8CampaignQuestBreadth.DISABLED_IdolReward": "global:182 global:183",
        "MM8CampaignQuestBreadth.DISABLED_OgreEarReward": "global:199",
        "MM8CampaignQuestBreadth.DISABLED_OgreExterminationReward": "global:198",
        "MM8CampaignQuestBreadth.DISABLED_PeltReward": "global:185",
        "MM8CampaignQuestBreadth.DISABLED_WolfExterminationReward": "global:184 global:186",
        "MM8CampaignTopics.ChangedHouseTopicCannotReuseHiddenRewardButton": "global:184 global:186",
        "MM8ClericPromotions.OriginalFollowupChecksSlotZeroAwardExcludesItAndRepeatsWithoutExperienceOrItems": "global:737",
        "MM8Collectibles.EveryFireResistancePatientTakesOnePotionOnceAndTheLastEndsTheRequest":
            "global:207 global:571 global:572 global:573 global:574 global:575 global:576",
        "MM8Collectibles.EveryYellowFeverPatientTakesOneCureOnceAndTheLastEndsTheOutbreak":
            "global:174 global:175 global:290 global:291 global:292 global:293 global:294 global:295",
        "MM8DarkElfPromotions.SeparateHouseFollowupGatesOnFirstAwardThenClearsQuestBeforePromotingNewFifth": "global:733",
        "MM8DragonPromotions.OriginalAndRegisteredInitialAndFollowupUseAllThreeActualRelocationSites": "global:62 global:736",
        "MM8DungeonTravel.TempleFindsTheProphecyInAnyMembersPack": "d05:10",
        "MM8DungeonTravel.TrollHomeIsFoundByWalkingOutWithEveryThunderLizardDead": "d43:10",
        "MM8EnvironmentEvents.ObeliskGivesItsClueOnce": "out01:150",
        "MM8EnvironmentEvents.OtherObelisksRecordDistinctCluesOnlyOnce":
            "out02:150 out03:150 out04:150 out05:150 out06:150 out07:150 out08:150 out13:150",
        "MM8KnightRelocations.OriginalAndRegisteredInitialAndFollowupUseAllThreeActualRelocationSites": "global:58 global:735",
        "MM8LichPromotions.OriginalFourthJarBypassesFifthAndFollowupHonoraryFifthFallsIntoMissingReply": "global:89 global:738",
        "MM8MinotaurPromotions.FollowupUsesActualSlotZeroAwardExcludesItAndPreservesItemsOnRepeat": "global:740",
        "MM8NativeQuestions.AllThreeAuthoredQuestionsAcceptBothMapBankAlternativesAndAsciiCase": "global:164 global:165 global:166",
        "MM8NativeQuestions.IncorrectBlankWhitespaceAndEscapeExecuteOnlyTheAuthoredIncorrectBranch": "global:164 global:165 global:166",
        "MM8RewardWitnesses.TopicItemRewardsGiveOnceWithFullPacksAndAHeldItem":
            "global:14 global:181 global:203 global:212 global:234 global:240 global:246 "
            "global:250 global:252 global:254 global:256 global:258 global:260 global:262 global:264 global:266",
        "MM8Round52Bosses.FortressFamilyIsFreedWithTheKeyItsJailerCarried": "d12:12",
        "MM8Round52Bosses.PirateLeaderFallsAndTheWayOutOfTheOutpostEndsThePirateWar": "d06:6 d06:501",
        "MM8Round52Bosses.InvadingPiratesFallAndRavenshoreIsFreed": "out02:4 out02:131",
        "MM8Round52Bosses.RavenshoreWolvesFallAndTheTimerStartsTheWolfHunt": "out02:132",
        "MM8TrollPromotions.DifferentNpcFollowupUsesHonoraryGateAndReorderedSlotZeroExclusionThenRepeatAwards": "global:734",
        "MM8UseCountLatches.IslandGatesTakeOneStoneAndThenCarryThePartyForFree": "out01:453 out01:465 out01:466 out01:467",
        "MM8VampirePromotions.FollowupUsesActualSlotZeroAwardExcludesItAndPreservesItemsOnRepeat": "global:739",
    },
}

QUEST_CATALOGUE = "MM8CampaignLedger.QuestBitRoutesMatchTheLedger"
PROMOTION_CATALOGUE = "MM8CampaignLedger.ClassChangesHappenOnlyInPromotionTopics"
ENDING_CATALOGUE = "MM8CampaignLedger.OnlyRavenshoresArrivalEndsTheCampaign"
FRESH_ENDING = "MM8FreshCampaignProfile.DISABLED_15_Ending"
FRESH_VERIFY_ENDING = "MM8FreshCampaignProfile.DISABLED_16_VerifyEnding"


def test_locations(test_tree):
    declaration = re.compile(r"^\s*GAME_TEST\(\s*(\w+)\s*,\s*(\w+)\s*\)")
    tests = {}
    for file in sorted(test_tree.glob("GameTests_MM8*.cpp")):
        for line, source in enumerate(file.read_text(encoding="utf-8").splitlines(), 1):
            if match := declaration.match(source):
                test = ".".join(match.groups())
                if test in tests:
                    raise ValueError(f"Duplicate MM8 game test {test}")
                tests[test] = f"test/Bin/GameTest/{file.name}:{line}"
    return tests


def event_id(site):
    if site.startswith("new-game:"):
        return "new-game"
    return site.rsplit(":", 1)[0]


def add_coverage(ledger):
    tests = test_locations(Path(__file__).resolve().parents[1] / "test/Bin/GameTest")
    mapped = {}

    def test_ref(name, scope):
        if name not in tests:
            ledger["unclassified"].append({"test": name, "reason": "missing-test-declaration"})
        mapped[name] = tests.get(name)
        return {"filter": name, "scope": scope}

    by_event = defaultdict(list)
    for scope, witnesses in WITNESSES.items():
        for name, events in witnesses.items():
            witness = test_ref(name, scope)
            for event in events.split():
                if event != "new-game" and event not in ledger["event_index"]:
                    ledger["unclassified"].append({"event": event, "reason": "missing-witness-event"})
                by_event[event].append(witness)

    summary = defaultdict(Counter)
    unmapped = defaultdict(list)

    def attach(row, route_id, kind, sites, catalogue=None, inactive=False):
        sites = set(sites)
        witnessed_events = sorted(sites & by_event.keys())
        open_events = sorted(sites - by_event.keys())
        status = ("inactive" if inactive else "uncovered" if not witnessed_events else
                  "partially-mapped" if open_events else "events-mapped")
        row["coverage"] = {
            "id": route_id, "status": status, "event_witnesses": {event: by_event[event] for event in witnessed_events},
            "unwitnessed_events": open_events,
        }
        if catalogue:
            row["coverage"]["catalogue_test"] = test_ref(catalogue, "source-catalogue")
        summary[kind][status] += 1
        if status in ("partially-mapped", "uncovered"):
            unmapped[kind].append(route_id)

    routes = ledger["routes"]
    for route in routes["journal"] + routes["nonjournal_state_routes"]:
        kind = route.get("category", "nonjournal-state")
        changes = route["setters"] + route["clearers"]
        sites = changes or route["checks"]
        attach(route, f"qbit:{route['bit']}", kind, map(event_id, sites), route.get("catalogue"),
               inactive=kind == "authored-unused")

    promotions = defaultdict(list)
    for row in routes["promotions"]:
        promotions[event_id(row["at"])].append(row)
    routes["promotion_topics"] = []
    for event, writes in sorted(promotions.items()):
        row = {"event": event, "writes": [write["at"] for write in writes], "class": writes[0]["class"]}
        attach(row, event, "promotion-topic", [event], PROMOTION_CATALOGUE)
        routes["promotion_topics"].append(row)

    for route in routes["nonjournal_rewards"]:
        route_id = f"{route['event']}/{route['trigger']}/{route['entry_step']}/{route['path_index']}"
        attach(route, route_id, "nonjournal-reward-path", [route["event"]])
        route["coverage"]["scope"] = "event-only"

    ending = ledger["ending"]
    ending["catalogue_test"] = test_ref(ENDING_CATALOGUE, "source-catalogue")
    for path in ending["paths"]:
        if "alliance_tests" not in path:
            continue
        dragons, necromancers = path["alliance_tests"]
        suffix = "ABCD"[int(dragons) + 2 * int(necromancers)]
        path["tests"] = [
            test_ref(f"MM8CampaignLedger.EndingEpilogue{suffix}", "bounded-input"),
            test_ref(FRESH_ENDING, "profile"),
            test_ref(FRESH_VERIFY_ENDING, "profile"),
        ]
    for outcome in ending["non_victory_outcomes"]:
        outcome["tests"] = [test_ref(name, "profile" if name == FRESH_VERIFY_ENDING else "bounded-input") for name in outcome["tests"]]
    for route in routes["native_special"]:
        route["tests"] = [test_ref(name, "bounded-input") for name in route["tests"]]

    ledger["coverage"] = {
        "semantics": {
            "events-mapped": "Each transition event has an input witness in at least one context.",
            "partially-mapped": "At least one transition event has no input witness.",
            "uncovered": "No transition event has an input witness.",
            "event-only": "A test reaches the event. Individual paths have no inferred test credit.",
            "earned-objective": "Actual item or objective acquisition and report input with declared placement or combat setup.",
            "bounded-input": "Actual input with supplied prerequisites or a bounded scenario.",
            "profile": "An exact disposable-profile step. Earlier steps establish the prerequisites.",
        },
        "counts": {kind: dict(counts) for kind, counts in sorted(summary.items())},
        "uncovered_or_partial": dict(sorted(unmapped.items())),
        "test_locations": dict(sorted(mapped.items())),
        "execution_evidence": "Source mapping only. Check the applicable run receipts for pass, failure or skip.",
    }
