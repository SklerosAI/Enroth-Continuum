#pragma once

#include <array>
#include <string_view>

#include "Engine/MM8/MM8ClassForms.h"

namespace mm8 {

/** Stable MM8 two-form family; native Knight/Champion numbers are wire shadows, never class rules. */
ClassFormIdentity dragoonClass(bool promoted);
bool isDragoonFormId(std::string_view id) noexcept;

/** Copies native Knight stat exchanges, restrictions and traits, then supplies the independent Dragoon career. */
std::array<ClassFormDefinition, 2> dragoonForms(const ClassFormNativeContext &native);

} // namespace mm8
