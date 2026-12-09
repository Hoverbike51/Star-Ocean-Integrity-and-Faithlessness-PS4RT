// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>

namespace Vulkan::SceneResolution {
struct Size {
    uint32_t width = 1920, height = 1080;
    bool operator==(const Size&) const = default;
};
inline Size ForPreset(int preset, Size output = {}) {
    // Even dimensions for half-resolution effects; match the preset labels exactly.
    constexpr std::array<double, 5> scales{1.0, 1.5, 1.7, 2.0, 3.0};
    const double scale = scales[std::clamp(preset, 0, 4)];
    return {uint32_t(std::max(1l, std::lround(output.width / scale / 2)) * 2),
            uint32_t(std::max(1l, std::lround(output.height / scale / 2)) * 2)};
}
// Original is 1080 lines, not necessarily a 1920-pixel raster. A confirmed
// non-standard projection still needs matching color/depth proxies with FSR.
constexpr bool UsesTemporalSceneTargets(int preset, bool adjusted_projection) {
    return preset >= 0 || adjusted_projection;
}
constexpr uint32_t Pack(Size size) { return size.width | (size.height << 16); }
constexpr Size Unpack(uint32_t packed) {
    return packed ? Size{packed & 65535u, packed >> 16} : Size{};
}
// A proxy and the guest-size image hold the same logical surface. Native shader reads
// need a resolve after proxy writes; native writes invalidate the cached proxy.
struct Coherence {
    bool valid = false, dirty = false;
    bool raster_written = false; // A native-image fill is not proof of higher-resolution rasterization.
    void ProxyWrite() { valid = dirty = raster_written = true; }
    void CopiedToProxy() { valid = true; dirty = raster_written = false; }
    void Resolved() { dirty = false; }
    void NativeWrite() { valid = dirty = raster_written = false; }
};
// A loading frame can temporarily lack the final color/depth proxies. Do not
// save a different user preset on its first occurrence, but bound the retry.
struct InputReadiness {
    static constexpr unsigned Limit = 120;
    unsigned misses = 0;
    void Reset() { misses = 0; }
    bool Observe(bool ready) {
        if (ready) { Reset(); return true; }
        misses = std::min(misses + 1, Limit);
        return false;
    }
    bool Exhausted() const { return misses >= Limit; }
};
} // namespace Vulkan::SceneResolution
