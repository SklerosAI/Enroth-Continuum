#pragma once

#include <span>
#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8ClassForms.h"

class Blob;
class FileSystem;

namespace mm8 {

inline constexpr std::string_view classFormManifestPath = "mods/mm8/classes.json";

/**
 * Strict version1/game:"mm8" authoring input. Native templates supply copied RULES, independently of wire shadows;
 * they never supply identity or promotion edges. Registered names are required; absent descriptions are empty.
 * With no template every rule/stat/skill field is explicit. With a template, supplied overrides may be sparse.
 * minimumMana is an optional maximum-SP floor with default0, including in earlier complete version1 definitions.
 * All input is bounded to1MiB/depth32; duplicate/unknown keys and unsupported mechanics refuse.
 * Built-ins and authored forms validate as one copied graph. Authored definitions cannot replace reserved built-in IDs,
 * including when the corresponding built-in feature is disabled. Other namespaces retain their previous grammar.
 * The returned catalog owns complete rules and validates all promotion targets. No live provider is enabled here.
 */
ClassFormCatalog parseClassFormCatalog(const Blob &manifest, GameTitle title, const ClassFormNativeContext &native,
    std::span<const ClassFormDefinition> builtins = {});

/** Missing file retains native forms and selected built-ins. Present malformed/oversized/non-file data refuses. */
ClassFormCatalog loadClassFormCatalog(const FileSystem &files, GameTitle title, const ClassFormNativeContext &native,
    std::span<const ClassFormDefinition> builtins = {});

} // namespace mm8
