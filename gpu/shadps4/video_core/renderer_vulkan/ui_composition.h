// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace Vulkan::UiComposition {

enum class Background { None, Copy, Temporal };

// A current-frame camera is enough to identify 3D before camera history is
// committed. Proxy validity only chooses the pixel source, never its aspect.
constexpr bool NativeMenuBackground(bool frame_camera,bool tonemapped_scene, bool scene_observed=false) {
    // A later depth pass can invalidate camera recognition within the same frame.
    // Already observed HDR scene geometry must still prevent an early UI snapshot.
    return !frame_camera && !tonemapped_scene && !scene_observed;
}
constexpr bool WideSceneBackground(bool frame_camera,bool matching_scene) {
    // The exact tonemap target is authoritative even when a transition has
    // invalidated temporal camera history. Never reuse last-frame evidence:
    // the caller resets the target at every display boundary.
    (void)frame_camera;
    return matching_scene;
}

inline bool PerspectiveMenuBackground(bool native_gui, bool offscreen_rgba,
                                      bool native_viewport, float frame_aspect,
                                      float output_aspect, bool verified_title) {
    // A real, current-frame wide projection is required. A logo/atlas or a
    // previous frame alone cannot turn a movie or a flat menu into a 3D scene.
    // Gameplay also draws native GUI over a matching projection before tonemapping.
    // Only a draw sampling the verified title atlas may snapshot this early.
    return verified_title && native_gui && offscreen_rgba && native_viewport &&
           std::isfinite(frame_aspect) && std::isfinite(output_aspect) &&
           frame_aspect>0 && output_aspect>0 && std::abs(output_aspect-16.f/9)>.001f &&
           std::abs(frame_aspect-output_aspect)<.025f;
}

inline bool WideDisplayScene(bool frame_camera,float frame_aspect,float output_aspect) {
    // A final scene-copy can bypass the usual tonemap during a zone transition.
    // Route its ACTUAL current-frame wide projection to an output-size display,
    // independently of temporal reconstruction, depth history or a scene snapshot.
    // Missing, previous-frame or 16:9 camera evidence must not stretch a movie.
    return frame_camera&&std::isfinite(frame_aspect)&&std::isfinite(output_aspect)&&
        frame_aspect>0&&output_aspect>0&&std::abs(output_aspect-16.f/9)>.001f&&
        std::abs(frame_aspect-output_aspect)<.025f;
}

// A verified non-16:9 scene copy owns its display route until the next
// frame boundary. Unrelated offscreen targets do not retire that route.
constexpr bool DisplayRouteForAttachment(bool redirect, std::uint64_t owner,
                                         std::uint64_t attachment) {
    return redirect && (!owner || owner == attachment);
}
// Presentation fallback: fail closed on the first transition frame, then fade back in
// only after consecutive fully composed frames at the verified output aspect.
struct TransitionBlackFade {
    static constexpr unsigned Steps=8;
    static constexpr unsigned StableFrames=4;
    // Some loads lose only the final scene target for a few flips before
    // losing projection too. It is still the same outgoing scene.
    static constexpr std::uint64_t RecentStableFrames=8;
    static constexpr std::uint64_t MaxFrames=360;
    std::uint64_t start=0;
    unsigned light=Steps,stable=0;
    constexpr void Advance(bool enabled,bool wide_scene,std::uint64_t frame) {
        if (!enabled || (start && frame-start>=MaxFrames)) {
            *this={};return;
        }
        if (!start) return;
        if (!wide_scene) {
            light=0;stable=0;return;
        }
        if (stable<StableFrames) ++stable;
        if (stable==StableFrames && ++light>=Steps) *this={};
    }
    constexpr bool Begin(bool verified_gap,bool same_extent,std::uint64_t frame,
                         std::uint64_t source) {
        if (!verified_gap || !same_extent || !source || frame<=source || frame-source>RecentStableFrames)
            return false;
        if (!start) {start=frame;light=0;stable=0;}
        return true;
    }
    constexpr float Brightness() const { return float(light)/float(Steps); }
    static constexpr float Present(float brightness,bool wide_output) {
        return brightness<1.0f && !wide_output ? 0.0f : brightness;
    }
};
struct DisplayRoute {bool redirect;unsigned width,height;bool sample_composed;};
constexpr DisplayRoute RouteDisplay(bool composed,bool current_wide_scene,
                                    unsigned composed_width,unsigned composed_height,
                                    unsigned output_width,unsigned output_height) {
    if(composed)return {true,composed_width,composed_height,true};
    return {current_wide_scene,output_width,output_height,false};
}

// UI composition must not require scene depth/camera or an active FSR context.
constexpr Background Choose(bool scaled, bool ui_draw, bool scene_ready, bool fsr_active) {
    if (!scaled || !ui_draw) {
        return Background::None;
    }
    return scene_ready && fsr_active ? Background::Temporal : Background::Copy;
}

inline bool NativeViewport(float width, float height) {
    return std::abs(std::abs(width) - 1920.0f) < 0.5f &&
           std::abs(std::abs(height) - 1080.0f) < 0.5f;
}

// Scaleform draws, including the first stencil/movie pass. A native-size viewport
// alone also matches every fullscreen post pass when guest targets stay at 1080p.
constexpr bool MovieShader(uint64_t hash) {
    return hash == 0x34e8a281 || hash == 0x81d336ce || hash == 0x09957251 ||
           hash == 0x24042a9b || hash == 0xa400228b;
}

inline std::array<float, 2> Scale(uint32_t guest_width, uint32_t guest_height,
                                uint32_t output_width, uint32_t output_height,
                                bool native_coordinates) {
    return {float(output_width) / float(native_coordinates ? 1920 : guest_width),
            float(output_height) / float(native_coordinates ? 1080 : guest_height)};
}

} // namespace Vulkan::UiComposition
