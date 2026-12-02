#pragma once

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
 * All input is bounded to1MiB/depth32; duplicate/unknown keys and unsupported mechanics refuse.
 * The returned catalog owns complete rules and validates all promotion targets. No live provider is enabled here.
 */
ClassFormCatalog parseClassFormCatalog(const Blob &manifest, GameTitle title, const ClassFormNativeContext &native);

/** Missing file means native-only. Present malformed/oversized/non-file data refuses; IO/process failures propagate. */
ClassFormCatalog loadClassFormCatalog(const FileSystem &files, GameTitle title, const ClassFormNativeContext &native);

} // namespace mm8
