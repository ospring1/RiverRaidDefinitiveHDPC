// Tiny localization layer. English is the primary language; Brazilian
// Portuguese is built in. Unknown keys fall back to English, then to the key.
// SPDX-License-Identifier: MIT
#pragma once
#include <string>

namespace rr {

void setLanguage(const std::string& code);  // "en" | "pt"
const std::string& language();
const char* tr(const char* key);

} // namespace rr
