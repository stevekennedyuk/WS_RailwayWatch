#pragma once
#include <stdint.h>

namespace railway {
// Set to zero for button/event-only operation; default occasional refresh is 5 minutes.
constexpr uint32_t AutomaticRefreshMs = 5UL * 60UL * 1000UL;
// Coalesce automatic state changes (time, settings, notifications).
// Explicit KEY presses bypass this cooldown, but never interrupt a panel refresh.
constexpr uint32_t StateChangeRefreshMs = 60UL * 1000UL;
}
