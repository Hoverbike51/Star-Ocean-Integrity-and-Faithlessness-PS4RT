// SPDX-License-Identifier: GPL-2.0-or-later
// ps4rt: user settings changed at run time from the in-game menu (ps4rt_overlay.h) and kept
// in ps4rt.ini (PS4RT_CONFIG overrides the path). Environment variables override the file at
// start. Readers load the atomics every frame; writers are the menu and Load().

#pragma once


#include <atomic>
#include <cstdint>
#include <string>
#include "ps4rt_output.h"

namespace Ps4RtSettings {

enum Upscaler : int { UpscalerOff = 0, UpscalerFsr3 = 1, UpscalerFsr4 = 2, UpscalerFsr411 = 3,
                      UpscalerTaa = 4, UpscalerDlss = 5, UpscalerFsrSdk24 = 6, UpscalerCount };
/// Temporal HDR providers sharing inputs/placement: source-v07, 4.1.1 and official SDK 2.4.
inline bool IsFsr4(int upscaler) {
    return upscaler == UpscalerFsr4 || upscaler == UpscalerFsr411 || upscaler == UpscalerFsrSdk24;
}
enum Preset : int { NativeAA = 0, Quality, Balanced, Performance, UltraPerformance, PresetCount };
enum DebugView : int { DebugNone = 0, DebugReactive = 1, DebugMotion = 2, DebugViewCount };

/// Live output resolutions: the upscaler's output and the UI host targets.
inline constexpr auto& OutputWidths = Ps4RtOutput::Widths;
inline constexpr auto& OutputHeights = Ps4RtOutput::Heights;
inline constexpr int OutputCount = Ps4RtOutput::Count;
inline constexpr int OutputDefault = 1; ///< 1920x1080, the game's own size

struct Values {
    // Star Ocean-derived native-scene path: this template is intentionally game-adaptable.
    bool native_scene = true;
    // Private, environment-only native 4K experiment; never saved to the user's INI.
    std::atomic<bool> native_4k_test{false};
    bool CompactGraphicsMenu() const { return native_scene; }
    std::atomic<bool> spatial_aa{false}; ///< Final game image AA before spatial upscaling.
    std::atomic<int> upscaler{UpscalerFsr3};
    std::atomic<int> preset{NativeAA};
    // -1 preserves the validated fixed 1080p scene for existing installations.
    std::atomic<int> scene_preset{-1},scene_preset_applied{-1};
    // Independent manual raster height, used only with reconstruction disabled.
    std::atomic<int> native_render_height{1080};
    std::atomic<int> raster_max_width{4096},raster_max_height{4096};
    std::atomic<bool> scene_preset_failed{false};
    std::atomic<bool> sharpen{true};
    std::atomic<float> sharpness{0.3f};
    std::atomic<bool> jitter{true};
    std::atomic<bool> reactive{false};
    std::atomic<bool> object_motion{true};
    std::atomic<float> reactive_scale{1.0f};
    std::atomic<float> reactive_threshold{0.2f};
    std::atomic<float> reactive_max{0.9f};
    std::atomic<int> debug_view{DebugNone};
    std::atomic<bool> show_fps{false};
    /// Performance overlay (ps4rt_perf_stats.h): items shown, font size and background opacity
    /// in percent, position (0 top left, 1 top right, 2 bottom left, 3 bottom right,
    /// 4 top center, 5 bottom center), layout
    /// (0 one line, 1 one item per line). menu_tab: the menu's last tab.
    std::atomic<unsigned> overlay_items{7};
    std::atomic<bool> overlay_gpu_model{true}, overlay_cpu_model{false};
    // Runtime-only successful reconstruction snapshot; never saved as a requested setting.
    std::atomic<unsigned> overlay_reconstruction{0};
    std::atomic<int> overlay_scale{100}, overlay_corner{1}, overlay_opacity{50}, overlay_layout{0};
    std::atomic<int> menu_tab{0};
    // One active trophy volume; the saved theme is only a reset/migration marker.
    std::atomic<int> trophy_volume_percent{65}, trophy_volume_theme{0};
    // Graphics (ps4rt_graphics.h). Live: applied on the next frame.
    std::atomic<int> display_mode{0};
    std::atomic<bool> window_stretch{false};
    std::atomic<bool> vsync{true};
    std::atomic<int> fps_limit{0};
    // Prefer the visually correct path for a fresh Star Ocean user config.
    // A saved opt-in enables asynchronous first-use compilation.
    std::atomic<bool> async_shaders{false};
    std::atomic<bool> fsr1{false};
    std::atomic<bool> rcas{true};
    std::atomic<int> rcas_strength{75};
    /// Set by the presenter: sharpening ran on the last frame (it needs FSR 1 when the game's
    /// image is smaller than the window).
    std::atomic<bool> rcas_applied{false};
    /// Set by the presenter: the game's image and the window it is shown in, in pixels.
    std::atomic<int> image_width{0}, image_height{0}, window_width{0}, window_height{0};
    // Two queued frames smooth GPU-bound delivery at the cost of one extra frame of latency.
    std::atomic<int> frames_queued{2};
    /// Controller vibration strength in percent; 0 turns it off (runtime_pad.c). Live.
    std::atomic<int> vibration{100};
    // Verified native positional follow tuning; 0 retains the game's filter.
    std::atomic<int> camera_follow{0};
    // Preferred exploration character; -1 leaves native control unchanged.
    std::atomic<int> exploration_leader{-1};
    // Native exploration QoL. Disabling returns control to the original game.
    std::atomic<bool> exploration_leader_enabled{true};
    // Startup-only compatibility settings shared with the developer preparation helper.
    std::atomic<int> render_resolution{0};
    std::atomic<int> engine_fps{120};
    std::atomic<bool> deferred_readback{true};
    std::atomic<bool> stale_readback{true};
    /// Ps4RtGraphics::Anisotropies; the samplers read startup_anisotropy.
    std::atomic<int> anisotropy{0};
    int startup_anisotropy = 0;
    /// Developer restart handshake: cleared once the new launch displays the game.
    /// The preparation helper can restore startup options after an unconfirmed restart.
    std::atomic<bool> restart_unconfirmed{false};
    int startup_render_resolution = 0, startup_engine_fps = 120;
    /// Engine rate reported by PS4RT_ENGINE_FPS; distinct from presentation frame limiting.
    std::atomic<int> applied_engine_fps{120};
    bool startup_deferred_readback = true, startup_stale_readback = true;
    // FSR 4 checks (menu): the provider's auto exposure, the jitter sign it is given.
    std::atomic<bool> fsr4_auto_exposure{true};
    std::atomic<bool> fsr4_invert_jitter{false};
    std::atomic<int> active_render_width{1920}, active_render_height{1080};
    std::atomic<int> output_res{OutputDefault}; ///< index into OutputWidths
    std::atomic<int> display_max_width{3840}, display_max_height{2160};
    std::atomic<std::uint64_t> display_window_modes{(1ull<<OutputCount)-1}, display_fullscreen_modes{(1ull<<OutputCount)-1};
    std::atomic<int> output_aspect{Ps4RtOutput::All};
    /// Startup selection for the legacy scene-target path: 0 off, -1 auto, 1 on.
    /// The Cockpit preset path has separate validation and rollback.
    std::atomic<int> live_resolution{0};
    /// Why FSR 4 cannot run (assets, device features), or null. Set by the renderer.
    std::atomic<const char*> fsr4_problem{nullptr};
    /// Scene integration status, separate from provider/device support.
    std::atomic<const char*> temporal_problem{nullptr};
    std::atomic<bool> fsr4_supported{false}, fsr411_supported{false};
    std::atomic<bool> fsr_sdk24_supported{false},fsr_sdk24_configured{false};
    std::atomic<bool> fsr3_configured{false},fsr3_available{true};
    /// DLSS (ps4rt_dlss.dll, NVIDIA RTX) is ready, or why not (null before the device exists).
    std::atomic<bool> dlss_supported{false},dlss_configured{false};
    std::atomic<const char*> dlss_problem{nullptr};

    /// Startup settings for the explicit PS4RT_RENDER_RES compatibility patch only.
    int startup_preset = NativeAA;
    int startup_upscaler = UpscalerFsr3;
    bool startup_object_motion = true;
    int startup_output_res = OutputDefault;
    int startup_live_resolution = 0;
};

Values& Get();

/// Reads the file, then the environment overrides. Called once at start.
void Load();
/// Native-scene provider transition; future ports adapt motion inputs as needed.
void SetSceneUpscaler(int selected, bool object_motion);
/// Checks the loaded choice before the first frame; unsupported FSR 4 uses FSR 3.1.
void ConfigureUpscalerSupport(bool fsr4, bool fsr411);
/// After device creation: DLSS availability; a DLSS setting falls back to FSR 3.1 without it.
void ConfigureDlssSupport(bool available, const char* problem);
void ConfigureFsrSdkSupport(bool available, const char* problem);
void SetFsrSdkProviderName(const std::string& name);
std::string FsrSdkProviderName();
/// Startup-patched scene dimensions require a newly prepared image.
bool FixedRenderSession();
int RenderPreset();
bool ResolutionNeedsRestart();
/// A startup graphics option differs from the one this launch started with.
bool GraphicsNeedRestart();
/// Writes the file (menu changes).
void Save();

/// Render resolution divisor of a preset (1.0 native, 1.5 quality, ...).
float PresetScale(int preset);
const char* PresetName(int preset);
const char* UpscalerName(int upscaler);

} // namespace Ps4RtSettings
