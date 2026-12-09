// SPDX-License-Identifier: GPL-2.0-or-later
// Pair a geometry pass's camera with its depth; advance frame history only once.
#pragma once

#include <cmath>

namespace Vulkan {
// An observed 3D projection can outlive a depth-pass boundary, not a frame.
// This evidence is spatial only; it does not authorize temporal reprojection.
struct SpatialProjectionEvidence {
    void Observe(float ratio) {
        if(!std::isfinite(ratio) || ratio<=0.f) return;
        if(aspect>0.f && std::abs(ratio-aspect)>.025f) mixed=true;
        aspect=ratio;
    }
    float Aspect(float current) const { return current>0.f?current:(mixed?0.f:aspect); }
    void Reset() { *this={}; }
private:
    float aspect{};
    bool mixed{};
};
template <typename Camera, typename Depth> class SceneCameraHistory {
public:
    bool BeginPass(Depth next) {
        if (next == depth) return false;
        depth = next;
        has_camera = false;
        return true;
    }
    bool HasCamera() const { return has_camera; }
    bool SetCamera(const Camera& value) {
        if (has_camera) return false;
        camera = value;
        has_camera = true;
        return true;
    }
    bool Commit(Camera& current, Camera& previous) {
        if (committed || !has_camera) return false;
        previous = current;
        current = camera;
        committed = true;
        return true;
    }
    void EndFrame() {
        depth = {};
        has_camera = committed = false;
    }
private:
    Depth depth{};
    Camera camera{};
    bool has_camera = false, committed = false;
};
} // namespace Vulkan
