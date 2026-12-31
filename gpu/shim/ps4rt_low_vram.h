// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstdlib>

namespace So5LowVram {
inline constexpr std::uint64_t GiB = 1ull << 30;
inline constexpr bool Recommend(std::uint64_t dedicated_bytes, bool software = false) {
    return !software && dedicated_bytes != 0 && dedicated_bytes < 8 * GiB;
}
inline bool Enabled() {
    static const char* value = std::getenv("SO5_LOW_VRAM");
    return value && value[0] == '1' && value[1] == '\0';
}
inline constexpr int NativeHeight(int requested, bool enabled) {
    return enabled && (requested == 0 || requested > 1080) ? 1080 : requested;
}
struct Thresholds { std::uint64_t trigger, pressure, critical; };
inline constexpr Thresholds CacheThresholds(std::uint64_t budget, bool enabled) {
    return enabled ? Thresholds{budget / 100 * 65, budget / 100 * 80, budget / 100 * 93}
                   : Thresholds{budget / 10 * 7, budget / 100 * 85, budget / 100 * 95};
}
}
