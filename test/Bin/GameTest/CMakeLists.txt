cmake_minimum_required(VERSION 3.24 FATAL_ERROR)

set(GAME_TEST_MAIN_SOURCES
        GameTestCommon.cpp
        GameTestMain.cpp
        GameTestOptions.cpp
        MM6CampaignChain.cpp
        MM6SideQuests.cpp
        MM7CampaignChain.cpp
        MM7MalwickCampaign.cpp
        MM7CombatHarness.cpp
        GameTests_0000.cpp
        GameTests_0500.cpp
        GameTests_1000.cpp
        GameTests_1500.cpp
        GameTests_2000.cpp
        GameTests_2500.cpp
        GameTests_CreationPointBudget.cpp
        GameTests_CreationStatBonuses.cpp
        GameTests_LegacyTriggerHeaders.cpp
        GameTests_MM8.cpp
        GameTests_MM8CodexBooks.cpp
        GameTests_MM8CodexCrash.cpp
        GameTests_MM8CodexGeometry.cpp
        GameTests_MM8CodexGrayFaceInput.cpp
        GameTests_MM8CodexQuarantine.cpp
        GameTests_MM8CodexTextureReload.cpp
        GameTests_MM8Data12.cpp
        GameTests_MM8MediaFallbacks.cpp
        GameTests_MM8MediaStartup.cpp
        GameTests_MM8Round52GrayFace.cpp
        GameTests_MM8Round52Media.cpp
        GameTests_MM8ReadyActions.cpp
        GameTests_MM8Round52Bosses.cpp
        GameTests_MM8Round52GrayFacePlay.cpp
        GameTests_MM8Round52Promotions.cpp
        GameTests_MM8Round52QuestItems.cpp
        GameTests_MM8Round52Resources.cpp
        GameTests_MM8Round52World.cpp
        GameTests_MM8PortalSnapshot.cpp
        GameTests_MM8MonsterProjectiles.cpp
        GameTests_MM8HourOfPower.cpp
        GameTests_MM8HourOfPowerProfile.cpp
        GameTests_MM8ModStatus.cpp
        GameTests_MM8Round52Mods.cpp
        GameTests_MM8EnhancedMinotaurMods.cpp
        GameTests_MM8PrivateCosmetics.cpp
        GameTests_MM8PrivateCosmeticsProfile.cpp
        GameTests_MM8GrayFaceCombat.cpp
        GameTests_MM8GrayFaceSlots.cpp
        GameTests_MM8GrayFaceView.cpp
        GameTests_MM8SkillCorpseOwner.cpp
        GameTests_MM8StrongerBuffs.cpp
        GameTests_MM8GFPresentation.cpp
        GameTests_MM8GFMapFixes.cpp
        GameTests_MM8Age.cpp
        GameTests_MM8TransportLifecycle.cpp
        GameTests_MM8BuffDuration.cpp
        GameTests_MM8FortunesTurn.cpp
        GameTests_MM8Arcomage.cpp
        GameTests_MM8FortuneChests.cpp
        GameTests_MM8Transport.cpp
        GameTests_MM8BorderTravel.cpp
        GameTests_MM8DungeonTravel.cpp
        GameTests_MM8CodexFloor.cpp
        GameTests_MM8Exploration.cpp
        GameTests_MM8TravelSpells.cpp
        GameTests_MM8TravelFailure.cpp
        GameTests_MM8TravelBoundaryJourney.cpp
        GameTests_MM8Round52Travel.cpp
        GameTests_MM8ProjectileJourney.cpp
        GameTests_MM8Houses.cpp
        GameTests_MM8OpusDialogue.cpp
        GameTests_MM8OpusGroupNews.cpp
        GameTests_MM8IndoorBankTemple.cpp
        GameTests_MM8GuildJourney.cpp
        GameTests_MM8HouseFine.cpp
        GameTests_MM8CouncilAndJail.cpp
        GameTests_MM8Round52Alliance.cpp
        GameTests_MM8OpusServiceIdentity.cpp
        GameTests_MM8RecruitOfferMatrix.cpp
        GameTests_MM8Shops.cpp
        GameTests_MM8Rest.cpp
    GameTests_MM8NewDay.cpp
        GameTests_MM8Taverns.cpp
        GameTests_MM8Temple.cpp
        GameTests_MM8BankTemple.cpp
        GameTests_MM8Round52Collectibles.cpp
        GameTests_MM8Round52Service.cpp
        GameTests_MM8Services.cpp
        GameTests_MM8MagicGuilds.cpp
        GameTests_MM8Bounties.cpp
        GameTests_MM8NativeHunt.cpp
        GameTests_MM8Spells.cpp
        GameTests_MM8FrameComposition.cpp
        GameTests_MM8OffscreenFrame.cpp
        GameTests_MM8InterfaceCapture.cpp
        GameTests_MM8SpellsC1.cpp
        GameTests_MM8GrayFaceSpells.cpp
        GameTests_MM8Events.cpp
        GameTests_MM8EncounterJourney.cpp
        GameTests_MM8VariableBoundaries.cpp
    GameTests_MM8SpecialOpcodeConsumers.cpp
    GameTests_MM8GrayFaceConsumers.cpp
    GameTests_MM8ParserConsumers.cpp
    GameTests_MM8RelicConditionConsumers.cpp
    GameTests_MM8QuestionRecipients.cpp
    GameTests_MM8ChestInactiveRecipients.cpp
    GameTests_MM8PsychicShockCorrection.cpp
    GameTests_MM8SpellChestInputGaps.cpp
    GameTests_MM8TurnHireBeaconInput.cpp
    GameTests_MM8HourPowerPedestalInput.cpp
    GameTests_MM8TurnHireCommonInput.cpp
    GameTests_MM8GMAxeInput.cpp
    GameTests_MM8WaterWalkCadence.cpp
    GameTests_MM8Hazards.cpp
    GameTests_MM8Underwater.cpp
    GameTests_MM8ClubGenerationInput.cpp
        GameTests_MM8EnvironmentEvents.cpp
        GameTests_MM8EventSkillDoors.cpp
        GameTests_MM8EventRecipients.cpp
        GameTests_MM8Round52Evt.cpp
        GameTests_MM8TwoMapHunts.cpp
        GameTests_MM8EnvironmentEventsProfile.cpp
        GameTests_MM8NativeBookshelves.cpp
        GameTests_MM8UseCountLatches.cpp
        GameTests_MM8InteractionOcclusion.cpp
        GameTests_MM8ObjectInteraction.cpp
        GameTests_MM8MovingWorld.cpp
        GameTests_MM8PartyMovement.cpp
        GameTests_MM8SpellsC2.cpp
        GameTests_MM8SpellsB.cpp
        GameTests_MM8SpellsA.cpp
        GameTests_MM8Presentation.cpp
        GameTests_MM8Sounds.cpp
        GameTests_MM8Spellbook.cpp
        GameTests_MM8SpellSources.cpp
        GameTests_MM8TurnBased.cpp
        GameTests_MM8WeaponRecovery.cpp
        GameTests_MM8TurnMovementProfile.cpp
        GameTests_MM8Recruitment.cpp
        GameTests_MM8Inn.cpp
        GameTests_MM8CharacterUI.cpp
        GameTests_MM8InputSurfaces.cpp
        GameTests_MM8Round52Data.cpp
        GameTests_MM8Round52GrayFaceStability.cpp
        GameTests_MM8Round52UI.cpp
        GameTests_MM8EquipmentSelection.cpp
        GameTests_MM8Paperdoll.cpp
        GameTests_MM8HudSpellEffects.cpp
        GameTests_MM8PartyDeath.cpp
        GameTests_MM8PartyDeathProfile.cpp
        GameTests_MM8MagicGuildsProfile.cpp
        GameTests_MM8BankTempleProfile.cpp
        GameTests_MM8MasteryTraining.cpp
        GameTests_MM8MasteryTeachers.cpp
        GameTests_MM8Arena.cpp
        GameTests_MM8Currency.cpp
        GameTests_MM8SpecialJump.cpp
        GameTests_MM8SpellsSF.cpp
        GameTests_MM8Resistance.cpp
        GameTests_MM8GrayFaceOwners.cpp
        GameTests_MM8EventOwnerProfile.cpp
        GameTests_MM8BookshelfProfile.cpp
        GameTests_MM8UseCountProfile.cpp
        GameTests_MM8UseCountGateProfile.cpp
        GameTests_MM8DefeatLeaveProfile.cpp
        GameTests_MM8SessionResources.cpp
        GameTests_MM8SessionPersistence.cpp
        GameTests_MM8CustomRecruits.cpp
        GameTests_MM8RegisteredClassRules.cpp
        GameTests_MM8NativePromotions.cpp
        GameTests_MM8PromotionConservation.cpp
        GameTests_MM8ClericPromotions.cpp
        GameTests_MM8TrollPlate.cpp
        GameTests_MM8TrollPromotions.cpp
        GameTests_MM8TrollProfile.cpp
        GameTests_MM8MinotaurPromotions.cpp
        GameTests_MM8MinotaurProfile.cpp
        GameTests_MM8VampirePromotions.cpp
        GameTests_MM8VampireProfile.cpp
        GameTests_MM8DragonPromotions.cpp
        GameTests_MM8DragonProfile.cpp
        GameTests_MM8LichProfile.cpp
        GameTests_MM8KnightRelocationProfile.cpp
        GameTests_MM8RegisteredCreation.cpp
        GameTests_MM8CreationChoices.cpp
        GameTests_MM8FamilyProgressionProfile.cpp
        GameTests_MM8CreationScaling.cpp
        GameTests_MM8WindowInput.cpp
        GameTests_MM8StartingClassProfile.cpp
        GameTests_MM8KnightRelocations.cpp
        GameTests_MM8LichPromotions.cpp
        GameTests_MM8DarkElfPromotions.cpp
        GameTests_MM8DarkElfProfile.cpp
        GameTests_MM8ClericProfile.cpp
        GameTests_MM8ScopedPromotions.cpp
        GameTests_MM8ScopedPromotionProfile.cpp
        GameTests_MM8ClassEventAdmission.cpp
        GameTests_MM8ClassPackProfile.cpp
        GameTests_MM8NpcTopicContext.cpp
        GameTests_MM8InheritedAbsence.cpp
        GameTests_MM8Questions.cpp
        GameTests_MM8NativeQuestions.cpp
        GameTests_MM8Cannons.cpp
        GameTests_MM8CannonProfile.cpp
        GameTests_MM8ClassProfile.cpp
        GameTests_MM8CustomProfile.cpp
        GameTests_MM8Round52Custom.cpp
        GameTests_MM8RosterAdmissionProfile.cpp
        GameTests_HorseshoeSkillPoints.cpp
        GameTests_KeyBindings.cpp
        GameTests_LegacyTextInput.cpp
        GameTests_MM8OriginalSaves.cpp
        GameTests_MM8Round52Save.cpp
        GameTests_MM8SavePreviews.cpp
        GameTests_MM8Saves.cpp
        GameTests_MM8SaveBoundaries.cpp
        GameTests_MM8NpcOwnershipProfile.cpp
        GameTests_MM8InventoryOwnership.cpp
        GameTests_MM8VendorAdmission.cpp
        GameTests_MM8ServicePolicy.cpp
        GameTests_MM8MembershipTransactions.cpp
        GameTests_MM8ItemWire.cpp
        GameTests_MM8ChestTransactions.cpp
        GameTests_MM8SoftLocks.cpp
        GameTests_MM8ChestBulk.cpp
    GameTests_MM8CheckItems.cpp
        GameTests_MM8ChestBulkProfile.cpp
        GameTests_MM8TrainingProfile.cpp
        GameTests_MM8ChestProfile.cpp
        GameTests_MM8FortuneProfile.cpp
        GameTests_MM8FortuneOffersProfile.cpp
        GameTests_MM8FortunePaidProfile.cpp
        GameTests_MM8FortuneHeapTreeProfile.cpp
        GameTests_MM8HorseshoeProfile.cpp
        GameTests_MM8VendorProfile.cpp
        GameTests_MM8FortuneEnchantProfile.cpp
        GameTests_MM8FortuneBountyProfile.cpp
        GameTests_MM8Dragoon.cpp
        GameTests_MM8DragoonProfile.cpp
        GameTests_MM8Valkyrie.cpp
        GameTests_MM8Storage.cpp
        GameTests_MM8StorageProfile.cpp
        GameTests_MM8ModStateProfile.cpp
        GameTests_MM8FortuneStorageProfile.cpp
        GameTests_MM8ArtifactAcquisitions.cpp
        GameTests_MM8ArtifactCollection.cpp
        GameTests_MM8Seer.cpp
        GameTests_MM8SeerProfile.cpp
        GameTests_MM8FortuneArtifactProfile.cpp
        GameTests_MM8MinotaurConsumers.cpp
        GameTests_MM8MinotaurConsumersProfile.cpp
        GameTests_MM8EnhancedMinotaur.cpp
        GameTests_MM8EnhancedMinotaurProfile.cpp
        GameTests_MM8MapNotes.cpp
        GameTests_MM8MapNotesProfile.cpp
        GameTests_MM8JourneyProfile.cpp
        GameTests_MM8DungeonJourneyProfile.cpp
        GameTests_MM8CampaignEarnedProfile.cpp
        GameTests_MM8CampaignLedger.cpp
        GameTests_MM8CampaignQuestBreadth.cpp
        GameTests_MM8CampaignQuestItems.cpp
        GameTests_MM8WorldControlProfile.cpp
        GameTests_MM8WorldOwnershipJourney.cpp
        GameTests_MM8WorldReturn.cpp
        GameTests_MM8SystemsSkills.cpp
        GameTests_MM8NativeClassDomains.cpp
        GameTests_MM8NativeClassJourneys.cpp
        GameTests_MM8NativeClassConsistency.cpp
        GameTests_MM8SystemsTraining.cpp
        GameTests_MM8SystemsCombat.cpp
        GameTests_MM8SystemsEquipment.cpp
        GameTests_MM8SystemsConditions.cpp
        GameTests_MM8SystemsMagic.cpp
        GameTests_MM8SystemsRoster.cpp
        GameTests_MM8SystemsJourney.cpp
        GameTests_MM8CampaignProgression.cpp
        GameTests_MM8CampaignSpellCatalogue.cpp
        GameTests_MM8CampaignTopicRefresh.cpp
        GameTests_MM8EarlyQuestProfile.cpp
        GameTests_MM8Perception.cpp
        GameTests_MM8MapEventsProfile.cpp
        GameTests_MM8MapTimersProfile.cpp
        GameTests_MM8RegionalJourneyProfile.cpp
        GameTests_MM8MapTimers.cpp
        GameTests_MM8ItemEffects.cpp
        GameTests_MM8ArtifactEffects.cpp
        GameTests_MM8Regeneration.cpp
        GameTests_MM8RegenerationProfile.cpp
        GameTests_MM8ConditionEquipment.cpp
        GameTests_MM8ItemLifecycle.cpp
        GameTests_MM8ItemCatalog.cpp
        GameTests_MM8GrayFaceItemActions.cpp
        GameTests_MM8ItemContinuation.cpp
    GameTests_MM8MissileData.cpp
    GameTests_MM8MissileDataProfile.cpp
        GameTests_MM8FinalQuests.cpp
        GameTests_MM8FinalQuestProfile.cpp
        GameTests_MM8FreshCampaignProfile.cpp
        GameTests_MM8QuestRepairs.cpp
        GameTests_MM8QuestRepairsProfile.cpp
        GameTests_MM8ItemContinuationProfile.cpp
        GameTests_MM8ItemProducers.cpp
        GameTests_MM8RewardWitnesses.cpp
        GameTests_MM8ItemUse.cpp
        GameTests_MM8PartyStores.cpp
        GameTests_MM8Overlays.cpp
        GameTests_MM8MonsterSpells.cpp
        GameTests_MM8MonsterImpacts.cpp
        GameTests_MM8StolenRecovery.cpp
        GameTests_MM8StolenRecoveryProfile.cpp
        GameTests_MM8BooksAndNotes.cpp
        GameTests_MM8BookSideInteractions.cpp
        GameTests_MM8ActorAI.cpp
    GameTests_MM8MissileAliases.cpp
        GameTests_MM7Vendor.cpp
        GameTests_MM7HouseHours.cpp
        GameTests_MidnightClocks.cpp
        GameTests_MM7AllArtifactsEngine.cpp
        GameTests_MM7SoftLocks.cpp
        GameTests_MM7Bookshelves.cpp
        GameTests_MM7Combat.cpp
        GameTests_MonsterSpells.cpp
        GameTests_MM7SessionMods.cpp
        GameTests_MM7ConditionClearing.cpp
        GameTests_MM7CrashAutosave.cpp
        GameTests_MM7EnvironmentAudit.cpp
        GameTests_MM7ActorAudit.cpp
        GameTests_MM7EnemyAI.cpp
        GameTests_MM7ItemEffects.cpp
        GameTests_MM7ArchitectRing.cpp
        GameTests_MM7EventAudit.cpp
        GameTests_MM7CombatHarness.cpp
        GameTests_MM7Campaign.cpp
        GameTests_MM7CastlePath.cpp
        GameTests_MM7CastleRebuild.cpp
        GameTests_MM7HarmondaleStorage.cpp
        GameTests_MM7EmeraldContestAcquisition.cpp
        GameTests_MM7ScavengerPath.cpp
        GameTests_MM7CampaignChainC0.cpp
        GameTests_MM7CampaignChainC1.cpp
        GameTests_MM7CampaignChainC2.cpp
        GameTests_MM7CampaignChainC3.cpp
        GameTests_MM7CampaignChainC4.cpp
        GameTests_MM7CampaignChainC5.cpp
        GameTests_MM7CampaignChainC6.cpp
        GameTests_MM7CampaignChainC7.cpp
        GameTests_MM7DarkCampaignChainC3.cpp
        GameTests_MM7DarkCampaignChainC4.cpp
        GameTests_MM7DarkCampaignChainC5.cpp
        GameTests_MM7DarkCampaignChainC6.cpp
        GameTests_MM7DarkCampaignChainC7.cpp
        GameTests_MM7LightWalls.cpp
        GameTests_MM7LightAdvisors.cpp
        GameTests_MM7LightXenofex.cpp
        GameTests_MM7LightSeam.cpp
        GameTests_MM7LightAssassination.cpp
        GameTests_MM7OverthrusterRoute.cpp
        GameTests_MM7MovementHarness.cpp
        GameTests_MM7TransitionCombat.cpp
        GameTests_MM7PitCubeAcquisition.cpp
        GameTests_MM7XenofexCombat.cpp
        GameTests_MM7LightItems.cpp
        GameTests_MM7MissingContestants.cpp
        GameTests_MM7Minimap.cpp
        GameTests_MM7DavrikRing.cpp
        GameTests_MM7DarronDeck.cpp
        GameTests_MM7ArcomageChampion.cpp
        GameTests_MM7ObeliskPuzzle.cpp
        GameTests_MM7WarAlternatives.cpp
        GameTests_MM7MalwickNiles.cpp
        GameTests_MM7MalwickCampaign.cpp
        GameTests_MM7Griffins.cpp
        GameTests_MM7MountNighon.cpp
        GameTests_MM7SeasonsStole.cpp
        GameTests_MM7NinjaPromotion.cpp
        GameTests_MM7SpyPromotion.cpp
        GameTests_MM7StrangeTemple.cpp
        GameTests_MM7ThreePaintings.cpp
        GameTests_MM7ThreeStatuettes.cpp
        GameTests_MM7KerridLetter.cpp
        GameTests_MM7LanternOfLight.cpp
        GameTests_MM7Promotions.cpp
        GameTests_MM7ArchmagePromotion.cpp
        GameTests_MM7ArcherPathPromotions.cpp
        GameTests_MM7HaldarsRemains.cpp
        GameTests_MM7GiantsWishWell.cpp
        GameTests_MM7DeyjaGuards.cpp
        GameTests_MM7CastleFlags.cpp
        GameTests_MM7AvleeRock.cpp
        GameTests_MM7ColonyZod.cpp
        GameTests_MM7LichPromotion.cpp
        GameTests_MM7AssassinPromotion.cpp
        GameTests_MM7BlackKnightPromotion.cpp
        GameTests_MM7ChampionPromotion.cpp
        GameTests_MM7PriestPromotion.cpp
        GameTests_MM7MasterPromotion.cpp
        GameTests_MM7PaladinPathPromotions.cpp
        GameTests_MM7RangerLordPromotion.cpp
        GameTests_MM7BountyHunterPromotion.cpp
        GameTests_MM7TempleOfMoon.cpp
        GameTests_MM7StoneCityTroglodytes.cpp
        GameTests_MM7WizardPromotion.cpp
        GameTests_MM7WarlockPromotion.cpp
        GameTests_MM7BarrowTraversal.cpp
        GameTests_MM7DarkGuild.cpp
        GameTests_MM7Telekinesis.cpp
        GameTests_MM7Scrolls.cpp
        GameTests_MM7PaperdollReplacement.cpp
        GameTests_MM7InterfaceCapture.cpp
        GameTests_MM7MinotaurEquipmentAudit.cpp
        GameTests_MM6HdRendering.cpp
        GameTests_MM6.cpp
        GameTests_MM6LoadingAnimation.cpp
        GameTests_MM6CampaignChainC0.cpp
        GameTests_MM6CampaignChainC1.cpp
        GameTests_MM6CampaignChainC2.cpp
        GameTests_MM6CampaignChainC3.cpp
        GameTests_MM6CampaignChainC4.cpp
        GameTests_MM6CampaignChainC5.cpp
        GameTests_MM6CampaignChainC6.cpp
        GameTests_MM6CampaignChainC7.cpp
        GameTests_MM6CampaignChainC8.cpp
        GameTests_MM6CampaignChainC9.cpp
        GameTests_MM6CharacterBitEvent.cpp
        GameTests_MM6EventVariables.cpp
        GameTests_MM6WallPlate.cpp
        GameTests_MM6Creation.cpp
        GameTests_MM6FlyingEvent.cpp
        GameTests_MM6IndoorFacetEvent.cpp
        GameTests_MM6MonthEvent.cpp
        GameTests_MM6PartyCreation.cpp
        GameTests_MM6SkillAudit.cpp
        GameTests_MM6SkillEvent.cpp
        GameTests_MM6OriginalNoopEvent.cpp
        GameTests_MM6Save.cpp
        GameTests_MM6Houses.cpp)
set(GAME_TEST_MAIN_HEADERS
        MM8FortuneTestHelpers.h
        MM8WaterCasterTestHelpers.h
        MM8DragoonTestHelpers.h
        MM8DragoonProfileTestHelpers.h
        MM8StorageProfileTestHelpers.h
        MM8FortuneArtifactTestHelpers.h
        MM8MinotaurConsumerTestHelpers.h
        MM8EnhancedMinotaurTestHelpers.h
        MM8MinotaurRecruitTestHelpers.h
        MM8MapNoteTestHelpers.h
        MM8NpcScriptTestHelpers.h
        WorldMapForTest.h
        MM8OreTestHelpers.h
        MM8VendorTestHelpers.h
        MM8SeerTestHelpers.h
        MM8HorseshoeTestHelpers.h
        MM8ArrivalTestHelpers.h
        MM8DungeonFaceTestHelpers.h
        GameTestCommon.h
        GameTestOptions.h
        NativeSaveProfileForTest.h
        MM6CampaignChain.h
        MM6SideQuests.h
        MM7CampaignChain.h
        MM7CombatHarness.h
        SummonTestHelpers.h
        RendererBenchmarkForTest.h
        RendererBitmapIntegrityForTest.h
        WorldTextureStateForTest.h)

add_executable(OpenEnroth_GameTest ${GAME_TEST_MAIN_SOURCES} ${GAME_TEST_MAIN_HEADERS})
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Chest.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6AllArtifacts.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6FortunesTurn.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Artifacts.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6WeaponEnchants.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6MonsterSpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SkillBonus.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SaveDispatch.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Menus.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Hirelings.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6GrayFaceShared.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6CreationItemSeed.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SpawnedActorSection.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6V4PostEntryCandidate.cpp)
target_sources(OpenEnroth_GameTest PRIVATE MM6V4AfterActionCaptureForTest.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6V4FreshChildReplay.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6V5AfterActionFreshChildReplay.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6V5SecondFreshChildReplay.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6V5OutdoorSourceAudit.cpp)
target_sources(OpenEnroth_GameTest PRIVATE MM6MapEntranceForTest.h)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6MapSweep.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6V5NormalLoadMenu.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6HudAudit.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6TopPanel.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PortraitAlert.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PortraitOverlays.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PortraitSelection.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6OffscreenFrame.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Transition.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM7OffscreenFrame.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM7FrontendCapture.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM7CastAdmission.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM7DisposableSave.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_SaveRetention.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Combat.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6GiveItemEvent.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6BorderRest.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6StreetNpcs.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Questions.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6NpcDialogue.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Arena.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Calendar.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Books.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6CharacterScreen.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6MinotaurEquipment.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Spellbook.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6ItemUse.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6TravelSpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Beacons.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6RestRobustness.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PlayerSpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6ConsolidatedSpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6ElementalSpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SpiritMindBodySpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6LightDarkSpells.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6NewGame.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6MapTravel.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6MapVisit.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PartyDeath.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PartyFall.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6PartyMovement.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SaveAnywhere.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Decorations.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Transport.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Nicolai.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Autosave.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6HouseExit.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Jail.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6ControlCenter.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Finale.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Bow.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6FirstCombat.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Dungeons.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6MonsterFamilies.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Encounters.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6EventRewards.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SaveStates.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SystemsAudit.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SaveThumbnails.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6Promotions.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SideQuestsNewSorpigal.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SideQuestsIronfist.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SideQuestsFreeHaven.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SideQuestsBlackshire.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SideQuestsMist.cpp)
target_sources(OpenEnroth_GameTest PRIVATE GameTests_MM6SideQuestsDarkmoor.cpp)
target_link_libraries(OpenEnroth_GameTest PUBLIC application testing_game library_cli library_platform_main library_stack_trace
        engine_mm6_save_runtime engine_mm6_spawn_actor_section)
target_link_libraries(OpenEnroth_GameTest PRIVATE sol2::sol2 libluajit glad)

target_check_style(OpenEnroth_GameTest)

add_custom_target(Run_GameTest
        OpenEnroth_GameTest --test-path ${OE_TESTDATA_PATH}
        DEPENDS OpenEnroth_GameTest
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        USES_TERMINAL) # USES_TERMINAL makes the command print progress as it goes.

add_custom_target(Run_GameTest_Headless
        OpenEnroth_GameTest --test-path ${OE_TESTDATA_PATH} --headless
        DEPENDS OpenEnroth_GameTest
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        USES_TERMINAL)

add_custom_target(Run_GameTest_Parallel
        Python::Interpreter ${CMAKE_SOURCE_DIR}/thirdparty/gtest_parallel/gtest-parallel --print_test_times
            $<TARGET_FILE:OpenEnroth_GameTest> -- --test-path ${OE_TESTDATA_PATH}
        DEPENDS OpenEnroth_GameTest
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        USES_TERMINAL)

add_custom_target(Run_GameTest_Headless_Parallel
        Python::Interpreter ${CMAKE_SOURCE_DIR}/thirdparty/gtest_parallel/gtest-parallel --print_test_times
            $<TARGET_FILE:OpenEnroth_GameTest> -- --test-path ${OE_TESTDATA_PATH} --headless
        DEPENDS OpenEnroth_GameTest
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        USES_TERMINAL)
