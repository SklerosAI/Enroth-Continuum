#include "MM8ClassFormState.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/MM8/MM8SessionCompatibility.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr size_t maximumClassFormBytes = 1024 * 1024;
static constexpr size_t classFormHeaderBytes = 20;
static constexpr size_t classFormRowBytes = 16;
static constexpr size_t maximumClassFormIdentityBytes = 128; // Same stable identity contract as MM8ForkContext.

static void requireClassFormTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 class form state requires the MM8 title");
}

static bool classFormIdentityComponent(std::string_view text) {
    return !text.empty() && text.front() >= 'a' && text.front() <= 'z' &&
        std::ranges::all_of(text, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
}

static void requireClassFormIdentity(std::string_view id) {
    const size_t separator = id.find(':');
    if (id.size() > maximumClassFormIdentityBytes || separator == std::string_view::npos || separator != id.rfind(':') ||
        !classFormIdentityComponent(id.substr(0, separator)) || !classFormIdentityComponent(id.substr(separator + 1)))
        throw Exception("MM8 class form state contains a malformed stable identity");
}

static void requireClassFormShadow(int shadow) {
    if (!mm8::engineClass(shadow))
        throw Exception("MM8 class form state has a non-native body shadow");
}

static void validateClassFormShape(const MM8ClassFormState &state) {
    if (state.characters.empty() || state.characters.size() > (maximumClassFormBytes - classFormHeaderBytes) / classFormRowBytes)
        throw Exception("MM8 class form state has an empty or oversized character count");
    std::set<std::string_view> identities;
    size_t byteCount = classFormHeaderBytes;
    for (const auto &character : state.characters) {
        requireClassFormIdentity(character.instanceId);
        requireClassFormShadow(character.nativeShadow);
        if (!identities.insert(character.instanceId).second)
            throw Exception("MM8 class form state has a duplicate retained instance");
        if (character.form) {
            if (!mm8::isValidClassFormRef(*character.form))
                throw Exception("MM8 custom class form has an unversioned or reserved identity");
        }
        const size_t required = classFormRowBytes + character.instanceId.size() + (character.form ? character.form->id.size() : 0);
        if (required > maximumClassFormBytes - byteCount)
            throw Exception("MM8 class form state exceeds its bounded byte size");
        byteCount += required;
    }
}

MM8ClassFormStateContext::MM8ClassFormStateContext(GameTitle title, const MM8ForkContext &instances,
                                                 std::span<const MM8ClassFormBodyBinding> bodies, const mm8::ClassFormCatalog &catalog)
    : _instances(instances.bindings()), _bodies(bodies.begin(), bodies.end()), _catalog(catalog) {
    requireClassFormTitle(title);
    if (_instances.size() < mm8::kRosterSize || _bodies.size() != _instances.size() ||
        _instances.size() > (maximumClassFormBytes - classFormHeaderBytes) / classFormRowBytes)
        throw Exception("MM8 class form context needs a complete retained body domain");
    std::ranges::sort(_bodies, {}, &MM8ClassFormBodyBinding::instanceId);
    std::set<size_t> indexes;
    for (size_t i = 0; i < _instances.size(); ++i) {
        if (_instances[i].rosterIndex >= _instances.size() || !indexes.insert(_instances[i].rosterIndex).second ||
            _bodies[i].instanceId != _instances[i].instanceId)
            throw Exception("MM8 class form context has missing, duplicate or orphan retained bodies");
        requireClassFormShadow(_bodies[i].nativeShadow);
        (void)_catalog.resolve(_bodies[i].nativeShadow);
    }
}

static void appendClassFormWord(std::string *bytes, uint32_t word, size_t width = 4) {
    for (size_t i = 0; i < width; ++i)
        bytes->push_back(static_cast<char>(word >> (8 * i)));
}

static uint32_t takeClassFormWord(std::string_view bytes, size_t *offset, size_t width = 4) {
    if (*offset > bytes.size() || width > bytes.size() - *offset)
        throw Exception("MM8 class form state is truncated");
    uint32_t word = 0;
    for (size_t i = 0; i < width; ++i)
        word |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[(*offset)++])) << (8 * i);
    return word;
}

void encodeMM8ClassFormState(const MM8ClassFormState &state, GameTitle title, Blob *dst) {
    requireClassFormTitle(title);
    validateClassFormShape(state);
    std::string bytes = "EC8L";
    appendClassFormWord(&bytes, 1);
    appendClassFormWord(&bytes, 8);
    appendClassFormWord(&bytes, 0);
    appendClassFormWord(&bytes, static_cast<uint32_t>(state.characters.size()));
    auto characters = state.characters;
    std::ranges::sort(characters, {}, &MM8ClassFormBinding::instanceId);
    for (const auto &character : characters) {
        appendClassFormWord(&bytes, static_cast<uint32_t>(character.instanceId.size()), 2);
        appendClassFormWord(&bytes, character.form ? static_cast<uint32_t>(character.form->id.size()) : 0, 2);
        appendClassFormWord(&bytes, character.form ? character.form->version : 0);
        appendClassFormWord(&bytes, character.nativeShadow);
        appendClassFormWord(&bytes, character.form.has_value());
        bytes += character.instanceId;
        if (character.form)
            bytes += character.form->id;
    }
    *dst = Blob::fromString(std::move(bytes));
}

void decodeMM8ClassFormState(const Blob &source, GameTitle title, MM8ClassFormState *dst) {
    requireClassFormTitle(title);
    const std::string_view bytes = source.str();
    if (bytes.size() < 12 || bytes.substr(0, 4) != "EC8L")
        throw Exception("Invalid MM8 class form state envelope");
    size_t offset = 4;
    const auto version = takeClassFormWord(bytes, &offset);
    if (!version || takeClassFormWord(bytes, &offset) != 8)
        throw Exception("Invalid MM8 class form state version or title");
    if (version != 1)
        throw mm8::SessionCompatibilityError("MM8 saved class owner needs a newer class-state reader");
    if (bytes.size() < classFormHeaderBytes || bytes.size() > maximumClassFormBytes || takeClassFormWord(bytes, &offset) != 0)
        throw Exception("Invalid MM8 class form state flags or framing");
    const uint32_t count = takeClassFormWord(bytes, &offset);
    if (!count || count > (bytes.size() - offset) / classFormRowBytes)
        throw Exception("Invalid MM8 class form state count");
    MM8ClassFormState state;
    state.characters.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t instanceBytes = takeClassFormWord(bytes, &offset, 2);
        const uint32_t formBytes = takeClassFormWord(bytes, &offset, 2);
        const uint32_t version = takeClassFormWord(bytes, &offset);
        const uint32_t shadow = takeClassFormWord(bytes, &offset);
        const uint32_t kind = takeClassFormWord(bytes, &offset);
        if (kind > 1 || shadow > 15 || instanceBytes > maximumClassFormIdentityBytes || formBytes > maximumClassFormIdentityBytes ||
            instanceBytes + formBytes > bytes.size() - offset || (kind == 0 && (formBytes || version)) || (kind == 1 && (!formBytes || !version)))
            throw Exception("Invalid MM8 class form row shape");
        MM8ClassFormBinding row;
        row.instanceId = bytes.substr(offset, instanceBytes);
        offset += instanceBytes;
        row.nativeShadow = static_cast<int>(shadow);
        if (kind == 1)
            row.form = mm8::ClassFormRef{std::string(bytes.substr(offset, formBytes)), version};
        offset += formBytes;
        state.characters.push_back(std::move(row));
    }
    if (offset != bytes.size())
        throw Exception("MM8 class form state contains trailing bytes");
    validateClassFormShape(state);
    *dst = std::move(state);
}

void validateMM8ClassFormBodyBindings(const MM8ClassFormState &state, const MM8ForkContext &instances,
                                     std::span<const MM8ClassFormBodyBinding> bodies) {
    validateClassFormShape(state);
    if (state.characters.size() != instances.bindings().size() || bodies.size() != state.characters.size() ||
        bodies.size() < mm8::kRosterSize)
        throw Exception("MM8 class form owner does not cover every retained instance");
    auto sorted = std::vector<MM8ClassFormBodyBinding>(bodies.begin(), bodies.end());
    std::ranges::sort(sorted, {}, &MM8ClassFormBodyBinding::instanceId);
    std::set<size_t> indexes;
    for (size_t i = 0; i < sorted.size(); ++i) {
        const auto &binding = instances.bindings()[i];
        if (binding.rosterIndex >= sorted.size() || !indexes.insert(binding.rosterIndex).second ||
            sorted[i].instanceId != binding.instanceId)
            throw Exception("MM8 class form body domain has missing, duplicate or orphan retained bodies");
        requireClassFormShadow(sorted[i].nativeShadow);
    }
    for (const auto &row : state.characters) {
        const auto body = std::ranges::lower_bound(sorted, row.instanceId, {}, &MM8ClassFormBodyBinding::instanceId);
        if (body == sorted.end() || body->instanceId != row.instanceId || body->nativeShadow != row.nativeShadow)
            throw Exception("MM8 class form owner has an orphan instance or mismatched native body shadow");
    }
}

bool migrateMM8ClassFormVersions(const mm8::ClassFormCatalog &catalog, MM8ClassFormState *state) {
    bool changed = false;
    for (auto &row : state->characters) {
        if (!row.form)
            continue;
        const auto *loaded = catalog.findRegistered(row.form->id);
        if (!loaded || loaded->identity.nativeShadow != row.nativeShadow || loaded->identity.form == row.form ||
            !mm8::acceptsSavedClassFormVersion(*loaded, row.form->version))
            continue;
        row.form = loaded->identity.form;
        changed = true;
    }
    return changed;
}

void requireMM8ClassFormResources(const MM8ClassFormState &state, const mm8::ClassFormCatalog *catalog) {
    if (!catalog) {
        const auto custom = std::ranges::find_if(state.characters, [](const auto &row) { return row.form.has_value(); });
        if (custom != state.characters.end())
            throw mm8::SessionCompatibilityError("MM8 save needs class form '{}' version {} for '{}', and no class definition provider is loaded",
                                                 custom->form->id, custom->form->version, custom->instanceId);
        throw mm8::SessionCompatibilityError("MM8 saved class owner requires its copied class definition provider");
    }
    for (const auto &row : state.characters) {
        if (row.form) {
            const auto *loaded = catalog->findRegistered(row.form->id);
            if (!loaded)
                throw mm8::SessionCompatibilityError("MM8 save needs class form '{}' version {} for '{}', and no loaded class pack defines it",
                                                     row.form->id, row.form->version, row.instanceId);
            if (loaded->identity.nativeShadow != row.nativeShadow)
                throw mm8::SessionCompatibilityError("MM8 save needs class form '{}' version {} for '{}' on native class {}, and the loaded "
                                                     "class pack defines it on native class {}", row.form->id, row.form->version,
                                                     row.instanceId, row.nativeShadow, loaded->identity.nativeShadow);
            if (!mm8::acceptsSavedClassFormVersion(*loaded, row.form->version))
                throw mm8::SessionCompatibilityError("MM8 save needs class form '{}' version {} for '{}'. The loaded class pack has version {}, "
                                                     "which does not accept saves made with version {}", row.form->id, row.form->version,
                                                     row.instanceId, loaded->identity.form->version, row.form->version);
        }
        try {
            (void)catalog->resolve(row.nativeShadow, row.form);
        } catch (const Exception &) {
            // Shape and actual body agreement have already passed. This is selected content incompatibility.
            throw mm8::SessionCompatibilityError("MM8 saved class identity needs a missing or incompatible class definition");
        }
    }
}

void validateMM8ClassFormState(const MM8ClassFormState &state, const MM8ClassFormStateContext &context) {
    const MM8ForkContext instances(GameTitle::MM8, context.instances());
    validateMM8ClassFormBodyBindings(state, instances, context.bodies());
    for (const auto &row : state.characters)
        (void)context.catalog().resolve(row.nativeShadow, row.form);
}

void readMM8ClassFormOwner(const Blob *bytes, bool required, GameTitle title,
                         const MM8ClassFormStateContext &context, MM8ClassFormState *dst) {
    requireClassFormTitle(title);
    if (required != (bytes != nullptr))
        throw Exception("MM8 class form owner and required capability must appear together");
    MM8ClassFormState state;
    if (required) {
        decodeMM8ClassFormState(*bytes, title, &state);
        validateMM8ClassFormState(state, context);
    }
    *dst = std::move(state);
}
