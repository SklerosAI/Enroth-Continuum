#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include "Application/Startup/GameStarter.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "Testing/Game/GameTest.h"
#include "Testing/Game/TestController.h"

#include "Library/StackTrace/StackTraceOnCrash.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Format.h"
#include "Utility/String/Split.h"
#include "Utility/UnicodeCrt.h"
#include "Utility/Exception.h"

#include "GameTestOptions.h"
#include "MM6CampaignChain.h"
#include "MM8MediaStartupCapture.h"

static constexpr std::string_view mm8DisposableMarker = ".codex-mm8-disposable-profile";
static constexpr std::string_view mm8NativeProfileMarker = ".enroth-mm8-profile";
static constexpr std::array<std::string_view, 3> mm8OriginalSaveFilters = {
    "MM8OriginalSaves.DISABLED_Autosave", "MM8OriginalSaves.DISABLED_FirstManualSave", "MM8OriginalSaves.DISABLED_SecondManualSave",
};
static constexpr std::string_view mm8SaveSchemaFilter = "MM8SaveSchema.DISABLED_OldNeutralMigratesAndFutureRngRefusesBackup";
static constexpr std::string_view mm8ProfileWriteFilter = "MM8SessionPersistence.DISABLED_WriteNativeProfile";
static constexpr std::string_view mm8ProfileReadFilter = "MM8SessionPersistence.DISABLED_ReloadNativeProfile";
static constexpr std::string_view mm8ProfileVerifyFilter = "MM8SessionPersistence.DISABLED_VerifyRetainedNativeProfile";
static constexpr std::string_view mm8CustomProfileWriteFilter = "MM8CustomProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8CustomProfileReadFilter = "MM8CustomProfile.DISABLED_ReloadProfile";
static constexpr std::string_view mm8CustomProfileVerifyFilter = "MM8CustomProfile.DISABLED_VerifyRetainedProfile";
static constexpr std::string_view mm8CustomProfileCaptureFilter = "MM8CustomProfile.DISABLED_CaptureRetainedInspection";
static constexpr std::string_view mm8CustomProfileRefuseFilter = "MM8CustomProfile.DISABLED_RefuseRemovedManifest";
static constexpr std::string_view mm8RecruitVersionProfileWriteFilter = "MM8RecruitVersionProfile.DISABLED_WriteVersion1";
static constexpr std::string_view mm8RecruitVersionProfileRemovedFilter = "MM8RecruitVersionProfile.DISABLED_RefuseRemovedPack";
static constexpr std::array<std::string_view, 5> mm8RecruitVersionProfileFilters = {
    mm8RecruitVersionProfileWriteFilter, "MM8RecruitVersionProfile.DISABLED_MigrateVersion2",
    "MM8RecruitVersionProfile.DISABLED_RefuseVersion3", mm8RecruitVersionProfileRemovedFilter,
    "MM8RecruitVersionProfile.DISABLED_VerifyVersion2",
};
static constexpr std::string_view mm8ClassVersionProfileWriteFilter = "MM8ClassVersionProfile.DISABLED_WriteForm1";
static constexpr std::string_view mm8ClassVersionProfileRemovedFilter = "MM8ClassVersionProfile.DISABLED_RefuseRemovedPack";
static constexpr std::array<std::string_view, 5> mm8ClassVersionProfileFilters = {
    mm8ClassVersionProfileWriteFilter, "MM8ClassVersionProfile.DISABLED_MigrateForm2", "MM8ClassVersionProfile.DISABLED_RefuseForm3",
    mm8ClassVersionProfileRemovedFilter, "MM8ClassVersionProfile.DISABLED_VerifyForm2",
};
static constexpr std::string_view mm8ClassProfileWriteFilter = "MM8ClassProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 7> mm8ClassProfileFilters = {
    mm8ClassProfileWriteFilter, "MM8ClassProfile.DISABLED_ReloadProfile", "MM8ClassProfile.DISABLED_VerifyRetainedProfile",
    "MM8ClassProfile.DISABLED_RefuseMissingProvider", "MM8ClassProfile.DISABLED_RefuseMissingForm",
    "MM8ClassProfile.DISABLED_RefuseVersion", "MM8ClassProfile.DISABLED_RefuseShadow",
};
static constexpr std::string_view mm8ScopedPromotionProfileWriteFilter = "MM8ScopedPromotionProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 7> mm8ScopedPromotionProfileFilters = {
    mm8ScopedPromotionProfileWriteFilter, "MM8ScopedPromotionProfile.DISABLED_ContinueProfile",
    "MM8ScopedPromotionProfile.DISABLED_VerifyRetainedProfile", "MM8ScopedPromotionProfile.DISABLED_RefuseMissingProvider",
    "MM8ScopedPromotionProfile.DISABLED_RefuseMissingForm", "MM8ScopedPromotionProfile.DISABLED_RefuseVersion",
    "MM8ScopedPromotionProfile.DISABLED_RefuseShadow",
};
static constexpr std::string_view mm8ClassPackBaselineFilter = "MM8ClassPackProfile.DISABLED_WriteNativeBaseline";
static constexpr std::string_view mm8ClericProfileWriteFilter = "MM8ClericProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8ClericProfileFilters = {
    mm8ClericProfileWriteFilter, "MM8ClericProfile.DISABLED_ContinueProfile", "MM8ClericProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MinotaurProfileWriteFilter = "MM8MinotaurProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8MinotaurProfileFilters = {
    mm8MinotaurProfileWriteFilter, "MM8MinotaurProfile.DISABLED_ContinueProfile", "MM8MinotaurProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8VampireProfileWriteFilter = "MM8VampireProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8VampireProfileFilters = {
    mm8VampireProfileWriteFilter, "MM8VampireProfile.DISABLED_ContinueProfile", "MM8VampireProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8LichPackProfileWriteFilter = "MM8LichProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8LichPackProfileFilters = {
    mm8LichPackProfileWriteFilter, "MM8LichProfile.DISABLED_ContinueProfile", "MM8LichProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8FamilyProgressionWriteFilter = "MM8FamilyProgressionProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8FamilyProgressionFilters = {
    mm8FamilyProgressionWriteFilter, "MM8FamilyProgressionProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8StartingClassProfileWriteFilter = "MM8StartingClassProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8StartingClassProfileFilters = {
    mm8StartingClassProfileWriteFilter, "MM8StartingClassProfile.DISABLED_ContinueProfile", "MM8StartingClassProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8DarkElfProfileWriteFilter = "MM8DarkElfProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8DarkElfProfileFilters = {
    mm8DarkElfProfileWriteFilter, "MM8DarkElfProfile.DISABLED_ContinueProfile", "MM8DarkElfProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8KnightRelocationProfileWriteFilter = "MM8KnightRelocationProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8KnightRelocationProfileFilters = {
    mm8KnightRelocationProfileWriteFilter, "MM8KnightRelocationProfile.DISABLED_ContinueProfile", "MM8KnightRelocationProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8DragonProfileWriteFilter = "MM8DragonProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8DragonProfileFilters = {
    mm8DragonProfileWriteFilter, "MM8DragonProfile.DISABLED_ContinueProfile", "MM8DragonProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8TrollProfileWriteFilter = "MM8TrollProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8TrollProfileFilters = {
    mm8TrollProfileWriteFilter, "MM8TrollProfile.DISABLED_ContinueProfile", "MM8TrollProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::array<std::string_view, 9> mm8ClassPackProfileFilters = {
    mm8ClassPackBaselineFilter, "MM8ClassPackProfile.DISABLED_WriteProfile", "MM8ClassPackProfile.DISABLED_ContinueProfile",
    "MM8ClassPackProfile.DISABLED_VerifyRetainedProfile", "MM8ClassPackProfile.DISABLED_LoadWithoutQuestBindings",
    "MM8ClassPackProfile.DISABLED_RefuseMissingProvider", "MM8ClassPackProfile.DISABLED_RefuseMissingForm",
    "MM8ClassPackProfile.DISABLED_RefuseVersion", "MM8ClassPackProfile.DISABLED_RefuseShadow",
};
static constexpr std::string_view mm8AppearanceProfileWriteFilter = "MM8AppearanceProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8AppearanceProfileCaptureFilter = "MM8AppearanceProfile.DISABLED_CaptureLoadedProfile";
static constexpr std::array<std::string_view, 6> mm8AppearanceProfileFilters = {
    mm8AppearanceProfileWriteFilter, "MM8AppearanceProfile.DISABLED_ContinueProfile", "MM8AppearanceProfile.DISABLED_VerifyRetainedProfile",
    "MM8AppearanceProfile.DISABLED_RefuseRequiredProvider", "MM8AppearanceProfile.DISABLED_RefuseRenderedFit", mm8AppearanceProfileCaptureFilter,
};
static constexpr std::string_view mm8AppearanceVersionProfileRemovedFilter = "MM8AppearanceVersionProfile.DISABLED_RefuseRemovedPack";
static constexpr std::array<std::string_view, 4> mm8AppearanceVersionProfileFilters = {
    "MM8AppearanceVersionProfile.DISABLED_MigrateVersion", "MM8AppearanceVersionProfile.DISABLED_RefuseVersion",
    mm8AppearanceVersionProfileRemovedFilter, "MM8AppearanceVersionProfile.DISABLED_VerifyVersion",
};
static constexpr std::string_view mm8QuestionProfileWriteFilter = "MM8NativeQuestions.DISABLED_WriteQuestionProfile";
static constexpr std::string_view mm8QuestionQuickKeysProfileWriteFilter = "MM8NativeQuestions.DISABLED_WriteQuickKeysQuestionProfile";
static constexpr std::array<std::string_view, 5> mm8QuestionProfileFilters = {
    mm8QuestionProfileWriteFilter, "MM8NativeQuestions.DISABLED_ContinueQuestionProfile",
    "MM8NativeQuestions.DISABLED_VerifyQuestionProfile", mm8QuestionQuickKeysProfileWriteFilter,
    "MM8NativeQuestions.DISABLED_VerifyQuickKeysQuestionProfile",
};
static constexpr std::string_view mm8CannonProfileWriteFilter = "MM8CannonProfile.DISABLED_WriteCannonProfile";
static constexpr std::array<std::string_view, 3> mm8CannonProfileFilters = {
    mm8CannonProfileWriteFilter, "MM8CannonProfile.DISABLED_ContinueCannonProfile",
    "MM8CannonProfile.DISABLED_VerifyCannonProfile",
};
static constexpr std::string_view mm8JumpProfileWriteFilter = "MM8SpecialJump.DISABLED_WriteProfile";
static constexpr std::string_view mm8JumpProfileReadFilter = "MM8SpecialJump.DISABLED_ReloadProfile";
static constexpr std::string_view mm8LichProfileWriteFilter = "MM8NativePromotions.DISABLED_WriteLichProfile";
static constexpr std::string_view mm8LichProfileReadFilter = "MM8NativePromotions.DISABLED_ReadLichProfile";
static constexpr std::string_view mm8AdmissionProfileWriteFilter = "MM8RosterAdmissionProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8AdmissionProfileAdmitFilter = "MM8RosterAdmissionProfile.DISABLED_AdmitProfile";
static constexpr std::string_view mm8AdmissionProfileReadFilter = "MM8RosterAdmissionProfile.DISABLED_ReloadProfile";
static constexpr std::string_view mm8ArenaProfileWriteFilter = "MM8Arena.DISABLED_NativeProfileRefusal";
static constexpr std::string_view mm8CurrencyProfileWriteFilter = "MM8Currency.DISABLED_WriteProfile";
static constexpr std::string_view mm8CurrencyProfileReadFilter = "MM8Currency.DISABLED_ReloadProfile";
static constexpr std::string_view mm8CurrencyProfileVerifyFilter = "MM8Currency.DISABLED_VerifyRetainedProfile";
static constexpr std::string_view mm8BorderProfileWriteFilter = "MM8BorderTravel.DISABLED_WriteBorderDepartureProfile";
static constexpr std::string_view mm8BorderProfileReadFilter = "MM8BorderTravel.DISABLED_ReadBorderDepartureProfile";
static constexpr std::string_view mm8BorderRollbackProfileWriteFilter = "MM8BorderRollbackProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8BorderRollbackProfileFilters = {
    mm8BorderRollbackProfileWriteFilter, "MM8BorderRollbackProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8TravelRollbackProfileWriteFilter = "MM8TravelRollbackProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8TravelRollbackProfileFilters = {
    mm8TravelRollbackProfileWriteFilter, "MM8TravelRollbackProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8DoorFailureProfileWriteFilter = "MM8DoorFailureProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8DoorFailureProfileFilters = {
    mm8DoorFailureProfileWriteFilter, "MM8DoorFailureProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8DungeonPassageProfileWriteFilter = "MM8DungeonPassageProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8DungeonPassageProfileFilters = {
    mm8DungeonPassageProfileWriteFilter, "MM8DungeonPassageProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8DungeonReturnProfileWriteFilter = "MM8DungeonReturnProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8DungeonReturnProfileFilters = {
    mm8DungeonReturnProfileWriteFilter, "MM8DungeonReturnProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8SeerProfileWriteFilter = "MM8SeerProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8SeerProfileFilters = {
    mm8SeerProfileWriteFilter, "MM8SeerProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8MapMusicProfileWriteFilter = "MM8MapMusicProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8MapMusicProfileFilters = {
    mm8MapMusicProfileWriteFilter, "MM8MapMusicProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8AutomapProfileWriteFilter = "MM8AutomapProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8AutomapProfileFilters = {
    mm8AutomapProfileWriteFilter, "MM8AutomapProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8ExplorationProfileWriteFilter = "MM8ExplorationProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8ExplorationProfileFilters = {
    mm8ExplorationProfileWriteFilter, "MM8ExplorationProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8WorldReturnProfileWriteFilter = "MM8WorldReturnProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8WorldReturnProfileFilters = {
    mm8WorldReturnProfileWriteFilter, "MM8WorldReturnProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8WorldSweepProfileWriteFilter = "MM8WorldSweepProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8SilentGreetingWriteFilter = "MM8NpcScriptDomains.DISABLED_SaveSilentGreeting";
static constexpr std::string_view mm8SilentGreetingReadFilter = "MM8NpcScriptDomains.DISABLED_ReloadSilentGreeting";
static constexpr std::array<std::string_view, 2> mm8WorldSweepProfileFilters = {
    mm8WorldSweepProfileWriteFilter, "MM8WorldSweepProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8ConnectionLedgerFilter = "MM8WorldConnections.DISABLED_WriteConnectionLedger";
static constexpr std::string_view mm8AutosaveBoundaryProfileWriteFilter = "MM8AutosaveBoundaryProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8AutosaveBoundaryProfileFilters = {
    mm8AutosaveBoundaryProfileWriteFilter, "MM8AutosaveBoundaryProfile.DISABLED_ContinueProfile",
    "MM8AutosaveBoundaryProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8WarlordRingProfileWriteFilter = "MM8WarlordRingProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8WarlordRingProfileFilters = {
    mm8WarlordRingProfileWriteFilter, "MM8WarlordRingProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8TransportProfileWriteFilter = "MM8Transport.DISABLED_WritePaidDepartureProfile";
static constexpr std::string_view mm8TransportProfileReadFilter = "MM8Transport.DISABLED_ReadPaidDepartureProfile";
static constexpr std::string_view mm8ShopProfileWriteFilter = "MM8ShopProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8ShopProfileFilters = {
    mm8ShopProfileWriteFilter, "MM8ShopProfile.DISABLED_ContinueProfile", "MM8ShopProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8VendorProfileWriteFilter = "MM8VendorProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8VendorProfileFilters = {
    mm8VendorProfileWriteFilter, "MM8VendorProfile.DISABLED_ContinueProfile", "MM8VendorProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8HorseshoeProfileWriteFilter = "MM8HorseshoeProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8HorseshoeProfileFilters = {
    mm8HorseshoeProfileWriteFilter, "MM8HorseshoeProfile.DISABLED_ContinueProfile", "MM8HorseshoeProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MapNotesProfileWriteFilter = "MM8MapNotesProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8MapNotesProfileFilters = {
    mm8MapNotesProfileWriteFilter, "MM8MapNotesProfile.DISABLED_ContinueProfile", "MM8MapNotesProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MapNoteEditProfileWriteFilter = "MM8MapNoteEditProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8MapNoteEditProfileFilters = {
    mm8MapNoteEditProfileWriteFilter, "MM8MapNoteEditProfile.DISABLED_EditProfile", "MM8MapNoteEditProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8FortuneEnchantProfileWriteFilter = "MM8FortuneEnchantProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8FortuneEnchantProfileFilters = {
    mm8FortuneEnchantProfileWriteFilter, "MM8FortuneEnchantProfile.DISABLED_ContinueProfile", "MM8FortuneEnchantProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8FortuneBountyProfileWriteFilter = "MM8FortuneBountyProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8FortuneBountyProfileFilters = {
    mm8FortuneBountyProfileWriteFilter, "MM8FortuneBountyProfile.DISABLED_VerifyDisabledProfile",
    "MM8FortuneBountyProfile.DISABLED_ContinueProfile", "MM8FortuneBountyProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8EnhancedMinotaurProfileWriteFilter = "MM8EnhancedMinotaurProfile.DISABLED_WriteNativeBaseline";
static constexpr std::array<std::string_view, 5> mm8EnhancedMinotaurProfileFilters = {
    mm8EnhancedMinotaurProfileWriteFilter, "MM8EnhancedMinotaurProfile.DISABLED_WriteProfile", "MM8EnhancedMinotaurProfile.DISABLED_ContinueProfile",
    "MM8EnhancedMinotaurProfile.DISABLED_VerifyRetainedProfile", "MM8EnhancedMinotaurProfile.DISABLED_RefuseDisabledProfile",
};
static constexpr std::string_view mm8MinotaurRecruitProfileWriteFilter = "MM8EnhancedMinotaurRecruitProfile.DISABLED_WriteNativeRecruits";
static constexpr std::array<std::string_view, 3> mm8MinotaurRecruitProfileFilters = {
    mm8MinotaurRecruitProfileWriteFilter, "MM8EnhancedMinotaurRecruitProfile.DISABLED_AdoptNativeRecruits",
    "MM8EnhancedMinotaurRecruitProfile.DISABLED_VerifyRetainedRecruits",
};
static constexpr std::string_view mm8DragoonProfileWriteFilter = "MM8DragoonProfile.DISABLED_WriteNativeBaseline";
static constexpr std::array<std::string_view, 6> mm8DragoonProfileFilters = {
    mm8DragoonProfileWriteFilter, "MM8DragoonProfile.DISABLED_WriteProfile", "MM8DragoonProfile.DISABLED_ContinueProfile",
    "MM8DragoonProfile.DISABLED_VerifyRetainedProfile", "MM8DragoonProfile.DISABLED_AdoptDisabledProfile",
    "MM8DragoonProfile.DISABLED_RefuseDisabledProfile",
};
static constexpr std::string_view mm8FinalQuestProfileWriteFilter = "MM8FinalQuestProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8FinalQuestProfileFilters = {
    mm8FinalQuestProfileWriteFilter, "MM8FinalQuestProfile.DISABLED_ContinueProfile", "MM8FinalQuestProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8StolenRecoveryProfileWriteFilter = "MM8StolenRecoveryProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8StolenRecoveryProfileFilters = {
    mm8StolenRecoveryProfileWriteFilter, "MM8StolenRecoveryProfile.DISABLED_ContinueProfile", "MM8StolenRecoveryProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8NewDayProfileWriteFilter = "MM8NewDayProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8NewDayProfileFilters = {
    mm8NewDayProfileWriteFilter, "MM8NewDayProfile.DISABLED_ContinueProfile", "MM8NewDayProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8QuestRepairsProfileWriteFilter = "MM8QuestRepairsProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8QuestRepairsProfileFilters = {
    mm8QuestRepairsProfileWriteFilter, "MM8QuestRepairsProfile.DISABLED_ContinueProfile", "MM8QuestRepairsProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8TurnMovementProfileWriteFilter = "MM8TurnMovementProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8TurnMovementProfileFilters = {
    mm8TurnMovementProfileWriteFilter, "MM8TurnMovementProfile.DISABLED_ContinueProfile", "MM8TurnMovementProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MissileDataProfileWriteFilter = "MM8MissileDataProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8MissileDataProfileFilters = {
    mm8MissileDataProfileWriteFilter, "MM8MissileDataProfile.DISABLED_ContinueProfile", "MM8MissileDataProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8NativeClassConsistencyWriteFilter = "MM8NativeClassConsistencyProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8NativeClassConsistencyFilters = {
    mm8NativeClassConsistencyWriteFilter, "MM8NativeClassConsistencyProfile.DISABLED_ContinueProfile",
    "MM8NativeClassConsistencyProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8NativeClassJourneyWriteFilter = "MM8NativeClassJourneyProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8NativeClassJourneyFilters = {
    mm8NativeClassJourneyWriteFilter, "MM8NativeClassJourneyProfile.DISABLED_TravelAndRestProfile",
    "MM8NativeClassJourneyProfile.DISABLED_DefeatProfile", "MM8NativeClassJourneyProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8RegenerationProfileWriteFilter = "MM8RegenerationProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8RegenerationProfileFilters = {
    mm8RegenerationProfileWriteFilter, "MM8RegenerationProfile.DISABLED_ContinueProfile", "MM8RegenerationProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8EventOwnerProfileWriteFilter = "MM8EventOwnerProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8EventOwnerProfileFilters = {
    mm8EventOwnerProfileWriteFilter, "MM8EventOwnerProfile.DISABLED_ContinueProfile", "MM8EventOwnerProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8DefeatLeaveProfileWriteFilter = "MM8DefeatLeaveProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8DefeatLeaveProfileFilters = {
    mm8DefeatLeaveProfileWriteFilter, "MM8DefeatLeaveProfile.DISABLED_ContinueProfile", "MM8DefeatLeaveProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8PortalSnapshotProfileWriteFilter = "MM8PortalSnapshotProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8PortalSnapshotProfileFilters = {
    mm8PortalSnapshotProfileWriteFilter, "MM8PortalSnapshotProfile.DISABLED_ContinueProfile", "MM8PortalSnapshotProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8BeaconImagesProfileWriteFilter = "MM8BeaconImagesProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8BeaconImagesProfileFilters = {
    mm8BeaconImagesProfileWriteFilter, "MM8BeaconImagesProfile.DISABLED_ContinueProfile", "MM8BeaconImagesProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8LloydDepartureProfileWriteFilter = "MM8LloydDepartureProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8LloydDepartureProfileFilters = {
    mm8LloydDepartureProfileWriteFilter, "MM8LloydDepartureProfile.DISABLED_ContinueProfile", "MM8LloydDepartureProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8AgeProfileWriteFilter = "MM8AgeProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8AgeProfileFilters = {
    mm8AgeProfileWriteFilter, "MM8AgeProfile.DISABLED_ContinueProfile", "MM8AgeProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8TransportLeaveProfileWriteFilter = "MM8TransportLeaveProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8TransportLeaveProfileFilters = {
    mm8TransportLeaveProfileWriteFilter, "MM8TransportLeaveProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8EventSkillsProfileWriteFilter = "MM8EventSkillsProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8EventSkillsProfileFilters = {
    mm8EventSkillsProfileWriteFilter, "MM8EventSkillsProfile.DISABLED_ContinueProfile", "MM8EventSkillsProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8ChestBulkProfileWriteFilter = "MM8ChestBulkProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8ChestBulkProfileFilters = {
    mm8ChestBulkProfileWriteFilter, "MM8ChestBulkProfile.DISABLED_ContinueProfile", "MM8ChestBulkProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8TrainingProfileWriteFilter = "MM8TrainingProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8TrainingProfileFilters = {
    mm8TrainingProfileWriteFilter, "MM8TrainingProfile.DISABLED_ContinueProfile", "MM8TrainingProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8ItemContinuationProfileWriteFilter = "MM8ItemContinuationProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8ItemContinuationProfileFilters = {
    mm8ItemContinuationProfileWriteFilter, "MM8ItemContinuationProfile.DISABLED_ContinueProfile", "MM8ItemContinuationProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8WeaponEffectProfileWriteFilter = "MM8WeaponEffectProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8WeaponEffectProfileFilters = {
    mm8WeaponEffectProfileWriteFilter, "MM8WeaponEffectProfile.DISABLED_ContinueProfile", "MM8WeaponEffectProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8AlchemyDamageProfileWriteFilter = "MM8AlchemyDamageProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8AlchemyDamageProfileFilters = {
    mm8AlchemyDamageProfileWriteFilter, "MM8AlchemyDamageProfile.DISABLED_ContinueProfile", "MM8AlchemyDamageProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8PrivateCosmeticsProfileWriteFilter = "MM8PrivateCosmeticsProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8PrivateCosmeticsProfileFilters = {
    mm8PrivateCosmeticsProfileWriteFilter, "MM8PrivateCosmeticsProfile.DISABLED_ContinueProfile",
    "MM8PrivateCosmeticsProfile.DISABLED_VerifyOptionalOffProfile",
};
static constexpr std::string_view mm8TravelSpellProfileWriteFilter = "MM8TravelSpellProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8TravelSpellProfileFilters = {
    mm8TravelSpellProfileWriteFilter, "MM8TravelSpellProfile.DISABLED_ContinueProfile", "MM8TravelSpellProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8TurnTravelBoundaryProfileWriteFilter = "MM8TurnTravelBoundaryProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8WriteFailureTravelProfileWriteFilter = "MM8WriteFailureTravelProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8HeldTownPortalProfileWriteFilter = "MM8HeldTownPortalProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8HeldTownPortalProfileFilters = {
    mm8HeldTownPortalProfileWriteFilter, "MM8HeldTownPortalProfile.DISABLED_ContinueProfile", "MM8HeldTownPortalProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8HourOfPowerProfileWriteFilter = "MM8HourOfPowerProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8HourOfPowerProfileFilters = {
    mm8HourOfPowerProfileWriteFilter, "MM8HourOfPowerProfile.DISABLED_ContinueProfile", "MM8HourOfPowerProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8StorageProfileWriteFilter = "MM8StorageProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 6> mm8StorageProfileFilters = {
    mm8StorageProfileWriteFilter, "MM8StorageProfile.DISABLED_ContinueProfile",
    "MM8StorageProfile.DISABLED_VerifyRetainedProfile", "MM8StorageProfile.DISABLED_VerifyDisabledProfile",
    "MM8StorageProfile.DISABLED_ContinueDisabledProfile", "MM8StorageProfile.DISABLED_VerifyReenabledProfile",
};
static constexpr std::array<std::string_view, 2> mm8ModStateProfileFilters = {
    "MM8ModStateProfile.DISABLED_DamagedStashOrReceiptRefusesQuickLoad", "MM8ModStateProfile.DISABLED_FailedSaveKeepsTheOldSaveAndTheStash",
};
static constexpr std::string_view mm8FortuneStorageProfileWriteFilter = "MM8FortuneStorageProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8FortuneStorageProfileFilters = {
    mm8FortuneStorageProfileWriteFilter, "MM8FortuneStorageProfile.DISABLED_ContinueProfile",
    "MM8FortuneStorageProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8ArtifactCorpseProfileWriteFilter = "MM8ArtifactCorpseProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8ArtifactCorpseProfileReadFilter = "MM8ArtifactCorpseProfile.DISABLED_VerifyProfile";
static constexpr std::string_view mm8FortuneArtifactProfileWriteFilter = "MM8FortuneArtifactProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8FortuneArtifactProfileFilters = {
    mm8FortuneArtifactProfileWriteFilter, "MM8FortuneArtifactProfile.DISABLED_VerifyDisabledProfile",
    "MM8FortuneArtifactProfile.DISABLED_ContinueProfile", "MM8FortuneArtifactProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MinotaurConsumersProfileWriteFilter = "MM8MinotaurConsumersProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8MinotaurConsumersProfileFilters = {
    mm8MinotaurConsumersProfileWriteFilter, "MM8MinotaurConsumersProfile.DISABLED_ContinueProfile",
    "MM8MinotaurConsumersProfile.DISABLED_VerifyRetainedProfile", "MM8MinotaurConsumersProfile.DISABLED_RefuseDisabledProfile",
};
static constexpr std::string_view mm8FortunePaidProfileWriteFilter = "MM8FortunePaidProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8FortunePaidProfileFilters = {
    mm8FortunePaidProfileWriteFilter, "MM8FortunePaidProfile.DISABLED_VerifyDisabledProfile",
    "MM8FortunePaidProfile.DISABLED_ContinueProfile", "MM8FortunePaidProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8FortuneHeapTreeProfileWriteFilter = "MM8FortuneHeapTreeProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8FortuneHeapTreeProfileFilters = {
    mm8FortuneHeapTreeProfileWriteFilter, "MM8FortuneHeapTreeProfile.DISABLED_VerifyDisabledProfile",
    "MM8FortuneHeapTreeProfile.DISABLED_ContinueProfile", "MM8FortuneHeapTreeProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8PartyDeathProfileWriteFilter = "MM8PartyDeathProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8PartyDeathProfileCaptureFilter = "MM8PartyDeathProfile.DISABLED_CaptureRetainedProfile";
static constexpr std::array<std::string_view, 4> mm8PartyDeathProfileFilters = {
    mm8PartyDeathProfileWriteFilter, "MM8PartyDeathProfile.DISABLED_ContinueProfile", "MM8PartyDeathProfile.DISABLED_VerifyRetainedProfile",
    mm8PartyDeathProfileCaptureFilter,
};
static constexpr std::string_view mm8PartyDeathLethalFrameFilter = "MM8PartyDeathProfile.DISABLED_LethalFrameQuicksave";
static constexpr std::string_view mm8MagicGuildProfileWriteFilter = "MM8MagicGuildsProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8MagicGuildProfileCaptureFilter = "MM8MagicGuildsProfile.DISABLED_CaptureRetainedProfile";
static constexpr std::array<std::string_view, 4> mm8MagicGuildProfileFilters = {
    mm8MagicGuildProfileWriteFilter, "MM8MagicGuildsProfile.DISABLED_ContinueProfile", "MM8MagicGuildsProfile.DISABLED_VerifyRetainedProfile",
    mm8MagicGuildProfileCaptureFilter,
};
static constexpr std::string_view mm8BankTempleProfileWriteFilter = "MM8BankTempleProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8BankTempleProfileFilters = {
    mm8BankTempleProfileWriteFilter, "MM8BankTempleProfile.DISABLED_ContinueProfile", "MM8BankTempleProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8ChestProfileWriteFilter = "MM8ChestProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8ChestProfileFilters = {
    mm8ChestProfileWriteFilter, "MM8ChestProfile.DISABLED_ContinueProfile", "MM8ChestProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8FortuneProfileWriteFilter = "MM8FortuneProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 5> mm8FortuneProfileFilters = {
    mm8FortuneProfileWriteFilter, "MM8FortuneProfile.DISABLED_VerifyDisabledProfile", "MM8FortuneProfile.DISABLED_ResaveProfile",
    "MM8FortuneProfile.DISABLED_ContinueProfile", "MM8FortuneProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::array<std::string_view, 4> mm8InventoryOwnershipProfileFilters = {
    "MM8InventoryOwnershipProfile.DISABLED_WriteProfile", "MM8InventoryOwnershipProfile.DISABLED_ContinueProfile",
    "MM8InventoryOwnershipProfile.DISABLED_VerifyRetainedProfile", "MM8InventoryOwnershipProfile.DISABLED_CaptureRetainedProfile",
};
static constexpr std::array<std::string_view, 3> mm8NpcOwnershipProfileFilters = {
    "MM8NpcOwnershipProfile.DISABLED_WriteProfile", "MM8NpcOwnershipProfile.DISABLED_ContinueProfile",
    "MM8NpcOwnershipProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::array<std::string_view, 7> mm8FatalCrashProfileFilters = {
    "MM8FatalCrashProfile.DISABLED_Prepare", "MM8FatalCrashProfile.DISABLED_Abort",
    "MM8FatalCrashProfile.DISABLED_Terminate", "MM8FatalCrashProfile.DISABLED_FatalSignal",
    "MM8FatalCrashProfile.DISABLED_AbortWithoutCrashFix",
    "MM8FatalCrashProfile.DISABLED_Verify", "MM8FatalCrashProfile.DISABLED_Capture",
};
static constexpr std::array<std::string_view, 5> mm8SaveBoundariesFilters = {
    "MM8SaveBoundaries.DISABLED_WriteProfile", "MM8SaveBoundaries.DISABLED_ContinueProfile",
    "MM8SaveBoundaries.DISABLED_VerifyProfile", "MM8SaveBoundaries.DISABLED_WorldFaultQuarantinesToMainMenu",
    "MM8SaveBoundaries.DISABLED_CompletionFaultQuarantinesToMainMenu",
};
static constexpr std::array<std::string_view, 3> mm8UnreadableSavesFilters = {
    "MM8SaveBoundaries.DISABLED_UnreadableSavesRefuseQuickSave", "MM8SaveBoundaries.DISABLED_UnreadableSavesRefuseSaveMenu",
    "MM8SaveBoundaries.DISABLED_UnreadableSavesRefuseLoadMenu",
};
static constexpr std::array<std::string_view, 8> mm8SavePolicyFilters = {
    "MM8SaveBoundaries.DISABLED_QuickSaveWhileWalking", "MM8SaveBoundaries.DISABLED_TurnBasedModeRefusesSaving",
    "MM8SaveBoundaries.DISABLED_ModalScreensIgnoreQuickSave", "MM8SaveBoundaries.DISABLED_TargetedSpellRefusesQuickSave",
    "MM8Arena.DISABLED_LeavingSaysNothingAboutSaving", "MM8SaveBoundaries.DISABLED_CrashAutosaveWritesOnlyItsOwnSlot",
    "MM8SaveQuarantine.DISABLED_LoadMenuRetainsMalformedFilesAndUsesAValidBackup",
    "MM8SaveCompatibility.DISABLED_LoadMenuDistinguishesMissingPortOwners",
};
static constexpr std::string_view mm8WalkingSaveProfileWriteFilter = "MM8WalkingSaveProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8WalkingSaveProfileFilters = {
    mm8WalkingSaveProfileWriteFilter, "MM8WalkingSaveProfile.DISABLED_ContinueProfile", "MM8WalkingSaveProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8CombatSaveProfileWriteFilter = "MM8CombatSaveProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8CombatSaveProfileFilters = {
    mm8CombatSaveProfileWriteFilter, "MM8CombatSaveProfile.DISABLED_ContinueProfile", "MM8CombatSaveProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8SaveStateProfileWriteFilter = "MM8SaveStateProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8SaveStateProfileFilters = {
    mm8SaveStateProfileWriteFilter, "MM8SaveStateProfile.DISABLED_ContinueProfile", "MM8SaveStateProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::array<std::string_view, 3> mm8LongSessionProfileFilters = {
    "MM8LongSessionProfile.DISABLED_StayNights", "MM8LongSessionProfile.DISABLED_ContinueStay", "MM8LongSessionProfile.DISABLED_VerifyStay",
};
static constexpr std::string_view mm8SavePreviewsWriteFilter = "MM8SavePreviews.DISABLED_WriteProfile";
static constexpr std::string_view mm8SavePreviewsCaptureFilter = "MM8SavePreviews.DISABLED_CaptureNativeSavedMenus";
static constexpr std::string_view mm8SavePreviewsPanelFilter = "MM8SavePreviews.DISABLED_PanelRowsHeadersAndScrolling";
static constexpr std::string_view mm8SavePreviewsProportionsFilter = "MM8SavePreviews.DISABLED_ScreenshotKeepsTheViewProportions";
static constexpr std::string_view mm8RememberSlotsFilter = "MM8CodexUiContracts.DISABLED_SelectionsSurviveCancelScrollingAndAlternatingMenus";
static constexpr std::array<std::string_view, 7> mm8SavePreviewsFilters = {
    mm8SavePreviewsWriteFilter, "MM8SavePreviews.DISABLED_ContinueProfile", "MM8SavePreviews.DISABLED_VerifyRetainedProfile",
    mm8SavePreviewsCaptureFilter, mm8SavePreviewsPanelFilter, mm8SavePreviewsProportionsFilter, mm8RememberSlotsFilter,
};
static constexpr std::string_view mm8FortuneOffersProfileWriteFilter = "MM8FortuneOffersProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 4> mm8FortuneOffersProfileFilters = {
    mm8FortuneOffersProfileWriteFilter, "MM8FortuneOffersProfile.DISABLED_VerifyDisabledProfile",
    "MM8FortuneOffersProfile.DISABLED_ContinueProfile", "MM8FortuneOffersProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MapTimersProfileWriteFilter = "MM8MapTimersProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8MapTimersProfileFilters = {
    mm8MapTimersProfileWriteFilter, "MM8MapTimersProfile.DISABLED_ContinueProfile", "MM8MapTimersProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8MapEventsProfileWriteFilter = "MM8MapEventsProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8MapEventsProfileFilters = {
    mm8MapEventsProfileWriteFilter, "MM8MapEventsProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8JourneyProfileWriteFilter = "MM8JourneyProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8JourneyProfileFilters = {
    mm8JourneyProfileWriteFilter, "MM8JourneyProfile.DISABLED_ContinueProfile", "MM8JourneyProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::array<std::string_view, 3> mm8RegionalJourneyProfileFilters = {
    "MM8RegionalJourneyProfile.DISABLED_BeginRegional", "MM8RegionalJourneyProfile.DISABLED_ContinueRegional",
    "MM8RegionalJourneyProfile.DISABLED_VerifyRegional",
};
static constexpr std::array<std::string_view, 5> mm8Campaign250ProfileWriters = {
    "MM8WorldControlProfile.DISABLED_WriteProfile",
    "MM8CampaignProgressionProfile.DISABLED_WriteMasteryInactive",
    "MM8CampaignProgressionProfile.DISABLED_WriteBookInactive",
    "MM8CampaignProgressionProfile.DISABLED_WriteHealedMasterInactive",
    "MM8CampaignProgressionProfile.DISABLED_WriteBankedBookInactive",
};
static constexpr std::array<std::string_view, 51> mm8Campaign250ProfileFilters = {
    "MM8CampaignEarnedProfile.DISABLED_I_VerifyEarnedLessons",
    "MM8CampaignEarnedProfile.DISABLED_A_BlackmailOffer",
    "MM8CampaignEarnedProfile.DISABLED_B_BlackmailHandin",
    "MM8CampaignEarnedProfile.DISABLED_C_BlackmailReward",
    "MM8CampaignEarnedProfile.DISABLED_D_AlvarReport",
    "MM8CampaignEarnedProfile.DISABLED_E_WitnessErrand",
    "MM8CampaignEarnedProfile.DISABLED_F_VerifyWitnessErrand",
    "MM8CampaignEarnedProfile.DISABLED_G_EarnedLessons",
    "MM8CampaignEarnedProfile.DISABLED_H_ElevenNativeOffers",
    "MM8CampaignQuestBreadth.DISABLED_AntidoteReward",
    "MM8CampaignQuestBreadth.DISABLED_AntidoteMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_AntidoteRevisit",
    "MM8CampaignQuestBreadth.DISABLED_IdolReward",
    "MM8CampaignQuestBreadth.DISABLED_IdolMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_IdolRevisit",
    "MM8CampaignQuestBreadth.DISABLED_EclipseReward",
    "MM8CampaignQuestBreadth.DISABLED_EclipseMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_EclipseRevisit",
    "MM8CampaignQuestBreadth.DISABLED_PeltReward",
    "MM8CampaignQuestBreadth.DISABLED_PeltMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_PeltRevisit",
    "MM8CampaignQuestBreadth.DISABLED_NagaHideReward",
    "MM8CampaignQuestBreadth.DISABLED_NagaHideMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_NagaHideRevisit",
    "MM8CampaignQuestBreadth.DISABLED_WaspJellyReward",
    "MM8CampaignQuestBreadth.DISABLED_WaspJellyMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_WaspJellyRevisit",
    "MM8CampaignQuestBreadth.DISABLED_OgreEarReward",
    "MM8CampaignQuestBreadth.DISABLED_OgreEarMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_OgreEarRevisit",
    "MM8CampaignQuestBreadth.DISABLED_WaspStingerReward",
    "MM8CampaignQuestBreadth.DISABLED_WaspStingerMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_WaspStingerRevisit",
    "MM8CampaignQuestBreadth.DISABLED_WolfExterminationReward",
    "MM8CampaignQuestBreadth.DISABLED_WolfExterminationMissingPrerequisite",
    "MM8CampaignQuestBreadth.DISABLED_WolfExterminationRevisit",
    "MM8CampaignQuestBreadth.DISABLED_OgreExterminationReward",
    "MM8CampaignQuestBreadth.DISABLED_OgreExterminationMissingPrerequisite",
    "MM8WorldControlProfile.DISABLED_WriteProfile",
    "MM8WorldControlProfile.DISABLED_ContinueProfile",
    "MM8WorldControlProfile.DISABLED_VerifyRetainedProfile",
    "MM8WorldControlProfile.DISABLED_CombatAndLootProfile",
    "MM8WorldControlProfile.DISABLED_VerifyCombatProfile",
    "MM8CampaignProgressionProfile.DISABLED_WriteMasteryInactive",
    "MM8CampaignProgressionProfile.DISABLED_ReadMasteryInactive",
    "MM8CampaignProgressionProfile.DISABLED_WriteBookInactive",
    "MM8CampaignProgressionProfile.DISABLED_ReadBookInactive",
    "MM8CampaignProgressionProfile.DISABLED_WriteHealedMasterInactive",
    "MM8CampaignProgressionProfile.DISABLED_ReadHealedMasterInactive",
    "MM8CampaignProgressionProfile.DISABLED_WriteBankedBookInactive",
    "MM8CampaignProgressionProfile.DISABLED_ReadBankedBookInactive",
};
static constexpr std::array<std::string_view, 6> mm8SystemsJourneyProfileFilters = {
    "MM8SystemsJourney.DISABLED_A_EarnRemainsObjective",
    "MM8SystemsJourney.DISABLED_B_WitnessRewardAndFullRefusal",
    "MM8SystemsJourney.DISABLED_C_MakeRoomAndRecruitWitness",
    "MM8SystemsJourney.DISABLED_D_CouncilMembershipCapabilityAndReward",
    "MM8SystemsJourney.DISABLED_E_VerifyCouncilAndEnterUnlockedGuild",
    "MM8SystemsJourney.DISABLED_CaptureEarnedCouncil",
};
static constexpr std::array<std::string_view, 19> mm8FreshCampaignProfileFilters = {
    "MM8FreshCampaignProfile.DISABLED_00_FirstBoatToRavenshore",
    "MM8FreshCampaignProfile.DISABLED_01_MinotaurAlliance",
    "MM8FreshCampaignProfile.DISABLED_02_DragonEgg",
    "MM8FreshCampaignProfile.DISABLED_03N_NecromancerAlliance",
    "MM8FreshCampaignProfile.DISABLED_03S_SunOfferAndDyson",
    "MM8FreshCampaignProfile.DISABLED_04S_SunAlliance",
    "MM8FreshCampaignProfile.DISABLED_05D_DragonAlliance",
    "MM8FreshCampaignProfile.DISABLED_05H_HunterAlliance",
    "MM8FreshCampaignProfile.DISABLED_06_CouncilFormed",
    "MM8FreshCampaignProfile.DISABLED_07_PirateKeyToRegna",
    "MM8FreshCampaignProfile.DISABLED_08_RegnanFleetSunk",
    "MM8FreshCampaignProfile.DISABLED_09_CouncilRewardAndHeartsQuest",
    "MM8FreshCampaignProfile.DISABLED_10_FireAndAirHearts",
    "MM8FreshCampaignProfile.DISABLED_11_WaterAndEarthHearts",
    "MM8FreshCampaignProfile.DISABLED_12_ConfluxKeyAndCrystal",
    "MM8FreshCampaignProfile.DISABLED_13_EscatonsRiddles",
    "MM8FreshCampaignProfile.DISABLED_14_FourLords",
    "MM8FreshCampaignProfile.DISABLED_15_Ending",
    "MM8FreshCampaignProfile.DISABLED_16_VerifyEnding",
};
static constexpr std::string_view mm8ImportedLetterProfileWriteFilter = "MM8EarlyQuestProfile.DISABLED_ImportAndDeliverLetter";
static constexpr std::string_view mm8ImportedLetterOfferFilter = "MM8EarlyQuestProfile.DISABLED_ImportAndAcceptLetter";
static constexpr std::array<std::string_view, 10> mm8EarlyQuestProfileFilters = {
    "MM8EarlyQuestProfile.DISABLED_AcceptLetter", "MM8EarlyQuestProfile.DISABLED_DeliverLetter",
    "MM8EarlyQuestProfile.DISABLED_TrainProgress", "MM8EarlyQuestProfile.DISABLED_VerifyProgress",
    "MM8EarlyQuestProfile.DISABLED_WriteRegionalCheckpoint", "MM8EarlyQuestProfile.DISABLED_ResumeRegionalCheckpoint",
    mm8ImportedLetterProfileWriteFilter, "MM8EarlyQuestProfile.DISABLED_ContinueImportedLetterReward",
    mm8ImportedLetterOfferFilter,
    "MM8EarlyQuestProfile.DISABLED_VerifyImportedAssignment",
};

static constexpr std::array<std::string_view, 6> mm8DungeonJourneyProfileFilters = {
    "MM8DungeonJourneyProfile.DISABLED_BeginDungeon", "MM8DungeonJourneyProfile.DISABLED_ContinueDungeon",
    "MM8DungeonJourneyProfile.DISABLED_VerifyDungeon",
    "MM8DungeonJourneyProfile.DISABLED_CaptureRetainedJourney", "MM8DungeonJourneyProfile.DISABLED_InspectRetainedStairs",
    "MM8DungeonJourneyProfile.DISABLED_InspectRetainedReturn",
};
static constexpr std::string_view mm8UseCountProfileWriteFilter = "MM8UseCountProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8UseCountProfileFilters = {
    mm8UseCountProfileWriteFilter, "MM8UseCountProfile.DISABLED_ContinueProfile", "MM8UseCountProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8UseCountGateProfileWriteFilter = "MM8UseCountGateProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8UseCountGateProfileFilters = {
    mm8UseCountGateProfileWriteFilter, "MM8UseCountGateProfile.DISABLED_ContinueProfile", "MM8UseCountGateProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8RecruitOfferProfileWriteFilter = "MM8RecruitOfferProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8RecruitOfferProfileFilters = {
    mm8RecruitOfferProfileWriteFilter, "MM8RecruitOfferProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8BookshelfProfileWriteFilter = "MM8BookshelfProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 3> mm8BookshelfProfileFilters = {
    mm8BookshelfProfileWriteFilter, "MM8BookshelfProfile.DISABLED_ContinueProfile", "MM8BookshelfProfile.DISABLED_VerifyRetainedProfile",
};
static constexpr std::string_view mm8EnvironmentProfileWriteFilter = "MM8EnvironmentEventsProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8EnvironmentProfileCaptureFilter = "MM8EnvironmentEventsProfile.DISABLED_CaptureRetainedProfile";
static constexpr std::array<std::string_view, 4> mm8EnvironmentProfileFilters = {
    mm8EnvironmentProfileWriteFilter, "MM8EnvironmentEventsProfile.DISABLED_ContinueProfile", "MM8EnvironmentEventsProfile.DISABLED_VerifyRetainedProfile",
    mm8EnvironmentProfileCaptureFilter,
};
static constexpr std::string_view mm8EnvironmentObjectsProfileWriteFilter = "MM8EnvironmentObjectsProfile.DISABLED_WriteProfile";
static constexpr std::array<std::string_view, 2> mm8EnvironmentObjectsProfileFilters = {
    mm8EnvironmentObjectsProfileWriteFilter, "MM8EnvironmentObjectsProfile.DISABLED_VerifyProfile",
};
static constexpr std::string_view mm8PetProfileWriteFilter = "MM8PetProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8PetProfileReadFilter = "MM8PetProfile.DISABLED_LoadProfile";
static constexpr std::string_view mm8BountyProfileWriteFilter = "MM8BountyProfile.DISABLED_WriteProfile";
static constexpr std::string_view mm8BountyProfileReadFilter = "MM8BountyProfile.DISABLED_ReloadProfile";
static constexpr std::string_view mm8BountyAutosaveReadFilter = "MM8BountyProfile.DISABLED_VerifyPendingAutosave";
static constexpr std::string_view mm8BountyProfileVerifyFilter = "MM8BountyProfile.DISABLED_VerifyRetainedProfile";

static bool matchesMm8ProfileText(const std::filesystem::path &path, std::string_view expected) {
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)) ||
        std::filesystem::file_size(path) != expected.size())
        return false;
    std::ifstream input(path, std::ios::binary);
    std::array<char, 64> bytes = {};
    if (expected.size() > bytes.size())
        return false;
    input.read(bytes.data(), expected.size());
    return input.gcount() == static_cast<std::streamsize>(expected.size()) &&
        std::string_view(bytes.data(), expected.size()) == expected && input.peek() == std::char_traits<char>::eof();
}

static bool isMm8ProfileLog(std::string_view name) {
    constexpr std::string_view prefix = "enroth-continuum-mm8_";
    if (name == "enroth-continuum-mm8.log")
        return true;
    if (!name.starts_with(prefix) || !name.ends_with(".log"))
        return false;
    const auto stamp = name.substr(prefix.size(), name.size() - prefix.size() - 4);
    if (stamp.size() != 19)
        return false;
    for (size_t index = 0; index < stamp.size(); ++index) {
        const bool separator = index == 4 || index == 7 || index == 10 || index == 13 || index == 16;
        if (separator ? stamp[index] != '_' : stamp[index] < '0' || stamp[index] > '9')
            return false;
    }
    return true;
}

static void validateMm8CustomProfileManifest(const std::filesystem::path &root) {
    namespace fs = std::filesystem;
    fs::path directory = root;
    constexpr std::array<std::string_view, 3> components = {"mods", "mm8", "recruits.json"};
    for (size_t index = 0; index < components.size(); ++index) {
        const auto expected = components[index];
        if (index > 0) // The outer guard validates all profile-root entries.
            for (const auto &entry : fs::directory_iterator(directory))
                if (entry.path().filename().string() != expected)
                    throw Exception("MM8 custom session gate contains an unexpected manifest-tree entry.");
        const fs::path child = directory / expected;
        const auto status = fs::symlink_status(child);
        if (index + 1 < components.size()) {
            if (!fs::is_directory(status))
                throw Exception("MM8 custom session gate manifest path needs ordinary directories.");
        } else {
            if (!fs::is_regular_file(status))
                throw Exception("MM8 custom session gate manifest is not an ordinary file.");
            const auto bytes = fs::file_size(child);
            if (bytes == 0 || bytes > 1024 * 1024)
                throw Exception("MM8 custom session gate manifest must contain 1..1048576 bytes.");
        }
        directory = child;
    }
}

static void validateMm8ClassPackProfileManifest(const std::filesystem::path &root) {
    namespace fs = std::filesystem;
    const fs::path mods = root / "mods";
    const fs::path definitions = mods / "mm8";
    if (!fs::is_directory(fs::symlink_status(mods)) || !fs::is_directory(fs::symlink_status(definitions)))
        throw Exception("MM8 class-pack gate manifest path needs ordinary directories.");
    for (const auto &entry : fs::directory_iterator(mods))
        if (entry.path().filename().string() != "mm8")
            throw Exception("MM8 class-pack gate contains an unexpected manifest-tree entry.");
    bool recruitsFound = false;
    for (const auto &entry : fs::directory_iterator(definitions)) {
        const auto name = entry.path().filename().string();
        if (name != "recruits.json" && name != "classes.json" && name != "promotions.json")
            throw Exception("MM8 class-pack gate contains an unexpected manifest-tree entry.");
        if (!fs::is_regular_file(entry.symlink_status()))
            throw Exception("MM8 class-pack gate manifest is not an ordinary file.");
        const auto bytes = fs::file_size(entry.path());
        if (bytes == 0 || bytes > 1024 * 1024)
            throw Exception("MM8 class-pack gate manifest must contain 1..1048576 bytes.");
        recruitsFound |= name == "recruits.json";
    }
    if (!recruitsFound)
        throw Exception("MM8 class-pack gate requires its recruits manifest.");
}

static void validateMm8AppearanceProfileManifest(const std::filesystem::path &root) {
    namespace fs = std::filesystem;
    const fs::path mods = root / "mods";
    const fs::path definitions = mods / "mm8";
    if (!fs::is_directory(fs::symlink_status(mods)) || !fs::is_directory(fs::symlink_status(definitions)))
        throw Exception("MM8 appearance gate needs ordinary manifest directories");
    for (const auto &entry : fs::directory_iterator(mods))
        if (entry.path().filename() != "mm8")
            throw Exception("MM8 appearance gate has an unexpected mod directory");
    bool manifest = false, images = false;
    for (const auto &entry : fs::directory_iterator(definitions)) {
        const auto name = entry.path().filename().string();
        if (name == "appearances.json") {
            if (!fs::is_regular_file(entry.symlink_status()) || fs::file_size(entry.path()) == 0 || fs::file_size(entry.path()) > 1024 * 1024)
                throw Exception("MM8 appearance gate needs a bounded ordinary manifest");
            manifest = true;
        } else if (name == "appearances" && fs::is_directory(entry.symlink_status())) {
            size_t bytes = 0, count = 0;
            for (const auto &image : fs::directory_iterator(entry.path())) {
                const auto path = image.path();
                if (!fs::is_regular_file(image.symlink_status()) || path.extension() != ".png" ||
                    fs::file_size(path) == 0 || fs::file_size(path) > 4 * 1024 * 1024)
                    throw Exception("MM8 appearance gate needs ordinary bounded PNG inputs");
                bytes += fs::file_size(path);
                if (++count > 4096 || bytes > 64 * 1024 * 1024)
                    throw Exception("MM8 appearance gate exceeds its file budget");
            }
            images = true;
        } else {
            throw Exception("MM8 appearance gate has an unexpected manifest-tree entry");
        }
    }
    if (!manifest || !images)
        throw Exception("MM8 appearance gate requires its complete appearance pack");
}

static std::filesystem::path validateMm8DisposableProfile(const std::filesystem::path &supplied, bool writer, bool custom,
    bool classPack, bool retainedCertificate, bool appearancePack, bool missingAppearance, bool saveBoundaries,
    bool allQuickSaves, bool fatalCrash, bool campaign = false) {
    namespace fs = std::filesystem;
    constexpr std::string_view prefix = "mm8-session-profile-";
    if (!supplied.is_absolute() || !fs::is_directory(fs::symlink_status(supplied)))
        throw Exception("MM8 session gate requires an ordinary absolute profile directory.");
    const fs::path root = fs::canonical(supplied);
    const auto filename = root.filename().string();
    if (root != supplied || root.parent_path() != fs::canonical(fs::temp_directory_path()) ||
        !filename.starts_with(prefix) || filename.size() == prefix.size() ||
        (fs::status(root).permissions() & (fs::perms::group_all | fs::perms::others_all)) != fs::perms::none)
        throw Exception("MM8 session gate requires a canonical owner-only mm8-session-profile-* system-temp directory.");
    if (!matchesMm8ProfileText(root / mm8DisposableMarker, "disposable-mm8-session-profile-v1\n"))
        throw Exception("MM8 session gate has no exact disposable profile marker.");
    bool primaryFound = false;
    bool customManifestFound = false;
    for (const auto &entry : fs::directory_iterator(root)) {
        const auto name = entry.path().filename().string();
        const auto status = entry.symlink_status();
        if (name == mm8DisposableMarker)
            continue; // Its exact regular-file contents were checked above.
        if (name == mm8NativeProfileMarker) {
            if (!matchesMm8ProfileText(entry.path(), "Enroth Continuum MM8 profile v1\n"))
                throw Exception("MM8 session gate has an incompatible native profile marker.");
        } else if ((custom || campaign) && name == "mods") {
            if (appearancePack)
                validateMm8AppearanceProfileManifest(root);
            else if (classPack)
                validateMm8ClassPackProfileManifest(root);
            else
                validateMm8CustomProfileManifest(root);
            customManifestFound = true;
        } else if (name == "enroth-continuum-mm8.ini") {
            if (!fs::is_regular_file(status))
                throw Exception("MM8 session gate config is not an ordinary file.");
        } else if (retainedCertificate && name == "MM8_Win.Pcx") {
            if (!fs::is_regular_file(status) || fs::file_size(entry.path()) == 0 || fs::file_size(entry.path()) > 4 * 1024 * 1024)
                throw Exception("MM8 session gate certificate is not an ordinary bounded file.");
        } else if (name == "logs") {
            if (!fs::is_directory(status))
                throw Exception("MM8 session gate logs are not an ordinary directory.");
            for (const auto &log : fs::directory_iterator(entry.path()))
                if (!fs::is_regular_file(log.symlink_status()) || !isMm8ProfileLog(log.path().filename().string()))
                    throw Exception("MM8 session gate contains a foreign or nonregular log.");
        } else if (name == "saves") {
            if (!fs::is_directory(status))
                throw Exception("MM8 session gate saves are not an ordinary directory.");
            for (const auto &save : fs::directory_iterator(entry.path())) {
                const auto slot = save.path().filename().string();
                bool allowed = false;
                for (std::string_view known : {"save000.mm8", "autosave.mm8", "quicksave0.mm8", "quicksave1.mm8"})
                    allowed |= slot == known || slot == std::string(known) + ".bak";
                if (fatalCrash)
                    allowed |= slot == "crashsave.mm8" || slot == "crashsave.mm8.bak";
                if (saveBoundaries) {
                    for (std::string_view known : {"save001.mm8", "save002.mm8"})
                        allowed |= slot == known || slot == std::string(known) + ".bak";
                }
                if (saveBoundaries || allQuickSaves) {
                    for (std::string_view known : {"quicksave2.mm8", "quicksave3.mm8", "quicksave4.mm8"})
                        allowed |= slot == known || slot == std::string(known) + ".bak";
                }
                if (writer || !allowed || !fs::is_regular_file(save.symlink_status()))
                    throw Exception("MM8 session gate contains a foreign, unexpected or nonempty writer save.");
                primaryFound |= slot == "save000.mm8";
            }
        } else {
            throw Exception("MM8 session gate profile contains an unexpected entry.");
        }
    }
    if (custom && !customManifestFound && !missingAppearance)
        throw Exception("MM8 custom session gate requires its exact mods/mm8/recruits.json manifest.");
    if (!writer && !primaryFound)
        throw Exception("MM8 session reload gate requires a regular primary save000.mm8.");
    return root;
}

namespace {
bool isTitleOnlyFilter(std::string_view filter, std::string_view titlePrefix) {
    std::string_view positive = filter.substr(0, filter.find('-'));
    if (positive.empty())
        return false;

    for (std::string_view pattern : split(positive).by(':'))
        if (!pattern.starts_with(titlePrefix))
            return false;
    return true;
}

/**
 * @param title                         Title the tests run for.
 * @param filter                        The `--gtest_filter` value.
 * @return                              Whether `filter` names exactly one of `title`'s offscreen capture tests.
 */
bool isOffscreenCaptureFilter(GameTitle title, std::string_view filter) {
    if (title == GameTitle::MM6)
        return filter == "MM6OffscreenFrame.DISABLED_HorseshoeSkillPointCapture" ||
               filter == "MM6CreationStatBonuses.DISABLED_OffscreenCapture" ||
               filter == "MM6KeyBindings.DISABLED_OffscreenCapture" ||
               filter == "MM6MinotaurEquipment.DISABLED_HiddenGlItemAndPortraitCatalogue" ||
               filter == "MM6HdRendering.DISABLED_RealGpuOddWidthStorageAndReload" ||
               filter == "MM6HdRendering.DISABLED_RealGpuWorldTextureState" ||
               filter == "MM6HdRendering.DISABLED_RealGpuTerrainEdgeBloodsplat" ||
               filter == "MM6HdRendering.DISABLED_RealGpuEveryOutdoorMapModelFacesSampleTheirBitmaps" ||
               filter == "MM6HdRendering.DISABLED_RealGpuRetexturedOutdoorFacesSampleTheirBitmaps" ||
               filter == "MM6OffscreenFrame.DISABLED_FirstOutdoorCapture" || filter == "MM6OffscreenFrame.DISABLED_MapCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_PartyCreationCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_CharacterScreenCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_TwoHandedGripCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_MissileCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_ScreensCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_NpcDialogueCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_SpellbookCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_SpellbookSchoolsCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_HousesCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_QuestionCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_TurnBasedCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_MessageScrollCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_EnemyArtworkComparison" ||
               filter == "MM6Arena.DISABLED_OffscreenCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_MenusCapture" ||
               filter == "MM6OffscreenFrame.DISABLED_PopulatedSaveLoadCapture" ||
               filter == "MM6LoadingAnimation.DISABLED_HiddenGlNativeProgressFrames";
    if (title == GameTitle::MM8)
        return std::ranges::contains(mm8BeaconImagesProfileFilters, filter) ||
               filter == "MM8CodexFloor.DISABLED_CaptureNativeLightingAndMap" ||
               filter == "MM8CodexFloor.DISABLED_CaptureLiquidPartyFloor" ||
               filter == "MM8Hazards.DISABLED_CaptureIronsandLavaBurns" ||
               filter == "MM8Underwater.DISABLED_CapturePlaneOfWater" ||
               filter == "MM8WorldSweep.DISABLED_CaptureNecromancersGuildUntexturedFaces" ||
               filter == "MM8WorldSweep.DISABLED_CaptureNecromancersGuildDormitoryFurniture" ||
               filter == "MM8ObjectInteraction.DISABLED_CaptureWallHidesTheExitDoor" ||
               filter == "MM8PartyPanel.DISABLED_CaptureConditionFaces" ||
               filter == "MM8InputSurfaces.DISABLED_CaptureHoverQuotesAndPopups" ||
               filter == "MM8Round52UI.DISABLED_ScreenMatrixCapture" ||
               filter == "MM8FrameComposition.DISABLED_CaptureHud" ||
               filter == "MM8FrameComposition.DISABLED_CaptureCharacterScreens" ||
               filter == "MM8FrameComposition.DISABLED_CaptureHouseDialogue" ||
               filter == "MM8FrameComposition.DISABLED_CaptureShop" ||
               filter == "MM8FrameComposition.DISABLED_CaptureSpellbook" ||
               filter == "MM8FrameComposition.DISABLED_CaptureMap" ||
               filter == "MM8FrameComposition.DISABLED_CaptureQuestBook" ||
               filter == "MM8FrameComposition.DISABLED_CaptureSaveLoad" ||
               filter == "MM8FrameComposition.DISABLED_CapturePlaytestLayouts" ||
               filter == "MM8FrameComposition.DISABLED_CaptureGameMenuConfirmations" ||
               filter == "MM8OpusGroupNews.DISABLED_CaptureStreetNews" ||
               filter == "MM8EnvironmentEvents.DISABLED_CaptureFireResistancePedestal" ||
               filter == "MM8InventoryOwnershipProfile.DISABLED_CaptureRetainedProfile" ||
               filter == "MM8InventoryOwnership.DISABLED_CaptureExtraRecordInventory" ||
               filter == "MM8SpecialOpcodeConsumers.DISABLED_CaptureTempleEventHost" ||
               filter == "MM8NpcNamespace.DISABLED_CaptureNativeStreetAdmission" ||
               filter == "MM8SystemsJourney.DISABLED_CaptureEarnedCouncil" ||
               filter == "MM8SystemsCombat.DISABLED_CaptureWeaponImpact" ||
               filter == "MM8SystemsCombat.DISABLED_CaptureNativeDragonPrimaryAttack" ||
               filter == "MM8EquipmentSelection.DISABLED_CaptureNativeMinotaurBodyRestriction" ||
               filter == "MM8NativeRelicState.DISABLED_CaptureNativeAdverseAttributePanel" ||
               filter == "MM8SystemsSkills.DISABLED_CaptureMaxRankPanel" ||
               filter == "MM8NativeClassDomains.DISABLED_CaptureNativeGrowthAfterRest" ||
               filter == "MM8NativeClassJourneys.DISABLED_CaptureNativeVitalsAfterDefeat" ||
               filter == "MM8NativeClassConsistency.DISABLED_CaptureNativeClassHelp" ||
               filter == "MM8MasteryTeachers.DISABLED_CaptureNativeTeacherOffer" ||
               filter == "MM8FinalQuest.DISABLED_NativeNpcCapture" ||
               filter == "MM8ItemTint.DISABLED_RepairTintCapture" ||
               filter == "MM8QuestRepairs.DISABLED_NativeQuestCapture" ||
               filter == "MM8MissileData.DISABLED_NativeWorldCapture" ||
               filter == "MM8ReadyActions.DISABLED_RecoveringPortraitCapture" ||
               filter == "MM8MonsterProjectiles.DISABLED_ProjectileCapture" ||
               filter == "MM8BuffDuration.DISABLED_PortraitBuffCapture" ||
               filter == "MM8GFPresentation.DISABLED_StatsConditionCapture" ||
               filter == "MM8Perception.DISABLED_NativeFallingFloorCapture" ||
               filter == "MM8GFPresentation.DISABLED_IdentifyMonsterCapture" ||
               filter == "MM8Arena.DISABLED_WallTorchCapture" ||
               filter == "MM8ModStatus.DISABLED_Capture" ||
               filter == "MM8PrivateCosmetics.DISABLED_PortraitCapture" ||
               filter == "MM8Dragoon.DISABLED_CreationAndEquipmentCapture" ||
               filter == "MM8Storage.DISABLED_StorageScreenCapture" ||
               filter == "MM8MapNotes.DISABLED_MapNoteEditorCapture" ||
               filter == "MM8FortunesTurn.NativeOreSmithTopicsReachAllSixProvidersAndEveryNativeTier" ||
               filter == "MM8Horseshoe.DISABLED_CaptureChoice" ||
               filter == "MM8CreationStatBonuses.DISABLED_OffscreenCapture" ||
               filter == "MM8InterfaceCapture.DISABLED_RemainingSurfaceMatrix" ||
               filter == "MM8DialogueLayout.DISABLED_NativeStreetAndServiceCaptureMatrix" ||
               filter == "MM8Arcomage.NativeCardsPlayDiscardOpponentTurnAndOrdinaryResign" ||
               filter == "MM8FortuneChests.SessionModsShowsEffectiveTitleOwnedSwitchesAndReturnsToMenu" ||
               filter == "MM8FortuneChests.RerollKeepsAuthoredItemsAndTakeClosesEligibility" ||
               filter == "MM8FortunesTurn.NativeBountyPopupKeepsThePeriodAndRejectsKilledOrClaimedTargets" ||
               filter == "MM8FortunesTurn.SuccessfulNativeWeaponEnchantRerollsUseTheNativePoolAndSpendCastManaAndRecoveryOnce" ||
               filter == "MM8FortunesTurn.DISABLED_CapturePendingOffersAndBothHudSwitches" ||
               filter == mm8FatalCrashProfileFilters.back() || filter == mm8SavePreviewsCaptureFilter || filter == mm8SavePreviewsProportionsFilter ||
               filter == "MM8OffscreenFrame.DISABLED_MenusCapture" || filter == mm8IntroCaptureFilter ||
               filter == "MM8KeyBindings.DISABLED_OffscreenCapture" ||
               filter == "MM8Currency.DISABLED_OffscreenCapture" ||
               filter == "MM8Bounties.DISABLED_AuthoredBountyCapture" ||
               filter == "MM8Bounties.DISABLED_AttackHuntCapture" ||
               filter == "MM8Bounties.DISABLED_MonthRolloverCapture" ||
               filter == "MM8NativeHunt.DISABLED_DeliveryPartyCapture" ||
               filter == "MM8Temple.DISABLED_SelectedHealingCapture" ||
               filter == "MM8Training.DISABLED_TrainingCapture" ||
               filter == "MM8Shops.DISABLED_ArtifactServiceCapture" ||
               filter == "MM8ChestTransactions.DISABLED_CaptureNativeChest" ||
               filter == "MM8TurnHireCommonInput.DISABLED_CaptureTurnModeStreetJoin" ||
               filter == "MM8MonsterImpacts.DISABLED_CaptureDragonBreathKill" ||
               filter == "MM8MonsterImpacts.DISABLED_CaptureFireBoltControl" ||
               filter == "MM8DungeonTravel.DISABLED_CaptureOgreFortArrival" ||
               filter == "MM8JourneyProfile.DISABLED_CaptureRecruitedInventory" ||
               filter == "MM8JourneyProfile.DISABLED_CaptureOpeningChest" ||
               filter == "MM8RegionalJourneyProfile.DISABLED_CaptureRegionalServices" ||
               filter == "MM8DungeonJourneyProfile.DISABLED_CaptureRetainedJourney" ||
               filter == mm8PartyDeathProfileCaptureFilter ||
               filter == mm8MagicGuildProfileCaptureFilter ||
               filter == mm8EnvironmentProfileCaptureFilter ||
               filter == "MM8EnvironmentEvents.DISABLED_CaptureNativeFullBarrel" ||
               filter == "MM8Taverns.DISABLED_NativeRoomClockCapture" ||
               filter == "MM8Taverns.DISABLED_FoodPurchaseCapture" ||
               filter == "MM8Transport.DISABLED_PaidDepartureCapture" ||
               filter == "MM8BorderTravel.DISABLED_BorderOfferAndArrivalCapture" ||
               filter == "MM8DungeonTravel.DISABLED_EntranceAndReturnCapture" ||
               filter == "MM8Automap.DISABLED_CaptureTempleMap" ||
               filter == "MM8Rest.DISABLED_OrdinaryRestCapture" ||
               filter == "MM8Rest.DISABLED_EncounterCapture" ||
               filter == "MM8Rest.DISABLED_TerrainFoodCapture" ||
               filter == "MM8NativeQuestions.DISABLED_NativePromptTypedRowAndReplyCapture" ||
               filter == "MM8Cannons.DISABLED_ActualNativeCannonInFlightCapture" ||
               filter == "MM8ScopedPromotions.DISABLED_AuthoredPromotionReplyAndRegisteredSheetCapture" ||
               filter == "MM8CustomRecruits.DISABLED_ConfiguredClassPreviewCapture" ||
               filter == mm8CustomProfileCaptureFilter ||
               filter == "MM8NativePromotions.DISABLED_NativeLichPromotionCapture" ||
               filter == "MM8ClericPromotions.DISABLED_ClericPromotionCapture" ||
               filter == "MM8TrollPromotions.DISABLED_TrollPromotionCapture" ||
               filter == "MM8MinotaurPromotions.DISABLED_MinotaurPromotionCapture" ||
               filter == "MM8VampirePromotions.DISABLED_VampirePromotionCapture" ||
               filter == "MM8RegisteredCreation.DISABLED_StartingFormAndSkillPageCapture" ||
               filter == "MM8RegisteredCreation.DISABLED_CreationHelpCapture" ||
               filter == "MM8CreationLayout.DISABLED_NativeSkillLayoutCapture" ||
               filter == "MM8CreationScaling.DISABLED_PresentedWindowCapture" ||
               filter == "MM8CharacterTabs.DISABLED_HelpLayeringCapture" ||
               filter == "MM8Inn.DISABLED_RetainedInspectionCapture" ||
               filter == "MM8KnightRelocations.DISABLED_SubstituteReplyAndSheetCapture" ||
               filter == "MM8LichPromotions.DISABLED_PromotionReplyAndSheetCapture" ||
               filter == "MM8DarkElfPromotions.DISABLED_RescueReplyAndSheetCapture" ||
               filter == "MM8DragonPromotions.DISABLED_DragonPromotionCapture" ||
               filter == "MM8DragonPromotions.DISABLED_VictoryCertificateCapture" ||
               filter == "MM8Paperdoll.DISABLED_OffscreenCapture" ||
               filter == "MM8BooksAndNotes.DISABLED_CaptureNativeBooks" ||
               filter == "MM8BooksAndNotes.DISABLED_CaptureFramedWorldMap" ||
               filter == "MM8CodexBooks.DISABLED_CaptureAnimatedBookTabs" ||
               filter == "MM8BooksAndNotes.HistoryBookFormatsAnExplicitUnknownNumericFixture" ||
               filter == "MM8ActorAI.TwoLearnedEnslavesBefriendBothNativeAggressors" ||
               filter == "MM8MagicGuilds.DISABLED_NativeGuildTooltipCapture" ||
               filter == "MM8Paperdoll.DISABLED_AppearanceContractCapture" ||
               filter == "MM8Paperdoll.DISABLED_RegisteredAppearanceCapture" ||
               filter == "MM8Paperdoll.DISABLED_RegisteredEquipmentCapture" ||
               filter == "MM8Paperdoll.DISABLED_RegisteredCreationAndInnCapture" ||
               filter == mm8AppearanceProfileCaptureFilter ||
               filter == "MM8Paperdoll.DISABLED_InventorySpellCapture" ||
               filter == "MM8TravelSpells.DISABLED_CaptureNativeTravel" ||
               filter == "MM8Spellbook.DISABLED_CaptureNativeSpellbook" ||
               filter == "MM8Paperdoll.DISABLED_AllBodiesAndArmPosesAudit" ||
               filter == "MM8PaperdollNative.DISABLED_PresentedPaperdollCapture" ||
               filter == "MM8RegisteredCreation.DISABLED_AllCreationBodiesAudit" ||
               filter == "MM8OffscreenFrame.DISABLED_FirstOutdoorCapture" || filter == "MM8OffscreenFrame.DISABLED_MapCapture" ||
               filter == "MM8OffscreenFrame.DISABLED_InnCapture" ||
               filter == "MM8OffscreenFrame.DISABLED_InnRosterRowsCapture" || filter == "MM8OffscreenFrame.DISABLED_QuickReferenceCapture" ||
               filter == "MM8Rendering.DISABLED_RealGpuIndexedAndWorldTextureState" ||
               filter == "MM8Arcomage.ProgressUsesNativeElevenVenuesAndBarkeepAndJournalInputs";
    return filter == "MM7OffscreenFrame.DISABLED_HorseshoeSkillPointCapture" ||
           filter == "MM7CreationStatBonuses.DISABLED_OffscreenCapture" ||
           filter == "MM7KeyBindings.DISABLED_OffscreenCapture" ||
           filter == "MM7MinotaurEquipmentAudit.DISABLED_HiddenGlItemAndPortraitCatalogue" ||
           filter == "MM7OffscreenFrame.DISABLED_FirstOutdoorCapture" || filter == "MM7OffscreenFrame.DISABLED_MapCapture" ||
           filter == "MM7Rendering.DISABLED_RealGpuIndexedAndWorldTextureState" ||
           filter == "MM7InterfaceCapture.DISABLED_CharacterScreens" ||
           filter == "MM7InterfaceCapture.DISABLED_BooksAndSpellbook" ||
           filter == "MM7TempleOfMoon.WalkingAcrossTimedTrapRemainsMobile" ||
           filter == "MM7TempleOfMoon.JumpingAcrossTimedTrapLandsAndRemainsMobile" ||
           filter == "MM7FrontendCapture.DISABLED_MenusCapture" ||
           filter == "MM7ArcomageProgress.NativeQuestAndBarkeepListTrackWinsAcrossReload";
}

/**
 * Admission rule for one disabled MM7 test that runs against a marked disposable profile.
 *
 * @param filter                        Exact `--gtest_filter` that selects the test.
 * @param writer                        Whether the test starts from a profile that holds nothing but the gate marker.
 * @param preserveSave                  Whether the test controller keeps the profile's saves when it resets the
 *                                      profile before the test.
 * @param chapter                       Campaign chain chapter. A chapter after C0 requires the previous chapter's
 *                                      slot and refuses its own and later slots. -1 is a legacy writer or reader
 *                                      pair that only knows `save000.mm7`.
 */
struct Mm7ProfileGate {
    std::string_view filter;
    bool writer;
    bool preserveSave;
    int chapter;
};

constexpr std::array<Mm7ProfileGate, 71> mm7ProfileGates = {{
    {"MM7DisposableSave.DISABLED_WriteFreshProfile", true, false, -1},
    {"MM7DisposableSave.DISABLED_ReloadFreshProcess", false, true, -1},
    {"MM7DisposableSave.DISABLED_WriteUnreadableAutosave", true, false, -1},
    {"MM7DisposableSave.DISABLED_AutosaveOverUnreadableFile", false, true, -1},
    {"MM7OwnedSaveProbe.DISABLED_LoadCopiedPrimary", false, true, -1},
    {"MM7OwnedSaveProbe.DISABLED_LoadCopiedBackup", false, true, -1},
    {"MM7CastleRebuild.DISABLED_WriteFreshCheckpoint", true, false, -1},
    {"MM7CastleRebuild.DISABLED_ReloadFreshCheckpoint", false, true, -1},
    {"MM7LightWalls.DISABLED_WriteFreshCheckpoint", true, false, -1},
    {"MM7LightWalls.DISABLED_ReloadFreshCheckpoint", false, true, -1},
    {"MM7OverthrusterRoute.DISABLED_WriteFreshCheckpoint", true, false, -1},
    {"MM7OverthrusterRoute.DISABLED_ReloadFreshCheckpoint", false, true, -1},
    {"MM7LightSeam.DISABLED_WriteFreshCheckpoint", true, false, -1},
    {"MM7LightSeam.DISABLED_ReloadFreshCheckpoint", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteSeasonsStole", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadSeasonsStole", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteKerridLetter", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadKerridLetter", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteParsonsQuill", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadParsonsQuill", false, true, -1},
    {"MM7RogueCheckpoint.DISABLED_WriteMarkhamVase", true, false, -1},
    {"MM7RogueCheckpoint.DISABLED_ReloadMarkhamVaseAndPromote", false, true, -1},
    {"MM7PriestCheckpoint.DISABLED_WriteEvenmornMap", true, false, -1},
    {"MM7PriestCheckpoint.DISABLED_ReloadEvenmornMapAndPromote", false, true, -1},
    {"MM7PriestCheckpoint.DISABLED_WriteMoonAltar", true, false, -1},
    {"MM7PriestCheckpoint.DISABLED_ReloadMoonAltarAndPromote", false, true, -1},
    {"MM7PriestCheckpoint.DISABLED_WriteSunAltar", true, false, -1},
    {"MM7PriestCheckpoint.DISABLED_ReloadSunAltarAndPromote", false, true, -1},
    {"MM7LichCheckpoint.DISABLED_WritePhysicalJars", true, false, -1},
    {"MM7LichCheckpoint.DISABLED_ReloadPhysicalJarsAndPromote", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteMissingContestants", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadMissingContestants", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteThreePaintings", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadThreePaintings", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteThreeStatuettes", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadThreeStatuettes", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteArcomageChampion", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadArcomageChampion", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteArchitectRing", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadArchitectRingAndTransfer", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteObeliskPuzzle", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadObeliskPuzzle", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteStoneCityTroglodytes", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadStoneCityTroglodytes", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteHaldarsRemains", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadHaldarsRemains", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteDarronsDeck", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadDarronsDeck", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteLanternOfLight", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadLanternOfLight", false, true, -1},
    {"MM7SideQuestCheckpoint.DISABLED_WriteDavriksSignetRing", true, false, -1},
    {"MM7SideQuestCheckpoint.DISABLED_ReloadDavriksSignetRing", false, true, -1},
    {"MM7GriffinCheckpoint.DISABLED_WritePreReport", true, false, -1},
    {"MM7GriffinCheckpoint.DISABLED_ReloadPreReport", false, true, -1},
    {"MM7WarCheckpoint.DISABLED_WriteNeutralDarkArbiter", true, false, -1},
    {"MM7WarCheckpoint.DISABLED_ReloadNeutralDarkArbiter", false, true, -1},
    {"MM7MalwickCheckpoint.DISABLED_WriteSuccess", true, false, -1},
    {"MM7MalwickCheckpoint.DISABLED_ReloadSuccess", false, true, -1},
    {"MM7MalwickCheckpoint.DISABLED_WriteInvasion", true, false, -1},
    {"MM7MalwickCheckpoint.DISABLED_ReloadInvasion", false, true, -1},
    {"MM7MalwickCheckpoint.DISABLED_WritePreTrigger", true, false, -1},
    {"MM7MalwickCheckpoint.DISABLED_ReloadPreTriggerAndDeliverLetter", false, true, -1},
    {"MM7CampaignChain.DISABLED_Chapter0", true, false, 0},
    {"MM7CampaignChain.DISABLED_Chapter1", false, true, 1},
    {"MM7CampaignChain.DISABLED_Chapter2", false, true, 2},
    {"MM7CampaignChain.DISABLED_Chapter3", false, true, 3},
    {"MM7CampaignChain.DISABLED_Chapter4", false, true, 4},
    {"MM7CampaignChain.DISABLED_Chapter5", false, true, 5},
    {"MM7CampaignChain.DISABLED_Chapter6", false, true, 6},
    {"MM7CampaignChain.DISABLED_Chapter7", false, true, 7},
    {"MM7MalwickCampaign.DISABLED_LightChapter3", false, true, 4},
}};

/**
 * Where a title's save gate keeps its disposable profile, and what the profile may hold besides saves.
 */
struct DisposableProfileLayout {
    std::string_view gate; // Gate name for errors.
    std::string_view prefix; // Directory name prefix under the system temp root.
    std::string_view marker; // Marker file in the profile root.
    std::string_view markerText; // First line of the marker file.
    std::string_view ini; // Config file the game writes into the profile root, empty when it writes none.
    std::string_view extension; // Save file extension.
};

constexpr DisposableProfileLayout mm7ProfileLayout = {
    "MM7 save gate", "mm7-save-gate-", ".ec-mm7-disposable-save-gate", "EnrothContinuum-MM7-save-gate-v1", "enroth-continuum-mm7.ini", "mm7"
};

constexpr DisposableProfileLayout mm7DarkChainProfileLayout = {
    "MM7 Dark campaign chain", "mm7-dark-chain-", ".ec-mm7-dark-campaign-chain",
    "EnrothContinuum-MM7-dark-campaign-chain-v1", "enroth-continuum-mm7.ini", "mm7"
};

constexpr std::array<Mm7ProfileGate, 9> mm7DarkChainGates = {{
    {"MM7CampaignChain.DISABLED_Chapter0", true, false, 0},
    {"MM7CampaignChain.DISABLED_Chapter1", false, true, 1},
    {"MM7CampaignChain.DISABLED_Chapter2", false, true, 2},
    {"MM7DarkCampaignChain.DISABLED_Chapter3", false, true, 3},
    {"MM7DarkCampaignChain.DISABLED_Chapter4", false, true, 4},
    {"MM7DarkCampaignChain.DISABLED_Chapter5", false, true, 5},
    {"MM7DarkCampaignChain.DISABLED_Chapter6", false, true, 6},
    {"MM7DarkCampaignChain.DISABLED_Chapter7", false, true, 7},
    {"MM7MalwickCampaign.DISABLED_DarkChapter3", false, true, 4},
}};

constexpr DisposableProfileLayout mm7WarDarkChainProfileLayout = {
    "MM7 war and Dark campaign chain", "mm7-war-dark-chain-", ".ec-mm7-war-dark-campaign-chain",
    "EnrothContinuum-MM7-war-dark-campaign-chain-v1", "enroth-continuum-mm7.ini", "mm7"
};

constexpr std::array<Mm7ProfileGate, 8> mm7WarDarkChainGates = {{
    {"MM7CampaignChain.DISABLED_Chapter0", true, false, 0},
    {"MM7CampaignChain.DISABLED_Chapter1", false, true, 1},
    {"MM7CampaignChain.DISABLED_Chapter2", false, true, 2},
    {"MM7WarCampaignChain.DISABLED_Chapter3", false, true, 3},
    {"MM7DarkCampaignChain.DISABLED_Chapter4", false, true, 4},
    {"MM7DarkCampaignChain.DISABLED_Chapter5", false, true, 5},
    {"MM7DarkCampaignChain.DISABLED_Chapter6", false, true, 6},
    {"MM7DarkCampaignChain.DISABLED_Chapter7", false, true, 7},
}};

constexpr DisposableProfileLayout mm6ChainProfileLayout = {
    "MM6 campaign chain",
    "mm6-restart-chain-", // The MM6 save code takes a GameTest profile root only under the mm6-restart- prefix.
    ".ec-mm6-campaign-chain", "EnrothContinuum-MM6-campaign-chain-v1", "", "ec6"
};

constexpr std::array<std::string_view, 10> mm6ChainGates = {{
    "MM6CampaignChain.DISABLED_Chapter0",
    "MM6CampaignChain.DISABLED_Chapter1",
    "MM6CampaignChain.DISABLED_Chapter2",
    "MM6CampaignChain.DISABLED_Chapter3",
    "MM6CampaignChain.DISABLED_Chapter4",
    "MM6CampaignChain.DISABLED_Chapter5",
    "MM6CampaignChain.DISABLED_Chapter6",
    "MM6CampaignChain.DISABLED_Chapter7",
    "MM6CampaignChain.DISABLED_Chapter8",
    "MM6CampaignChain.DISABLED_Chapter9",
}};

/**
 * Checks a disposable save gate profile before a gated test runs in it.
 *
 * @param supplied                      Profile directory passed on the command line.
 * @param layout                        Title layout of the profile.
 * @param writer                        Whether the test starts from a profile that holds nothing but the marker.
 * @param chapter                       Campaign chain chapter, see `Mm7ProfileGate::chapter`.
 * @return                              Canonical profile root. Throws when the profile is refused.
 */
std::filesystem::path validateDisposableProfile(const std::filesystem::path &supplied, const DisposableProfileLayout &layout,
                                                bool writer, int chapter) {
    namespace fs = std::filesystem;
    if (!supplied.is_absolute() || !fs::is_directory(supplied))
        throw Exception("{} requires an absolute disposable profile directory.", layout.gate);
    const fs::path root = fs::canonical(supplied);
    if (root.parent_path() != fs::canonical(fs::temp_directory_path()) ||
        !root.filename().string().starts_with(layout.prefix) ||
        (fs::status(root).permissions() & (fs::perms::group_all | fs::perms::others_all)) != fs::perms::none)
        throw Exception("{} requires an owner-only system-temp profile.", layout.gate);
    const fs::path markerPath = root / layout.marker;
    if (!fs::is_regular_file(markerPath) || fs::is_symlink(markerPath))
        throw Exception("{} profile marker is missing or invalid.", layout.gate);
    std::ifstream marker(markerPath);
    std::string value;
    if (!std::getline(marker, value) || value != layout.markerText)
        throw Exception("{} profile marker is missing or invalid.", layout.gate);
    for (const fs::directory_entry &entry : fs::directory_iterator(root)) {
        const std::string name = entry.path().filename().string();
        if (entry.is_symlink() ||
            (writer && name != layout.marker) ||
            (!writer && name != layout.marker && (layout.ini.empty() || name != layout.ini) && name != "saves"))
            throw Exception("{} profile contains an unexpected entry.", layout.gate);
    }
    if (!writer) {
        const fs::path saves = root / "saves";
        const std::string candidate = fmt::format("save{:03}.{}", std::max(chapter - 1, 0), layout.extension);
        if (!fs::is_directory(saves) || fs::is_symlink(saves) ||
            !fs::is_regular_file(saves / candidate) || fs::is_symlink(saves / candidate))
            throw Exception("{} profile has no regular candidate save.", layout.gate);
        const std::string autosave = fmt::format("autosave.{}", layout.extension);
        for (const fs::directory_entry &entry : fs::directory_iterator(saves)) {
            const std::string name = entry.path().filename().string();
            bool allowed = name == autosave || name == autosave + ".bak";
            if (chapter >= 0) {
                for (int earlier = 0; earlier < chapter; ++earlier) {
                    const std::string slot = fmt::format("save{:03}.{}", earlier, layout.extension);
                    allowed |= name == slot || name == slot + ".bak" || name == slot + ".passed";
                }
            } else {
                allowed |= name == candidate || name == candidate + ".bak";
            }
            if (!entry.is_regular_file() || entry.is_symlink() || !allowed)
                throw Exception("{} profile contains an unexpected save.", layout.gate);
        }
    }
    return root;
}
} // anonymous namespace

void printGoogleTestHelp(char *app) {
    int argc = 2;
    char help[] = "--help";
    char *argv[] = { app, help, nullptr };
    testing::InitGoogleTest(&argc, argv);
}

int platformMain(int argc, char **argv) {
    try {
        StackTraceOnCrash st(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        UnicodeCrt _(argc, argv);
        GameTestOptions opts = GameTestOptions::parse(argc, argv);
        if (opts.helpPrinted) {
            fmt::print(stdout, "\n");
            printGoogleTestHelp(argv[0]);
            return 1;
        }

        testing::InitGoogleTest(&argc, argv);
        if (GTEST_FLAG_GET(filter) == "*") {
            // Keep the existing MM7 default while making an unfiltered MM6
            // run execute only tests that are safe for the MM6 engine.
            GTEST_FLAG_SET(filter, opts.gameTitle == GameTitle::MM6 ? "MM6*.*" :
                                  opts.gameTitle == GameTitle::MM8 ? "MM8*.*" : "*-MM6*.*:MM8*.*");
        } else if (opts.gameTitle == GameTitle::MM6 && !isTitleOnlyFilter(GTEST_FLAG_GET(filter), "MM6")) {
            throw Exception("MM6 game tests require an MM6-only --gtest_filter.");
        } else if (opts.gameTitle == GameTitle::MM8 && !isTitleOnlyFilter(GTEST_FLAG_GET(filter), "MM8")) {
            throw Exception("MM8 game tests require an MM8-only --gtest_filter.");
        }
        if (opts.offscreenCapture && (!isOffscreenCaptureFilter(opts.gameTitle, GTEST_FLAG_GET(filter)) || !GTEST_FLAG_GET(also_run_disabled_tests)))
            throw Exception("--offscreen-gl requires one of the title's isolated disabled capture test filters.");
        const std::string filter = GTEST_FLAG_GET(filter);
        if (filter == mm8IntroCaptureFilter && !opts.listRequested &&
            (opts.gameTitle != GameTitle::MM8 || !opts.offscreenCapture || !opts.ramFsUserData ||
             !GTEST_FLAG_GET(also_run_disabled_tests) || GTEST_FLAG_GET(repeat) != 1))
            throw Exception("The MM8 intro capture requires one isolated --offscreen-gl launch with RAM-only user data.");
        const bool admissionMm8Profile = filter == mm8AdmissionProfileWriteFilter || filter == mm8AdmissionProfileAdmitFilter ||
            filter == mm8AdmissionProfileReadFilter;
        const bool classMm8Profile = std::ranges::find(mm8ClassProfileFilters, filter) != mm8ClassProfileFilters.end();
        const bool scopedPromotionMm8Profile =
            std::ranges::find(mm8ScopedPromotionProfileFilters, filter) != mm8ScopedPromotionProfileFilters.end();
        const bool classPackMm8Profile = std::ranges::find(mm8ClassPackProfileFilters, filter) != mm8ClassPackProfileFilters.end() ||
            std::ranges::find(mm8ClericProfileFilters, filter) != mm8ClericProfileFilters.end() ||
            std::ranges::find(mm8TrollProfileFilters, filter) != mm8TrollProfileFilters.end() ||
            std::ranges::find(mm8MinotaurProfileFilters, filter) != mm8MinotaurProfileFilters.end() ||
            std::ranges::find(mm8VampireProfileFilters, filter) != mm8VampireProfileFilters.end() ||
            std::ranges::find(mm8KnightRelocationProfileFilters, filter) != mm8KnightRelocationProfileFilters.end() ||
            std::ranges::find(mm8DragonProfileFilters, filter) != mm8DragonProfileFilters.end() ||
            std::ranges::find(mm8LichPackProfileFilters, filter) != mm8LichPackProfileFilters.end() ||
            std::ranges::find(mm8StartingClassProfileFilters, filter) != mm8StartingClassProfileFilters.end() ||
            std::ranges::find(mm8DarkElfProfileFilters, filter) != mm8DarkElfProfileFilters.end() ||
            (std::ranges::contains(mm8ClassVersionProfileFilters, filter) && filter != mm8ClassVersionProfileRemovedFilter);
        const bool cannonMm8Profile = std::ranges::find(mm8CannonProfileFilters, filter) != mm8CannonProfileFilters.end();
        const bool bountyMm8Profile = filter == mm8BountyProfileWriteFilter || filter == mm8BountyProfileReadFilter ||
            filter == mm8BountyAutosaveReadFilter || filter == mm8BountyProfileVerifyFilter;
        const bool questionMm8Profile = std::ranges::find(mm8QuestionProfileFilters, filter) != mm8QuestionProfileFilters.end();
        const bool appearanceMm8Profile = std::ranges::find(mm8AppearanceProfileFilters, filter) != mm8AppearanceProfileFilters.end() ||
            std::ranges::contains(mm8AppearanceVersionProfileFilters, filter);
        const bool profileCapture = filter == mm8FatalCrashProfileFilters.back() || std::ranges::contains(mm8BeaconImagesProfileFilters, filter) ||
            filter == "MM8InventoryOwnershipProfile.DISABLED_CaptureRetainedProfile" || filter == "MM8SystemsJourney.DISABLED_CaptureEarnedCouncil" ||
            filter == mm8SavePreviewsCaptureFilter || filter == mm8SavePreviewsProportionsFilter ||
            filter == mm8AppearanceProfileCaptureFilter || filter == mm8CustomProfileCaptureFilter ||
            filter == mm8PartyDeathProfileCaptureFilter || filter == mm8MagicGuildProfileCaptureFilter ||
            filter == mm8EnvironmentProfileCaptureFilter || filter == "MM8DungeonJourneyProfile.DISABLED_CaptureRetainedJourney";
        const bool dragoonCustomMm8Profile = std::ranges::find(mm8DragoonProfileFilters, filter) != mm8DragoonProfileFilters.end() &&
            filter != mm8DragoonProfileWriteFilter && filter != "MM8DragoonProfile.DISABLED_RefuseDisabledProfile";
        const bool recruitVersionMm8Profile = std::ranges::contains(mm8RecruitVersionProfileFilters, filter) &&
            filter != mm8RecruitVersionProfileRemovedFilter;
        const bool customMm8Profile = filter == mm8CustomProfileWriteFilter || filter == mm8CustomProfileReadFilter ||
            filter == mm8CustomProfileVerifyFilter || filter == mm8CustomProfileCaptureFilter || recruitVersionMm8Profile ||
            admissionMm8Profile || classMm8Profile ||
            scopedPromotionMm8Profile || classPackMm8Profile || appearanceMm8Profile || dragoonCustomMm8Profile;
        const bool campaignMm8Profile = opts.gameTitle == GameTitle::MM8 && opts.headless && !opts.offscreenCapture && (
            std::ranges::contains(mm8JourneyProfileFilters, filter) || std::ranges::contains(mm8RegionalJourneyProfileFilters, filter) ||
            std::ranges::contains(mm8DungeonJourneyProfileFilters, filter) || std::ranges::contains(mm8EarlyQuestProfileFilters, filter) ||
            (filter.starts_with("MM8CampaignEarnedProfile.") && std::ranges::contains(mm8Campaign250ProfileFilters, filter)) ||
            std::ranges::contains(mm8SystemsJourneyProfileFilters, filter) || std::ranges::contains(mm8FreshCampaignProfileFilters, filter));
        const bool mm8ProfileWriter = filter == mm8FatalCrashProfileFilters.front() || filter == mm8PetProfileWriteFilter || filter == mm8InventoryOwnershipProfileFilters.front() ||
            filter == mm8NpcOwnershipProfileFilters.front() || filter == mm8SaveBoundariesFilters.front() || std::ranges::contains(mm8Campaign250ProfileWriters, filter) ||
            std::ranges::contains(mm8UnreadableSavesFilters, filter) || std::ranges::contains(mm8SavePolicyFilters, filter) ||
            filter == mm8SavePreviewsWriteFilter || filter == mm8SavePreviewsCaptureFilter || filter == mm8SavePreviewsPanelFilter ||
            filter == mm8SavePreviewsProportionsFilter || filter == mm8RememberSlotsFilter ||
            filter == mm8ShopProfileWriteFilter || filter == mm8VendorProfileWriteFilter || filter == mm8HorseshoeProfileWriteFilter ||
            filter == mm8FortunePaidProfileWriteFilter || filter == mm8FortuneHeapTreeProfileWriteFilter ||
            filter == mm8ArtifactCorpseProfileWriteFilter || filter == mm8FortuneArtifactProfileWriteFilter ||
            filter == mm8StorageProfileWriteFilter || filter == mm8FortuneStorageProfileWriteFilter ||
            std::ranges::contains(mm8ModStateProfileFilters, filter) ||
            filter == mm8MinotaurConsumersProfileWriteFilter || filter == mm8MapNotesProfileWriteFilter || filter == mm8FortuneEnchantProfileWriteFilter ||
            filter == mm8MapNoteEditProfileWriteFilter ||
            filter == mm8FortuneBountyProfileWriteFilter || filter == mm8EnhancedMinotaurProfileWriteFilter || filter == mm8DragoonProfileWriteFilter ||
            filter == mm8MinotaurRecruitProfileWriteFilter ||
            filter == mm8WriteFailureTravelProfileWriteFilter ||
            filter == mm8TurnTravelBoundaryProfileWriteFilter ||
            filter == mm8TravelSpellProfileWriteFilter || filter == mm8HeldTownPortalProfileWriteFilter ||
            filter == mm8HourOfPowerProfileWriteFilter || filter == mm8PrivateCosmeticsProfileWriteFilter ||
            filter == mm8FinalQuestProfileWriteFilter || filter == mm8StolenRecoveryProfileWriteFilter || filter == mm8NewDayProfileWriteFilter ||
            filter == mm8QuestRepairsProfileWriteFilter || filter == mm8TurnMovementProfileWriteFilter || filter == mm8MissileDataProfileWriteFilter ||
            filter == mm8RegenerationProfileWriteFilter || filter == mm8NativeClassJourneyWriteFilter || filter == mm8NativeClassConsistencyWriteFilter ||
            filter == mm8EventOwnerProfileWriteFilter || filter == mm8DefeatLeaveProfileWriteFilter ||
            filter == mm8PortalSnapshotProfileWriteFilter || filter == mm8LloydDepartureProfileWriteFilter || filter == mm8BeaconImagesProfileWriteFilter ||
            filter == mm8AgeProfileWriteFilter ||
            filter == mm8TransportLeaveProfileWriteFilter || filter == mm8EventSkillsProfileWriteFilter || filter == mm8ChestBulkProfileWriteFilter ||
            filter == mm8TrainingProfileWriteFilter ||
            filter == mm8ItemContinuationProfileWriteFilter ||
            filter == mm8WeaponEffectProfileWriteFilter ||
            filter == mm8AlchemyDamageProfileWriteFilter || filter == mm8BorderProfileWriteFilter || filter == mm8BorderRollbackProfileWriteFilter ||
            filter == mm8TravelRollbackProfileWriteFilter || filter == mm8WalkingSaveProfileWriteFilter || filter == mm8CombatSaveProfileWriteFilter ||
            filter == mm8SaveStateProfileWriteFilter ||
            filter == mm8DoorFailureProfileWriteFilter ||
            filter == mm8DungeonPassageProfileWriteFilter ||
            filter == mm8DungeonReturnProfileWriteFilter || filter == mm8WorldReturnProfileWriteFilter ||
            filter == mm8WorldSweepProfileWriteFilter || filter == mm8SilentGreetingWriteFilter ||
            filter == mm8ConnectionLedgerFilter ||
            filter == mm8SeerProfileWriteFilter ||
            filter == mm8MapMusicProfileWriteFilter ||
            filter == mm8AutomapProfileWriteFilter ||
            filter == mm8ExplorationProfileWriteFilter ||
            filter == mm8AutosaveBoundaryProfileWriteFilter ||
            filter == mm8WarlordRingProfileWriteFilter ||
            filter == mm8TransportProfileWriteFilter || filter == mm8BountyProfileWriteFilter || filter == mm8ProfileWriteFilter || filter == mm8CustomProfileWriteFilter ||
            filter == mm8RecruitVersionProfileWriteFilter || filter == mm8ClassVersionProfileWriteFilter ||
            filter == mm8JumpProfileWriteFilter || filter == mm8ArenaProfileWriteFilter || filter == mm8CurrencyProfileWriteFilter ||
            filter == mm8AdmissionProfileWriteFilter || filter == mm8ClassProfileWriteFilter || filter == mm8QuestionProfileWriteFilter ||
            filter == mm8QuestionQuickKeysProfileWriteFilter ||
            filter == mm8CannonProfileWriteFilter || filter == mm8ScopedPromotionProfileWriteFilter || filter == mm8ClassPackBaselineFilter ||
            filter == mm8LichProfileWriteFilter || filter == mm8ClericProfileWriteFilter || filter == mm8TrollProfileWriteFilter ||
            filter == mm8MinotaurProfileWriteFilter || filter == mm8VampireProfileWriteFilter || filter == mm8DragonProfileWriteFilter || filter == mm8KnightRelocationProfileWriteFilter ||
            filter == mm8FamilyProgressionWriteFilter ||
            filter == mm8LichPackProfileWriteFilter || filter == mm8StartingClassProfileWriteFilter || filter == mm8DarkElfProfileWriteFilter || filter == mm8AppearanceProfileWriteFilter ||
            filter == mm8PartyDeathProfileWriteFilter || filter == mm8PartyDeathLethalFrameFilter || filter == mm8MagicGuildProfileWriteFilter ||
            filter == mm8BankTempleProfileWriteFilter || filter == mm8ChestProfileWriteFilter || filter == mm8EnvironmentProfileWriteFilter ||
            filter == mm8EnvironmentObjectsProfileWriteFilter ||
            filter == mm8BookshelfProfileWriteFilter || filter == mm8UseCountProfileWriteFilter || filter == mm8UseCountGateProfileWriteFilter ||
            filter == mm8RecruitOfferProfileWriteFilter ||
            filter == mm8JourneyProfileWriteFilter || filter == mm8ImportedLetterProfileWriteFilter || filter == mm8ImportedLetterOfferFilter ||
            filter == mm8MapTimersProfileWriteFilter || filter == mm8MapEventsProfileWriteFilter ||
            filter == mm8FortuneProfileWriteFilter || filter == mm8FortuneOffersProfileWriteFilter;
        const bool hasMm8ProfileGate = std::ranges::contains(mm8FatalCrashProfileFilters, filter) || mm8ProfileWriter ||
            filter == mm8ArtifactCorpseProfileReadFilter || filter == mm8PetProfileReadFilter ||
            std::ranges::contains(mm8FamilyProgressionFilters, filter) ||
            std::ranges::contains(mm8InventoryOwnershipProfileFilters, filter) ||
            std::ranges::contains(mm8NpcOwnershipProfileFilters, filter) || std::ranges::contains(mm8SaveBoundariesFilters, filter) ||
            std::ranges::contains(mm8SavePreviewsFilters, filter) ||
            std::ranges::contains(mm8ShopProfileFilters, filter) || std::ranges::contains(mm8VendorProfileFilters, filter) ||
            std::ranges::contains(mm8HorseshoeProfileFilters, filter) || std::ranges::contains(mm8FortunePaidProfileFilters, filter) ||
            std::ranges::contains(mm8FortuneHeapTreeProfileFilters, filter) ||
            std::ranges::contains(mm8FortuneEnchantProfileFilters, filter) || std::ranges::contains(mm8FortuneBountyProfileFilters, filter) ||
            std::ranges::contains(mm8EnhancedMinotaurProfileFilters, filter) || std::ranges::contains(mm8DragoonProfileFilters, filter) ||
            std::ranges::contains(mm8MinotaurRecruitProfileFilters, filter) ||
            std::ranges::contains(mm8MapNotesProfileFilters, filter) || std::ranges::contains(mm8TravelSpellProfileFilters, filter) ||
            std::ranges::contains(mm8MapNoteEditProfileFilters, filter) ||
            std::ranges::contains(mm8HeldTownPortalProfileFilters, filter) ||
            std::ranges::contains(mm8HourOfPowerProfileFilters, filter) || std::ranges::contains(mm8PrivateCosmeticsProfileFilters, filter) ||
            std::ranges::contains(mm8FinalQuestProfileFilters, filter) ||
            std::ranges::contains(mm8StolenRecoveryProfileFilters, filter) || std::ranges::contains(mm8NewDayProfileFilters, filter) || std::ranges::contains(mm8QuestRepairsProfileFilters, filter) ||
            std::ranges::contains(mm8TurnMovementProfileFilters, filter) || std::ranges::contains(mm8MissileDataProfileFilters, filter) ||
            std::ranges::contains(mm8RegenerationProfileFilters, filter) || std::ranges::contains(mm8NativeClassJourneyFilters, filter) ||
            std::ranges::contains(mm8NativeClassConsistencyFilters, filter) ||
            std::ranges::contains(mm8EventOwnerProfileFilters, filter) ||
            std::ranges::contains(mm8DefeatLeaveProfileFilters, filter) || std::ranges::contains(mm8PortalSnapshotProfileFilters, filter) ||
            std::ranges::contains(mm8LloydDepartureProfileFilters, filter) ||
            std::ranges::contains(mm8BeaconImagesProfileFilters, filter) ||
            std::ranges::contains(mm8AgeProfileFilters, filter) || std::ranges::contains(mm8TransportLeaveProfileFilters, filter) ||
            std::ranges::contains(mm8EventSkillsProfileFilters, filter) || std::ranges::contains(mm8ChestBulkProfileFilters, filter) ||
            std::ranges::contains(mm8TrainingProfileFilters, filter) ||
            std::ranges::contains(mm8ItemContinuationProfileFilters, filter) ||
            std::ranges::contains(mm8WeaponEffectProfileFilters, filter) ||
            std::ranges::contains(mm8AlchemyDamageProfileFilters, filter) ||
            std::ranges::contains(mm8FortuneArtifactProfileFilters, filter) || std::ranges::contains(mm8StorageProfileFilters, filter) ||
            std::ranges::contains(mm8FortuneStorageProfileFilters, filter) ||
            std::ranges::contains(mm8MinotaurConsumersProfileFilters, filter) ||
            std::ranges::contains(mm8FortuneProfileFilters, filter) || std::ranges::contains(mm8FortuneOffersProfileFilters, filter) ||
            std::ranges::contains(mm8JourneyProfileFilters, filter) ||
            std::ranges::contains(mm8MapTimersProfileFilters, filter) ||
            std::ranges::contains(mm8MapEventsProfileFilters, filter) ||
            std::ranges::contains(mm8RegionalJourneyProfileFilters, filter) ||
            std::ranges::contains(mm8DungeonJourneyProfileFilters, filter) ||
            std::ranges::contains(mm8EarlyQuestProfileFilters, filter) ||
            std::ranges::contains(mm8Campaign250ProfileFilters, filter) ||
            std::ranges::contains(mm8SystemsJourneyProfileFilters, filter) ||
            std::ranges::contains(mm8FreshCampaignProfileFilters, filter) ||
            std::ranges::contains(mm8PartyDeathProfileFilters, filter) || std::ranges::contains(mm8MagicGuildProfileFilters, filter) ||
            std::ranges::contains(mm8BankTempleProfileFilters, filter) || std::ranges::contains(mm8ChestProfileFilters, filter) || std::ranges::contains(mm8EnvironmentProfileFilters, filter) ||
            std::ranges::contains(mm8EnvironmentObjectsProfileFilters, filter) ||
            std::ranges::contains(mm8BookshelfProfileFilters, filter) || std::ranges::contains(mm8UseCountProfileFilters, filter) ||
            std::ranges::contains(mm8UseCountGateProfileFilters, filter) ||
            std::ranges::contains(mm8RecruitOfferProfileFilters, filter) ||
            std::ranges::contains(mm8BorderRollbackProfileFilters, filter) || std::ranges::contains(mm8WalkingSaveProfileFilters, filter) ||
            std::ranges::contains(mm8CombatSaveProfileFilters, filter) || std::ranges::contains(mm8TravelRollbackProfileFilters, filter) ||
            std::ranges::contains(mm8SaveStateProfileFilters, filter) || std::ranges::contains(mm8LongSessionProfileFilters, filter) ||
            std::ranges::contains(mm8DoorFailureProfileFilters, filter) ||
            std::ranges::contains(mm8DungeonPassageProfileFilters, filter) || std::ranges::contains(mm8DungeonReturnProfileFilters, filter) ||
            std::ranges::contains(mm8SeerProfileFilters, filter) ||
            std::ranges::contains(mm8MapMusicProfileFilters, filter) ||
            std::ranges::contains(mm8AutomapProfileFilters, filter) ||
            std::ranges::contains(mm8ExplorationProfileFilters, filter) ||
            std::ranges::contains(mm8WorldReturnProfileFilters, filter) ||
            std::ranges::contains(mm8WorldSweepProfileFilters, filter) ||
            filter == mm8SilentGreetingWriteFilter || filter == mm8SilentGreetingReadFilter ||
            std::ranges::contains(mm8AutosaveBoundaryProfileFilters, filter) ||
            std::ranges::contains(mm8WarlordRingProfileFilters, filter) ||
            filter == mm8BorderProfileReadFilter || filter == mm8CustomProfileRefuseFilter ||
            std::ranges::contains(mm8RecruitVersionProfileFilters, filter) || std::ranges::contains(mm8ClassVersionProfileFilters, filter) ||
            filter == mm8TransportProfileReadFilter || filter == mm8ProfileReadFilter || filter == mm8ProfileVerifyFilter ||
            filter == mm8JumpProfileReadFilter || filter == mm8CurrencyProfileReadFilter || filter == mm8CurrencyProfileVerifyFilter ||
            customMm8Profile || questionMm8Profile || cannonMm8Profile || bountyMm8Profile || filter == mm8LichProfileReadFilter;
        const bool originalMm8Save = opts.gameTitle == GameTitle::MM8 && std::ranges::contains(mm8OriginalSaveFilters, filter);
        const char *originalSaveDir = std::getenv("ENROTH_MM8_NATIVE_SAVE_DIR");
        std::filesystem::path originalSaveProfile;
        MM_AT_SCOPE_EXIT(
            if (!originalSaveProfile.empty()) {
                std::error_code error;
                std::filesystem::remove_all(originalSaveProfile, error);
            }
        );
        const bool mm8SaveSchema = opts.gameTitle == GameTitle::MM8 && filter == mm8SaveSchemaFilter && GTEST_FLAG_GET(also_run_disabled_tests);
        const bool originalSaveRun = originalMm8Save && GTEST_FLAG_GET(also_run_disabled_tests) && originalSaveDir && *originalSaveDir;
        const bool mm8SaveLoadCapture = opts.gameTitle == GameTitle::MM8 && filter == "MM8FrameComposition.DISABLED_CaptureSaveLoad" &&
            GTEST_FLAG_GET(also_run_disabled_tests);
        const bool mm8CreationBudgetSave = opts.gameTitle == GameTitle::MM8 && GTEST_FLAG_GET(also_run_disabled_tests) &&
            filter == "MM8CreationPointBudget.DISABLED_SurplusCanStartAndRecruitAndReloadKeepStats";
        const bool usesAutomaticMm8Profile = (originalSaveRun || mm8SaveSchema || mm8SaveLoadCapture || mm8CreationBudgetSave) && !opts.listRequested;
        if (usesAutomaticMm8Profile) {
            const bool requiredRenderMode = mm8SaveLoadCapture ? opts.offscreenCapture && !opts.headless : opts.headless && !opts.offscreenCapture;
            if (!requiredRenderMode || opts.dataPath.isEmpty() || !opts.mm8DisposableProfile.isEmpty())
                throw Exception("MM8 automatic profiles require the filter's render mode, explicit game data and a fresh profile.");
#ifndef _WIN32
            namespace fs = std::filesystem;
            std::string pattern = (fs::canonical(fs::temp_directory_path()) / "mm8-session-profile-XXXXXX").string();
            if (!::mkdtemp(pattern.data()))
                throw Exception("Cannot create an owner-only MM8 save compatibility profile.");
            originalSaveProfile = pattern;
            std::ofstream marker(originalSaveProfile / mm8DisposableMarker);
            marker << "disposable-mm8-session-profile-v1\n";
            marker.close();
            opts.userPath = Path(validateMm8DisposableProfile(originalSaveProfile, true, false, false, false, false, false, false, false,
                false).string());
            opts.ramFsUserData = false;
            opts.mm8FoundationTest = false;
            opts.mm8SessionPreview = true;
#else
            throw Exception("The MM8 save compatibility profile requires an owner-only system-temp directory.");
#endif
        }
        const bool usesMm8Profile = !opts.mm8DisposableProfile.isEmpty();
        if (usesMm8Profile || hasMm8ProfileGate) {
            if (!usesMm8Profile || !hasMm8ProfileGate || opts.gameTitle != GameTitle::MM8 ||
                (profileCapture ? !opts.offscreenCapture || opts.headless : !opts.headless || opts.offscreenCapture) || opts.dataPath.isEmpty() || !GTEST_FLAG_GET(also_run_disabled_tests))
                throw Exception("MM8 disposable profile requires its exact isolated disabled native save/reload filter.");
            opts.userPath = Path(validateMm8DisposableProfile(opts.mm8DisposableProfile.str(), mm8ProfileWriter, customMm8Profile,
                classPackMm8Profile, filter == mm8DragonProfileFilters.back() || filter == mm8KnightRelocationProfileFilters.back() ||
                    filter == mm8FreshCampaignProfileFilters.back(),
                appearanceMm8Profile, filter == "MM8AppearanceProfile.DISABLED_RefuseRequiredProvider" ||
                    filter == mm8AppearanceVersionProfileRemovedFilter,
                std::ranges::contains(mm8SaveBoundariesFilters, filter), std::ranges::contains(mm8SaveStateProfileFilters, filter),
                std::ranges::contains(mm8FatalCrashProfileFilters, filter), campaignMm8Profile).string());
        }
        auto gate = std::ranges::find_if(mm7ProfileGates, [&filter](const Mm7ProfileGate &entry) {
            return filter == entry.filter;
        });
        const bool hasMm7ProfileGate = gate != mm7ProfileGates.end();
        auto darkGate = std::ranges::find_if(mm7DarkChainGates, [&filter](const Mm7ProfileGate &entry) {
            return filter == entry.filter;
        });
        const bool hasMm7DarkChainGate = darkGate != mm7DarkChainGates.end();
        auto warDarkGate = std::ranges::find_if(mm7WarDarkChainGates, [&filter](const Mm7ProfileGate &entry) {
            return filter == entry.filter;
        });
        const bool hasMm7WarDarkChainGate = warDarkGate != mm7WarDarkChainGates.end();
        const bool usesMm7WarDarkChainProfile = opts.disposableMm7Profile &&
            std::filesystem::path(opts.userPath.str()).filename().string().starts_with(mm7WarDarkChainProfileLayout.prefix);
        const bool usesMm7DarkChainProfile = opts.disposableMm7Profile &&
            std::filesystem::path(opts.userPath.str()).filename().string().starts_with(mm7DarkChainProfileLayout.prefix);
        if (opts.disposableMm7Profile || hasMm7ProfileGate || hasMm7DarkChainGate || hasMm7WarDarkChainGate) {
            const bool hasSelectedGate = usesMm7WarDarkChainProfile ? hasMm7WarDarkChainGate :
                usesMm7DarkChainProfile ? hasMm7DarkChainGate : hasMm7ProfileGate;
            if (!opts.disposableMm7Profile || !hasSelectedGate ||
                !GTEST_FLAG_GET(also_run_disabled_tests))
                throw Exception("MM7 disposable save gate requires its exact disabled test filter and temporary profile.");
            const Mm7ProfileGate &selectedGate = usesMm7WarDarkChainProfile ? *warDarkGate :
                usesMm7DarkChainProfile ? *darkGate : *gate;
            const DisposableProfileLayout &layout = usesMm7WarDarkChainProfile ? mm7WarDarkChainProfileLayout :
                usesMm7DarkChainProfile ? mm7DarkChainProfileLayout : mm7ProfileLayout;
            opts.userPath = Path(validateDisposableProfile(opts.userPath.str(), layout, selectedGate.writer, selectedGate.chapter).string());
        }
        const auto mm6ChainGate = std::ranges::find(mm6ChainGates, filter);
        const bool hasMm6ChainGate = mm6ChainGate != mm6ChainGates.end();
        std::filesystem::path mm6ChainRoot;
        if (!opts.mm6ChainProfile.isEmpty() || hasMm6ChainGate) {
            if (opts.mm6ChainProfile.isEmpty() || !hasMm6ChainGate || !GTEST_FLAG_GET(also_run_disabled_tests))
                throw Exception("MM6 campaign chain requires its exact disabled test filter and temporary profile.");
            const int chapter = static_cast<int>(mm6ChainGate - mm6ChainGates.begin());
            mm6ChainRoot = validateDisposableProfile(opts.mm6ChainProfile.str(), mm6ChainProfileLayout, chapter == 0, chapter);
        }
        if (opts.listRequested)
            return RUN_ALL_TESTS();

        GameStarter starter(opts);
        if (filter == mm8IntroCaptureFilter) {
            NativeFileSystem tfs(opts.testPath);
            return runMM8IntroCapture(starter, &tfs);
        }

        int exitCode = 0;
        starter.runInstrumented([&] (EngineController *game) {
            NativeFileSystem tfs(opts.testPath);
            TestController test(game, &tfs, opts.speed, opts.disposableMm7Profile || usesMm8Profile || usesAutomaticMm8Profile,
                                (usesMm8Profile && !mm8ProfileWriter) || (opts.disposableMm7Profile &&
                                    (usesMm7WarDarkChainProfile ? warDarkGate->preserveSave :
                                     usesMm7DarkChainProfile ? darkGate->preserveSave : gate->preserveSave)),
                                (usesMm8Profile || usesAutomaticMm8Profile) ? std::string(mm8DisposableMarker) :
                                usesMm7WarDarkChainProfile ? std::string(mm7WarDarkChainProfileLayout.marker) :
                                usesMm7DarkChainProfile ? std::string(mm7DarkChainProfileLayout.marker) :
                                                         std::string(mm7ProfileLayout.marker), customMm8Profile || campaignMm8Profile);
            GameTest::init(game, &test);
            if (!mm6ChainRoot.empty())
                game->runGameRoutine([&] { setMM6CampaignChainProfile(mm6ChainRoot); });
            exitCode = RUN_ALL_TESTS();
        });
        return exitCode;
    } catch (const std::exception &e) {
        // TODO(captainurist): we need a separate test that testing framework terminates correctly if the engine throws.
        fmt::print(stderr, "{}\n", e.what());
        return 1;
    }
}
