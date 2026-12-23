#include "MM8AppearanceState.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/MM8/MM8SessionCompatibility.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "Utility/AcceptanceRed.h"

namespace {
constexpr size_t maximumBytes = 1024 * 1024;
constexpr size_t headerBytes = 20;
constexpr size_t rowBytes = 44;
constexpr size_t identityBytes = 128;

void titleCheck(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 appearance state requires the MM8 title");
}

bool component(std::string_view value) {
    return !value.empty() && value.front() >= 'a' && value.front() <= 'z' &&
        std::ranges::all_of(value, [](char c) { return c >= 'a' && c <= 'z' || c >= '0' && c <= '9' || c == '.' || c == '_' || c == '-'; });
}

void instanceCheck(std::string_view id) {
    const size_t colon = id.find(':');
    if (id.size() > identityBytes || colon == std::string_view::npos || colon != id.rfind(':') ||
        !component(id.substr(0, colon)) || !component(id.substr(colon + 1)))
        throw Exception("MM8 appearance state contains a malformed retained identity");
}

void shadowCheck(int shadow) {
    if (shadow < 0 || shadow >= mm8::kPortraitCount)
        throw Exception("MM8 appearance state has a non-native face shadow");
}

size_t slotCheck(const MM8AppearanceSlot &slot) {
    shadowCheck(slot.nativeShadow);
    if (!slot.selection)
        return 0;
    if (!mm8::isValidAppearanceRef(slot.selection->appearance) || !mm8::isValidAppearanceModelRef(slot.selection->model))
        throw Exception("MM8 appearance state needs exact non-native appearance and model identities");
    return slot.selection->appearance.id.size() + slot.selection->model.id.size();
}

void shapeCheck(const MM8AppearanceState &state) {
    if (state.characters.empty() || state.characters.size() > (maximumBytes - headerBytes) / rowBytes)
        throw Exception("MM8 appearance state has an empty or oversized character domain");
    size_t bytes = headerBytes;
    std::set<std::string_view> ids;
    for (const auto &row : state.characters) {
        instanceCheck(row.instanceId);
        if (!ids.insert(row.instanceId).second)
            throw Exception("MM8 appearance state repeats a retained instance");
        const size_t required = rowBytes + row.instanceId.size() + slotCheck(row.current) + slotCheck(row.previous);
        if (required > maximumBytes - bytes)
            throw Exception("MM8 appearance state exceeds its 1 MiB byte budget");
        bytes += required;
    }
}

void append(std::string *bytes, uint32_t value, size_t width = 4) {
    for (size_t i = 0; i < width; ++i)
        bytes->push_back(static_cast<char>(value >> (8 * i)));
}

uint32_t take(std::string_view bytes, size_t *offset, size_t width = 4) {
    if (*offset > bytes.size() || width > bytes.size() - *offset)
        throw Exception("MM8 appearance state is truncated");
    uint32_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= uint32_t(static_cast<unsigned char>(bytes[(*offset)++])) << (8 * i);
    return result;
}

void appendSlot(std::string *bytes, const MM8AppearanceSlot &slot) {
    append(bytes, slot.nativeShadow);
    append(bytes, slot.selection.has_value());
    append(bytes, slot.selection ? slot.selection->appearance.version : 0);
    append(bytes, slot.selection ? slot.selection->model.version : 0);
    append(bytes, slot.selection ? slot.selection->appearance.id.size() : 0, 2);
    append(bytes, slot.selection ? slot.selection->model.id.size() : 0, 2);
}

struct SlotHeader {
    MM8AppearanceSlot slot;
    uint32_t appearanceLength;
    uint32_t modelLength;
};

SlotHeader readSlot(std::string_view bytes, size_t *offset) {
    const uint32_t shadow = take(bytes, offset), kind = take(bytes, offset);
    const uint32_t appearanceVersion = take(bytes, offset), modelVersion = take(bytes, offset);
    const uint32_t appearanceLength = take(bytes, offset, 2), modelLength = take(bytes, offset, 2);
    if (shadow >= mm8::kPortraitCount || kind > 1 || appearanceLength > identityBytes || modelLength > identityBytes ||
        (kind == 0 && (appearanceVersion || modelVersion || appearanceLength || modelLength)) ||
        (kind == 1 && (!appearanceVersion || !modelVersion || !appearanceLength || !modelLength)))
        throw Exception("Invalid MM8 appearance slot header");
    MM8AppearanceSlot slot{static_cast<int>(shadow), std::nullopt};
    if (kind)
        slot.selection = mm8::AppearanceSelection{{{}, appearanceVersion}, {{}, modelVersion}};
    return {std::move(slot), appearanceLength, modelLength};
}

std::string takeText(std::string_view bytes, size_t *offset, size_t length) {
    if (*offset > bytes.size() || length > bytes.size() - *offset)
        throw Exception("MM8 appearance state text is truncated");
    std::string text(bytes.substr(*offset, length));
    *offset += length;
    return text;
}
} // namespace

void encodeMM8AppearanceState(const MM8AppearanceState &state, GameTitle title, Blob *dst) {
    titleCheck(title);
    shapeCheck(state);
    std::string bytes = "EC8A";
    append(&bytes, 1);
    append(&bytes, 8);
    append(&bytes, 0);
    append(&bytes, state.characters.size());
    auto rows = state.characters;
    std::ranges::sort(rows, {}, &MM8AppearanceBinding::instanceId);
    for (const auto &row : rows) {
        append(&bytes, row.instanceId.size(), 2);
        append(&bytes, 0, 2);
        appendSlot(&bytes, row.current);
        appendSlot(&bytes, row.previous);
        bytes += row.instanceId;
        for (const auto *slot : {&row.current, &row.previous})
            if (slot->selection) {
                bytes += slot->selection->appearance.id;
                bytes += slot->selection->model.id;
            }
    }
    *dst = Blob::fromString(std::move(bytes));
}

void decodeMM8AppearanceState(const Blob &source, GameTitle title, MM8AppearanceState *dst) {
    titleCheck(title);
    const auto bytes = source.str();
    if (bytes.size() < 12 || bytes.substr(0, 4) != "EC8A")
        throw Exception("Invalid MM8 appearance state envelope");
    size_t offset = 4;
    const auto version = take(bytes, &offset);
    if (!version || take(bytes, &offset) != 8)
        throw Exception("Invalid MM8 appearance state title or version");
    if (version != 1)
        throw mm8::SessionCompatibilityError("MM8 saved appearances need a newer appearance-state reader");
    if (bytes.size() < headerBytes || bytes.size() > maximumBytes || take(bytes, &offset) != 0)
        throw Exception("Invalid MM8 appearance state flags or size");
    const auto count = take(bytes, &offset);
    if (!count || count > (bytes.size() - offset) / rowBytes)
        throw Exception("Invalid MM8 appearance state count");
    MM8AppearanceState state;
    state.characters.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const auto instanceLength = take(bytes, &offset, 2);
        if (!instanceLength || instanceLength > identityBytes || take(bytes, &offset, 2))
            throw Exception("Invalid MM8 appearance row header");
        auto current = readSlot(bytes, &offset);
        auto previous = readSlot(bytes, &offset);
        MM8AppearanceBinding row;
        row.instanceId = takeText(bytes, &offset, instanceLength);
        for (auto *slot : {&current, &previous})
            if (slot->slot.selection) {
                slot->slot.selection->appearance.id = takeText(bytes, &offset, slot->appearanceLength);
                slot->slot.selection->model.id = takeText(bytes, &offset, slot->modelLength);
            }
        row.current = std::move(current.slot);
        row.previous = std::move(previous.slot);
        state.characters.push_back(std::move(row));
    }
    if (offset != bytes.size())
        throw Exception("MM8 appearance state contains trailing bytes");
    shapeCheck(state);
    *dst = std::move(state);
}

void validateMM8AppearanceBodyBindings(const MM8AppearanceState &state, const MM8ForkContext &instances,
    std::span<const MM8AppearanceBodyBinding> bodies) {
    shapeCheck(state);
    const auto &domain = instances.bindings();
    if (state.characters.size() != domain.size() || bodies.size() != domain.size() || bodies.size() < mm8::kRosterSize)
        throw Exception("MM8 appearance owner does not cover the complete retained body domain");
    auto sorted = std::vector<MM8AppearanceBodyBinding>(bodies.begin(), bodies.end());
    std::ranges::sort(sorted, {}, &MM8AppearanceBodyBinding::instanceId);
    std::set<size_t> indexes;
    for (size_t i = 0; i < sorted.size(); ++i) {
        if (domain[i].instanceId != sorted[i].instanceId || domain[i].rosterIndex >= sorted.size() || !indexes.insert(domain[i].rosterIndex).second)
            throw Exception("MM8 appearance body domain has missing, duplicate or orphan identities");
        shadowCheck(sorted[i].currentFace);
        shadowCheck(sorted[i].previousFace);
    }
    for (const auto &row : state.characters) {
        const auto body = std::ranges::lower_bound(sorted, row.instanceId, {}, &MM8AppearanceBodyBinding::instanceId);
        if (body == sorted.end() || body->instanceId != row.instanceId ||
            body->currentFace != row.current.nativeShadow || body->previousFace != row.previous.nativeShadow)
            throw Exception("MM8 appearance owner differs from its saved current or previous body shadow");
    }
}

bool migrateMM8AppearanceVersions(const mm8::AppearanceCatalog &catalog, MM8AppearanceState *state) {
    bool changed = false;
    for (auto &row : state->characters)
        for (auto *slot : {&row.current, &row.previous}) {
            if (!slot->selection)
                continue;
            auto &selection = *slot->selection;
            const auto *appearance = catalog.findAppearance(selection.appearance.id);
            const auto *model = catalog.findModel(selection.model.id);
            if (!appearance || !model || appearance->identity.nativeShadow != slot->nativeShadow || appearance->model != model->identity ||
                !mm8::acceptsSavedAppearanceVersion(*appearance, selection.appearance.version) ||
                !mm8::acceptsSavedAppearanceVersion(*model, selection.model.version))
                continue;
            const mm8::AppearanceSelection loaded = {*appearance->identity.appearance, model->identity};
            changed |= selection != loaded;
            selection = loaded;
        }
    return changed;
}

void requireMM8AppearanceResources(const MM8AppearanceState &state, const mm8::AppearanceCatalog *catalog) {
    for (const auto &row : state.characters)
        for (const auto *slot : {&row.current, &row.previous}) {
            if (!slot->selection)
                continue;
            const auto &[look, shape] = *slot->selection;
            if (!catalog)
                throw mm8::SessionCompatibilityError("MM8 save needs appearance '{}' version {} for '{}', and no appearance/model provider is loaded",
                                                     look.id, look.version, row.instanceId);
            const auto *appearance = catalog->findAppearance(look.id);
            if (!appearance)
                throw mm8::SessionCompatibilityError("MM8 save needs appearance '{}' version {} for '{}', and no loaded appearance pack defines it",
                                                     look.id, look.version, row.instanceId);
            if (appearance->identity.nativeShadow != slot->nativeShadow) {
                if (acceptanceRed("appearance-refusal"))
                    throw Exception("MM8 save needs appearance '{}' version {} for '{}' on native face {}, and the loaded "
                                    "appearance pack defines it on native face {}", look.id, look.version, row.instanceId,
                                    slot->nativeShadow, appearance->identity.nativeShadow);
                throw mm8::SessionCompatibilityError("MM8 save needs appearance '{}' version {} for '{}' on native face {}, and the loaded "
                                                     "appearance pack defines it on native face {}", look.id, look.version, row.instanceId,
                                                     slot->nativeShadow, appearance->identity.nativeShadow);
            }
            if (!mm8::acceptsSavedAppearanceVersion(*appearance, look.version))
                throw mm8::SessionCompatibilityError("MM8 save needs appearance '{}' version {} for '{}'. The loaded appearance pack has version {}, "
                                                     "which does not accept saves made with version {}", look.id, look.version, row.instanceId,
                                                     appearance->identity.appearance->version, look.version);
            const auto *model = catalog->findModel(shape.id);
            if (!model)
                throw mm8::SessionCompatibilityError("MM8 save needs appearance model '{}' version {} for '{}', and no loaded appearance pack "
                                                     "defines it", shape.id, shape.version, row.instanceId);
            if (!mm8::acceptsSavedAppearanceVersion(*model, shape.version))
                throw mm8::SessionCompatibilityError("MM8 save needs appearance model '{}' version {} for '{}'. The loaded appearance pack has "
                                                     "version {}, which does not accept saves made with version {}", shape.id, shape.version,
                                                     row.instanceId, model->identity.version, shape.version);
            if (appearance->model != model->identity)
                throw mm8::SessionCompatibilityError("MM8 save needs appearance '{}' version {} for '{}' with model '{}' version {}, and the "
                                                     "loaded appearance uses model '{}' version {}", look.id, look.version, row.instanceId,
                                                     shape.id, shape.version, appearance->model.id, appearance->model.version);
            try {
                (void)catalog->resolve({slot->nativeShadow, look});
                (void)catalog->model(shape);
            } catch (const Exception &) {
                throw mm8::SessionCompatibilityError("MM8 saved appearance requires missing or incompatible appearance/model definitions");
            }
        }
}
