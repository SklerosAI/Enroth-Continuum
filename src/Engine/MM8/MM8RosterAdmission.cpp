#include "MM8RosterAdmission.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/Party.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "Library/Logger/Logger.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

int mm8RecruitAdmissionYear(Time playingTime) {
    const auto upperExclusive = Time::fromYears(100000 - 1172 + 1);
    if (playingTime.ticks() < 0 || playingTime >= upperExclusive)
        throw Exception("MM8 recruit admission calendar is outside supported years1172..100000");
    return playingTime.toCivilTime(1172).year;
}

struct MM8RosterAdmissionPlan::State {
    const Party *source;
    const MM8SessionResources *resources;
    const mm8::CustomRecruitCatalog *catalog;
    Blob baseline;
    Blob proposed;
    std::unique_ptr<MM8StagedSession> staged;
    std::unique_ptr<MM8RosterAdmissionBackingCommit> receipt;
    bool consumed = false;
};

MM8RosterAdmissionPlan::MM8RosterAdmissionPlan() = default;
MM8RosterAdmissionPlan::~MM8RosterAdmissionPlan() = default;
MM8RosterAdmissionPlan::MM8RosterAdmissionPlan(MM8RosterAdmissionPlan &&) noexcept = default;
MM8RosterAdmissionPlan &MM8RosterAdmissionPlan::operator=(MM8RosterAdmissionPlan &&) noexcept = default;

static MM8SaveEnvelope captureAdmissionBaseline(const MM8FreshSessionSource &source, const MM8SessionResources &resources) {
    (void)mm8RecruitAdmissionYear(source.party.playing_time);
    const auto retained = retainMM8SessionPacket(source.party);
    if (!retained)
        throw Exception("Save this campaign before adding newly configured recruits");
    return captureMM8RetainedSession(source, resources, *retained);
}

static std::string admissionReference(const Party &party, int value, bool oneBased) {
    const int empty = oneBased ? 0 : -1;
    if (value == empty)
        return {};
    if (value < (oneBased ? 1 : 0))
        throw Exception("MM8 admission found invalid buff provenance");
    const size_t index = static_cast<size_t>(value - (oneBased ? 1 : 0));
    if (index >= party.pCharacters.rosterSize())
        throw Exception("MM8 admission buff provenance has no retained body");
    return party.pCharacters.mm8BindingForRoster(index).instanceId;
}

static MM8ExtendedRoster nativeAdmissionMetadata(const Party &party) {
    MM8ExtendedRoster result;
    for (size_t slot = 0; slot < party.pCharacters.size(); ++slot)
        result.occupiedInstanceIds.push_back(party.pCharacters.mm8BindingForRoster(party.pCharacters.rosterIdAt(slot)).instanceId);
    for (int slot = 0; slot < 20; ++slot) {
        const auto key = static_cast<PartyBuff>(slot);
        const auto &buff = party.pPartyBuffs[key];
        auto &row = result.partyBuffs[slot];
        row.casterInstanceId = admissionReference(party, buff.caster, false);
        const auto role = mm8ExtendedBuffMetadataRole(key, buff);
        if (role == MM8BuffMetadataRole::POWER)
            row.powerInstanceId = admissionReference(party, buff.power, true);
        if (role == MM8BuffMetadataRole::OVERLAY)
            row.overlayInstanceId = admissionReference(party, buff.overlayId, true);
    }
    return result;
}

namespace {
struct ExpandedSession {
    MM8SaveEnvelope packet;
    PartyCharacters roster;
};
} // namespace

static ExpandedSession appendRecruits(MM8SaveEnvelope current, const Party &party, const MM8SessionResources &resources,
                                      const std::set<std::string> &selected, int currentYear) {
    const auto &catalog = *resources.customRecruits;
    const auto features = readMM8SessionOwnerFeatures(current);
    MM8ExtendedRoster extra;
    if (features.requiresExtendedRoster)
        decodeMM8ExtendedRoster(current.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
    else
        extra = nativeAdmissionMetadata(party);
    auto fork = makeMM8NeutralForkState(MM8ForkContext(GameTitle::MM8, party.pCharacters.mm8Bindings()));
    const bool savedFork = std::ranges::any_of(current.entries(), [](const auto &entry) {
        return ascii::noCaseEquals(entry.name, MM8_FORK_STATE_ENTRY);
    });
    if (savedFork)
        decodeMM8ForkState(current.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    const MM8ExtendedCharacterContext context = {resources.portraits, resources.inventory, resources.presentation, resources.beacons};
    std::vector<Character> bodies;
    std::vector<MM8ForkCharacterBinding> bindings;
    std::vector<uint8_t> paid;
    for (const auto &id : selected) {
        const auto found = std::ranges::find(catalog.instances(), id, &mm8::CustomRecruitInstance::instanceId);
        if (found == catalog.instances().end())
            throw Exception("Requested MM8 recruit instance is not configured");
        const MM8ForkCharacterBinding binding{id, found->definitionId, found->definitionVersion,
            party.pCharacters.rosterSize() + bindings.size()};
        auto fresh = mm8::makeCustomRecruitAtYear(catalog, binding, context, currentYear);
        bodies.push_back(std::move(*fresh.character));
        bindings.push_back(binding);
        paid.push_back(0);
        extra.characters.push_back(std::move(*fresh.backing));
        fork.characters.push_back({binding.instanceId, binding.definitionId, binding.definitionVersion, false});
    }
    auto expanded = party.pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
    mm8::adoptEnhancedMinotaurRoster(&expanded, resources);
    validateMM8ExtendedRosterBindings(extra, expanded.mm8Bindings());
    Blob extraBytes;
    encodeMM8ExtendedRoster(extra, GameTitle::MM8, &extraBytes); // Actual16MiB/reference/preview capacity, not an estimate.
    Blob forkBytes;
    encodeMM8ForkState(fork, GameTitle::MM8, &forkBytes);
    current.upsert(MM8_EXTENDED_ROSTER_ENTRY, std::move(extraBytes), MM8SaveOutputPolicy::PORT_SESSION);
    current.upsert(MM8_FORK_STATE_ENTRY, std::move(forkBytes), MM8SaveOutputPolicy::PORT_SESSION);
    const bool classOwner = features.requiresClassForms || std::ranges::any_of(expanded.roster(), [](const Character &character) {
        return character.mm8ClassForm.has_value();
    });
    if (classOwner) {
        MM8ClassFormState forms;
        for (size_t index = 0; index < expanded.rosterSize(); ++index) {
            const auto &character = expanded.rosterAt(index);
            const auto shadow = mm8::nativeClass(character.classType);
            if (!shadow)
                throw Exception("MM8 admission has an invalid native class storage shadow");
            forms.characters.push_back({expanded.mm8BindingForRoster(index).instanceId, *shadow, character.mm8ClassForm});
        }
        Blob bytes;
        encodeMM8ClassFormState(forms, GameTitle::MM8, &bytes);
        current.upsert(MM8_CLASS_FORM_STATE_ENTRY, std::move(bytes), MM8SaveOutputPolicy::PORT_SESSION);
    }
    // This existing schema owner is replaced, so the final directory count is already known.
    const bool largeEnvelope = current.entries().size() > 300;
    current.upsert(MM8_SESSION_SCHEMA_ENTRY,
        makeMM8SessionSchema(GameTitle::MM8, true, features.requiresSpriteCarrier, classOwner,
            features.requiresAppearances, largeEnvelope), MM8SaveOutputPolicy::PORT_SESSION);
    return {std::move(current), std::move(expanded)};
}

MM8RosterAdmissionPlan prepareMM8RosterAdmission(const MM8FreshSessionSource &source, const MM8SessionResources &resources,
                                                std::span<const std::string> requestedInstanceIds) {
    if (!resources.customRecruits || requestedInstanceIds.empty())
        throw Exception("Choose one or more configured recruits to add to this campaign");
    const int currentYear = mm8RecruitAdmissionYear(source.party.playing_time);
    std::set<std::string> selected;
    for (const auto &id : requestedInstanceIds)
        if (!selected.insert(id).second || source.party.pCharacters.mm8RosterForInstance(id))
            throw Exception("MM8 admission contains a duplicate or already retained instance");
    auto current = captureAdmissionBaseline(source, resources);
    MM8RosterAdmissionPlan result;
    result._state = std::make_unique<MM8RosterAdmissionPlan::State>();
    auto &state = *result._state;
    state.source = &source.party;
    state.resources = &resources;
    state.catalog = resources.customRecruits;
    serialize(current, &state.baseline);
    auto expanded = appendRecruits(std::move(current), source.party, resources, selected, currentYear);
    serialize(expanded.packet, &state.proposed);
    state.staged = std::make_unique<MM8StagedSession>(state.proposed, resources);
    state.receipt = std::make_unique<MM8RosterAdmissionBackingCommit>(source.party, std::move(expanded.roster), *state.staged);
    return result;
}

std::optional<Blob> admitMM8BuiltinRecruits(const Blob &bytes, const MM8SessionResources &resources) {
    if (!resources.customRecruits || std::ranges::none_of(resources.customRecruits->instances(), [](const auto &instance) {
            return mm8::isBuiltinRecruitId(instance.instanceId);
        }))
        return std::nullopt;
    try {
        const MM8StagedSession original(bytes, resources);
        const Party &party = original.party();
        std::set<std::string> missing;
        for (const auto &instance : resources.customRecruits->instances())
            if (mm8::isBuiltinRecruitId(instance.instanceId) && !party.pCharacters.mm8RosterForInstance(instance.instanceId))
                missing.insert(instance.instanceId);
        if (missing.empty())
            return std::nullopt;
        MM8SaveEnvelope packet;
        deserialize(bytes, &packet);
        const auto expanded = appendRecruits(std::move(packet), party, resources, missing, mm8RecruitAdmissionYear(party.playing_time));
        Blob result;
        serialize(expanded.packet, &result);
        const MM8StagedSession checked(result, resources);
        return result;
    } catch (const Exception &error) {
        // The unchanged packet is restored next and reports its own refusal, if it has one.
        MM_WARNING("MM8 built-in recruits were not added to the loaded campaign: {}", error.what());
        return std::nullopt;
    }
}

const MM8StagedSession &MM8RosterAdmissionPlan::checkpoint() const {
    if (!_state)
        throw Exception("MM8 admission plan has no proposal");
    return *_state->staged;
}

void MM8RosterAdmissionPlan::validate(const MM8FreshSessionSource &current, const MM8SessionResources &resources) const {
    if (!_state || _state->consumed || _state->source != &current.party || _state->resources != &resources ||
        _state->catalog != resources.customRecruits || !_state->receipt->stillCurrent())
        throw Exception("MM8 admission plan is stale or belongs to different resources");
    auto now = captureAdmissionBaseline(current, resources);
    Blob bytes;
    serialize(now, &bytes);
    if (bytes.str() != _state->baseline.str())
        throw Exception("MM8 campaign changed after admission preparation");
    const MM8StagedSession checked(_state->proposed, resources); // Includes selected definition/version compatibility.
}

std::optional<std::string> MM8RosterAdmissionPlan::writeAndPublish(Party &party, const MM8FreshSessionSource &current,
    const MM8SessionResources &resources, const std::filesystem::path &profile, std::string_view slot,
    const atomic_save::AtomicSaveFault &fault, const mm8::StandbySessionResources &standby) {
    if (&party != &current.party)
        throw Exception("MM8 admission publication target differs from its source");
    validate(current, resources); // All allocations and whole-packet/source preflight happen before IO.
    _state->receipt->refreshLiveBodies(party); // Same-wire fractions are preserved, not overwritten by an older copy.
    std::string written;
    try {
        written = mm8::writeSessionFile(GameTitle::MM8, profile, slot,
            std::span(reinterpret_cast<const uint8_t *>(_state->proposed.data()), _state->proposed.size()), resources, fault,
            standby);
    } catch (const atomic_save::CommitUncertain &) {
        _state->consumed = true;
        clearMM8SessionBacking();
        throw;
    }
    _state->consumed = true;
    if (!_state->receipt->commit(party)) {
        clearMM8SessionBacking();
        return std::nullopt;
    }
    return std::optional<std::string>(std::move(written));
}

void mm8::validateLiveRecruitNewGame() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources)
        return;
    const auto &resources = engine->_mm8SessionResources->view();
    if (resources.customRecruits)
        validateCustomRecruitNewGame(*resources.customRecruits,
            {resources.portraits, resources.inventory, resources.presentation, resources.beacons});
}
