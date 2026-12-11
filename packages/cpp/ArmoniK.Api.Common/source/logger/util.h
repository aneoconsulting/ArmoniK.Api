#pragma once

#include "utils/string_view.h"
#include <fmt/std.h>

inline fmt::string_view to_fmt(const armonik::api::string_view sv) { return {sv.data(), sv.size()}; }
