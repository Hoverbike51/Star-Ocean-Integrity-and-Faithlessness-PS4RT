#include "so5_texture_mods.h"
#include "so5_achievements.h"
#include "so5_local_trophies.h"
#include "ps4rt_trophy_ui.h"
#include "../../src/runtime_trophy_file.h"
#include "../../src/runtime_cheats.h"
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ps4rt_overlay.h"
#include "ps4rt_portal_fade.h"
#include "ps4rt_version.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#include <filesystem>
#include <windows.h>
#include <shellapi.h>
#include "../../launcher/localization.h"
#include "../../launcher/cheat_catalog.h"

#include <SDL3/SDL.h>
#include "ps4rt_settings.h"
#include "ps4rt_menu_input.h"
#include "ps4rt_menu_sounds.h"
#include "ps4rt_graphics.h"
#include "ps4rt_scene_preset.h"
#include "ps4rt_low_vram.h"
#include "ps4rt_hud_runtime.h"
#include "ps4rt_camera_comfort.h"
#include "ps4rt_exploration_leader.h"
#include "hud_preset_library.h"
#include "ps4rt_ultrawide.h"
#include "ps4rt_window_cursor.h"
#include "ps4rt_perf_stats.h"
#include "ps4rt_technical_overlay.h"

extern "C" void runtime_restart(void); // src/loader.c: restart the native runtime process
#include "common/elf_info.h"
#include "imgui.h"
#include "imgui_internal.h" // RegisterUserTexture (save pictures)
#include "imgui_impl_vulkan.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"


// DejaVu Sans (Cyrillic), embedded (third_party/fonts, Bitstream Vera license).
asm(".section .rdata,\"dr\"\n"
    ".balign 16\n"
    ".global ps4rt_font_ttf\n"
    "ps4rt_font_ttf:\n"
    ".incbin \"" PS4RT_FONT_PATH "\"\n"
    ".global ps4rt_font_ttf_end\n"
    "ps4rt_font_ttf_end:\n"
    ".text\n");
extern "C" const unsigned char ps4rt_font_ttf[];
extern "C" const unsigned char ps4rt_font_ttf_end[];

namespace Ps4RtOverlay {

namespace {

std::mutex imgui_mutex; // the ImGui context: window thread (input) and present thread
bool initialized = false;
std::atomic<bool> menu_open{false};
std::atomic<bool> loading{false};
std::atomic<u32> loading_done{0}, loading_total{0};
std::atomic<u32> background_done{0}, background_total{0};
// A short message in a corner (saved screenshot), shown until notice_until.
std::mutex notice_mutex;
std::string notice_text;
std::atomic<s64> notice_until{0}; // steady_clock milliseconds
Ps4RtTrophyUi::Queue queued_trophies;
bool dirty = false; // settings changed while open: saved on close
bool focus_graphics = false;
Ps4RtMenuInput::Controllers menu_controllers;
Ps4RtMenuSounds::Player menu_sounds;
std::unordered_map<SDL_JoystickID, std::array<int, 2>> menu_stick_directions;
bool cancel_was_editing = false;
bool cockpit_exit_confirmation = false;
int pending_scene_preset=-1;
int requested_tab = -1; // switch on the next frame (L1/R1, Q/E, menu opened)
// The game's text dialog (SetTextEntry), guarded by imgui_mutex.
bool text_entry_active = false;
std::string text_entry_prompt, text_entry_text;
// The game's save list (sceSaveDataDialog): a choice made with the arrows/D-pad.
std::atomic<bool> choice_active{false};
std::string choice_title;
std::vector<std::string> choice_items;
int choice_index = 0;
std::atomic<int> choice_result{-1};
std::atomic<bool> choice_fade_waiting{false};
std::uint64_t choice_fade_ticket = 0, choice_fade_started = 0;
std::uint64_t choice_fade_sequence = 0;
int choice_after_fade = -1;
 // -1 open, -2 cancelled, else the chosen index
// Save pictures: decoded by BeginChoice, made textures on the present thread (null = none).
// Closed lists' textures wait in choice_retired until the backend has destroyed them.
std::vector<Ps4RtPng::Image> choice_pictures;
std::vector<ImTextureData*> choice_textures, choice_retired;
std::atomic<bool> choice_retiring{false};
// Optional per-game art: decoded once, uploaded through the existing ImGui Vulkan texture path.
ImTextureData* menu_art_texture = nullptr;
ImVec2 menu_art_size{};
float base_scale = 1.0f;
ImFont* performance_font = nullptr;
ImFont* completion_bold_font = nullptr;

// Present rate for the FPS counter.
std::chrono::steady_clock::time_point last_present{};
float frame_ms_avg = 0.0f;
Ps4RtPerfStats::FrameHistory frame_history;

void CommitPendingPreset() {
    auto& s=Ps4RtSettings::Get();
    if(s.upscaler==Ps4RtSettings::UpscalerOff) return;
    const auto output=Ps4RtUltrawide::Content(s.output_res);
    pending_scene_preset=Ps4RtScene::ForOutput(pending_scene_preset,output.width,output.height,Ps4RtUltrawide::Enabled());
    if(s.native_scene && s.scene_preset!=pending_scene_preset) {s.scene_preset=pending_scene_preset;dirty=true;}
}

void SetOpen(bool value) {
    if (menu_open.exchange(value) == value) {
        return;
    }
    ImGui::GetIO().MouseDrawCursor = false; // Native Windows cursor while the menu is open.
    // Closed-menu releases are not routed to ImGui. Discard held/queued input
    // across transitions so reopening cannot repeat an old direction or confirm.
    ImGui::GetIO().ClearEventsQueue();
    ImGui::GetIO().ClearInputKeys();
    ImGui::GetIO().ClearInputMouse();
    ImGui::ClosePopupsOverWindow(nullptr, false);
    if (value) {
        pending_scene_preset=Ps4RtSettings::Get().scene_preset;
        requested_tab = Ps4RtSettings::Get().menu_tab;
        focus_graphics = true;
        menu_sounds.Play(Ps4RtMenuSounds::Cue::Confirm);
    } else {
        CommitPendingPreset();
        cockpit_exit_confirmation=false;
        menu_controllers.Release();
        menu_stick_directions.clear();
    }
    if (!value && dirty) {
        dirty = false;
        Ps4RtSettings::Save();
    }
}

ImGuiKey KeyFromSdl(SDL_Keycode key) {
    switch (key) {
    case SDLK_TAB: return ImGuiKey_Tab;
    case SDLK_LEFT: return ImGuiKey_LeftArrow;
    case SDLK_RIGHT: return ImGuiKey_RightArrow;
    case SDLK_UP: return ImGuiKey_UpArrow;
    case SDLK_DOWN: return ImGuiKey_DownArrow;
    case SDLK_PAGEUP: return ImGuiKey_PageUp;
    case SDLK_PAGEDOWN: return ImGuiKey_PageDown;
    case SDLK_HOME: return ImGuiKey_Home;
    case SDLK_END: return ImGuiKey_End;
    case SDLK_DELETE: return ImGuiKey_Delete;
    case SDLK_BACKSPACE: return ImGuiKey_Backspace;
    case SDLK_SPACE: return ImGuiKey_Space;
    case SDLK_RETURN: return ImGuiKey_Enter;
    case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter;
    case SDLK_ESCAPE: return ImGuiKey_Escape;
    case SDLK_Q: return ImGuiKey_Q;
    case SDLK_E: return ImGuiKey_E;
    case SDLK_LCTRL: return ImGuiKey_LeftCtrl;
    case SDLK_RCTRL: return ImGuiKey_RightCtrl;
    case SDLK_LSHIFT: return ImGuiKey_LeftShift;
    case SDLK_RSHIFT: return ImGuiKey_RightShift;
    case SDLK_LALT: return ImGuiKey_LeftAlt;
    case SDLK_RALT: return ImGuiKey_RightAlt;
    default: return ImGuiKey_None;
    }
}

ImGuiKey KeyFromGamepad(u8 button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return ImGuiKey_GamepadFaceDown;
    case SDL_GAMEPAD_BUTTON_EAST: return ImGuiKey_GamepadFaceRight;
    case SDL_GAMEPAD_BUTTON_WEST: return ImGuiKey_GamepadFaceLeft;
    case SDL_GAMEPAD_BUTTON_NORTH: return ImGuiKey_GamepadFaceUp;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return ImGuiKey_GamepadDpadUp;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return ImGuiKey_GamepadDpadDown;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return ImGuiKey_GamepadDpadLeft;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return ImGuiKey_GamepadDpadRight;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ImGuiKey_GamepadL1;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ImGuiKey_GamepadR1;
    case SDL_GAMEPAD_BUTTON_START: return ImGuiKey_GamepadStart;
    case SDL_GAMEPAD_BUTTON_BACK: return ImGuiKey_GamepadBack;
    default: return ImGuiKey_None;
    }
}

float PixelDensity(SDL_WindowID id) {
    SDL_Window* window = SDL_GetWindowFromID(id);
    const float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
    return density > 0.0f ? density : 1.0f;
}

// Marks the settings dirty when a widget changed them.
template <typename T>
void Store(std::atomic<T>& target, T value, bool changed) {
    if (changed) {
        target = value;
        dirty = true;
    }
}

void Checkbox(const char* label, std::atomic<bool>& value) {
    bool v = value;
    const bool changed = ImGui::Checkbox(label, &v);
    Store(value, v, changed);
}

// A combo over `count` labels storing an index or a value from `values`.
void Choice(const char* label, std::atomic<int>& target, const char* const* labels, const int* values,
            int count) {
    int current = 0;
    for (int i = 0; i < count; ++i) {
        if ((values ? values[i] : i) == target.load()) current = i;
    }
    if (ImGui::Combo(label, &current, labels, count)) {
        Store(target, values ? values[current] : current, true);
    }
}

// Controller button names in the help text follow PS4RT_GLYPHS (the launch preparation path sets xbox or nintendo when
// the glyph feature is on); unset is PlayStation. Read once: the environment is fixed for a run.
static const char* PadText(const char* playstation, const char* xbox, const char* nintendo) {
    static const char* style = std::getenv("PS4RT_GLYPHS");
    if (!style) return playstation;
    return !std::strcmp(style, "xbox") ? xbox : !std::strcmp(style, "nintendo") ? nintendo : playstation;
}

// The note for the item under the mouse or the gamepad/keyboard focus, shown in the footer.
const char* footer_help = nullptr;

void Help(const char* text) {
    if (text && (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused())) {
        footer_help = text;
    }
}

// Two-column rows: the name on the left, the control on the right.
bool BeginRows(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) {
        return false;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.52f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.48f);
    return true;
}

void Row(const char* label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s", label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushID(label);
}

void CheckRow(const char* label, std::atomic<bool>& value, const char* help = nullptr) {
    Row(label);
    Checkbox("##value", value);
    Help(help);
    ImGui::PopID();
}

void ChoiceRow(const char* label, std::atomic<int>& target, const char* const* labels, const int* values,
               int count, const char* help = nullptr) {
    Row(label);
    Choice("##value", target, labels, values, count);
    Help(help);
    ImGui::PopID();
}

void InfoRow(const char* label, const char* text) {
    Row(label);
    ImGui::TextDisabled("%s", text);
    ImGui::PopID();
}

void SliderRow(const char* label, std::atomic<int>& value, int lo, int hi, const char* format, const char* help) {
    Row(label);
    int v = value;
    if (ImGui::SliderInt("##value", &v, lo, hi, format, ImGuiSliderFlags_AlwaysClamp)) {
        Store(value, std::clamp(v, lo, hi), true);
    }
    Help(help);
    ImGui::PopID();
}

const char* UpscalerLabel(int upscaler) {
    switch (upscaler) {
    case Ps4RtSettings::UpscalerFsr3: return "AMD FSR 3.1.5";
    case Ps4RtSettings::UpscalerFsr4: return "AMD FSR 4 v7 (INT8)";
    case Ps4RtSettings::UpscalerFsr411: return "FSR 4.1.1";
    case Ps4RtSettings::UpscalerTaa: return "TAA";
    case Ps4RtSettings::UpscalerDlss: return "DLSS";
    case Ps4RtSettings::UpscalerFsrSdk24: return "AMD FSR 4.1.2";
    default: return "";
    }
}

const Vulkan::Instance* overlay_instance = nullptr; // for the overlay's measurements
unsigned presented_reconstruction = 0; // Under imgui_mutex; follows the presented queued frame.
const char* Tr(const wchar_t* english, const wchar_t* french);

std::string ReconstructionLabel(unsigned state) {
    using namespace Ps4RtSettings;
    const int provider = Ps4RtPerfStats::ReconstructionProvider(state);
    const int preset = Ps4RtPerfStats::ReconstructionPreset(state);
    if (provider == UpscalerOff) return "Native · NO PRESET";
    if (provider == UpscalerDlss && preset == NativeAA) return "DLAA";
    const std::string name = provider==UpscalerFsrSdk24 ? FsrSdkProviderName() : UpscalerLabel(provider);
    if (provider == UpscalerTaa) return name + " · NO PRESET";
    const char* label = preset < 0 ? Tr(L"Original 1080p", L"1080p d’origine") :
        preset == NativeAA ? Tr(L"Native (100%)", L"Natif (100 %)") :
        preset == Quality ? Tr(L"Quality", L"Qualité") :
        preset == Balanced ? Tr(L"Balanced", L"Équilibré") :
        preset == Performance ? Tr(L"Performance preset", L"Performance") :
        Tr(L"Ultra Performance", L"Ultra Performance");
    return name + " · " + label;
}

// The performance overlay's text with the current settings (also the menu's preview).
Ps4RtPerfStats::Sample OverlaySample() {
    namespace P = Ps4RtPerfStats;
    const auto& s = Ps4RtSettings::Get();
    const unsigned items = P::VisibleItems(s.overlay_items, s.overlay_layout);
    if ((items & (P::Gpu | P::Cpu | P::Ram | P::Vram | P::CpuThread)) && overlay_instance) {
        P::Start(*overlay_instance);
    }
    P::Sample sample = P::Latest();
    sample.fps = frame_ms_avg > 0.0f ? 1000.0f / frame_ms_avg : 0.0f;
    sample.frame_ms = frame_ms_avg;
    sample.upscaler = ReconstructionLabel(presented_reconstruction);
    sample.show_gpu_model = s.overlay_gpu_model;
    sample.show_cpu_model = s.overlay_cpu_model;
    sample.version = PS4RT_VERSION_STRING;
    return sample;
}

std::string OverlayText() {
    const auto& s = Ps4RtSettings::Get();
    return Ps4RtPerfStats::Format(OverlaySample(),
        Ps4RtPerfStats::VisibleItems(s.overlay_items,s.overlay_layout),s.overlay_layout == 0);
}

void GameTab() {
    auto& s = Ps4RtSettings::Get();
    ImGui::SeparatorText("Controller");
    if (BeginRows("##controller")) {
        SliderRow("Vibration", s.vibration, 0, 100, "%d%%",
                  "Strength of controller vibration. 0% turns it off.");
        ImGui::EndTable();
    }
}

void CompactGraphics() {
    auto& s = Ps4RtSettings::Get();
    if (BeginRows("##scene_image")) {
        const bool windowed=s.display_mode==Ps4RtGraphics::Windowed;
    const auto monitor_modes=windowed?s.display_window_modes.load():s.display_fullscreen_modes.load();
        const char* aspects[Ps4RtOutput::AspectCount]{}; int aspect_values[Ps4RtOutput::AspectCount]{},aspect_count=0;
        for(int aspect=0;aspect<Ps4RtOutput::AspectCount;++aspect) if(Ps4RtUltrawide::OutputModes(monitor_modes,windowed,aspect)) {
            aspects[aspect_count]=Ps4RtOutput::AspectNames[aspect]; aspect_values[aspect_count++]=aspect;
        }
        if(aspect_count) ChoiceRow("Aspect ratio",s.output_aspect,aspects,aspect_values,aspect_count,
            "Filters output sizes on the current monitor. The scene and HUD retain 16:9 proportions.");
        auto modes=Ps4RtUltrawide::OutputModes(monitor_modes,windowed,s.output_aspect);
    if(!modes) {
        s.output_aspect=Ps4RtOutput::All;
        modes=Ps4RtUltrawide::OutputModes(monitor_modes,windowed,Ps4RtOutput::All);
    }
        const int selected=Ps4RtOutput::Select(s.output_res,modes);
        if(selected>=0 && selected!=s.output_res) { s.output_res=selected; dirty=true; }
        const char* outputs[Ps4RtOutput::Count]{};
        int output_values[Ps4RtOutput::Count]{}, output_count=0;
        for(int candidate:Ps4RtOutput::Order) {
            if(!(modes&(1ull<<candidate))) continue;
            outputs[output_count]=Ps4RtOutput::Names[candidate]; output_values[output_count++]=candidate;
        }
        Row("Output resolution");
        if (focus_graphics) {
            ImGui::SetKeyboardFocusHere();
            focus_graphics = false;
        }
        if(output_count) Choice("##value",s.output_res,outputs,output_values,output_count);
        if(!Ps4RtUltrawide::TemporalAllowed(s.output_res) && s.upscaler!=Ps4RtSettings::UpscalerOff)
            Ps4RtSettings::SetSceneUpscaler(Ps4RtSettings::UpscalerOff,false);
        Help(Ps4RtGraphics::StretchWindow(s.display_mode,s.window_stretch)
                 ? "Output stretched to the window. The game still renders internally at 1080p."
                 : "Original 16:9 proportions fitted to the window. The game still renders internally at 1080p.");
        ImGui::PopID();
        ChoiceRow("Display mode", s.display_mode, Ps4RtGraphics::DisplayModeNames.data(),
                  nullptr, Ps4RtGraphics::DisplayModeCount,
                  "Windowed, borderless window or fullscreen. Applies immediately.");
        static const char* const providers[] = {"Off / Original", "FSR 3.1", "FSR 4 v07"};
        static constexpr int provider_values[] = {Ps4RtSettings::UpscalerOff,
            Ps4RtSettings::UpscalerFsr3, Ps4RtSettings::UpscalerFsr4};
        // Commit the provider together with its required motion/jitter settings.
        std::atomic<int> provider{s.upscaler.load()};
        ChoiceRow("Upscaling / anti-aliasing", provider, providers, provider_values,
                  !Ps4RtUltrawide::TemporalAllowed(s.output_res) ? 1 : s.fsr4_supported ? 3 : 2,
                  "FSR reconstructs the 1080p scene before the HUD. Off uses the original image with ordinary display scaling.");
        if (provider != s.upscaler)
            Ps4RtSettings::SetSceneUpscaler(provider, false);
        const bool temporal = s.upscaler != Ps4RtSettings::UpscalerOff;
        const int output = s.output_res;
        const auto content=Ps4RtUltrawide::Content(output);
        char preset[80]{};
        std::snprintf(preset,sizeof(preset),"Custom %.2fx (1080p input)",float(content.width)/1920);
        InfoRow("Quality preset", !temporal || s.temporal_problem ? "Original (1080p input)" :
            content.width == 1920 && content.height == 1080 ? "Native AA (1080p input)" :
            content.width == 3840 && content.height == 2160 ? "Performance (1080p input)" : preset);
        static const char* const anisotropy_labels[] = {"Game default", "2x", "4x", "8x", "16x"};
        ChoiceRow("Anisotropic filtering", s.anisotropy, anisotropy_labels,
                  Ps4RtGraphics::Anisotropies.data(), int(Ps4RtGraphics::Anisotropies.size()),
                  "Sharpens textures viewed at an angle. Works with FSR. Applies after restarting the game.");
        Row("Sharpening");
        int strength = s.sharpen ? int(s.sharpness * 100.0f + 0.5f) : 0;
        if (ImGui::SliderInt("##value", &strength, 0, 100, "%d%%")) {
            s.sharpness = float(strength) / 100.0f;
            s.sharpen = strength != 0;
            s.rcas = !temporal && strength != 0;
            s.rcas_strength = strength;
            dirty = true;
        }
        Help("Optional sharpening. 0% disables it; larger values can add halos around edges.");
        ImGui::PopID();
        ImGui::EndTable();
    }
    // Ship the user-facing sync/async choice without resurrecting the
    // advanced Performance tab or enabling any experimental hybrid policy.
    ImGui::SeparatorText("Shader compilation");
    if (BeginRows("##scene_shader_mode")) {
        CheckRow("Asynchronous compilation", s.async_shaders,
                 "ON: smoother first-use shader loading, with occasional brief "
                 "visual flickers. OFF: occasional shader-loading stutters, "
                 "with more reliable rendering. Applies live and saves on close.");
        ImGui::EndTable();
    }
    if (s.async_shaders) {
        ImGui::TextDisabled("Async: smoother gameplay; minor visual flickers may occur.");
    } else {
        ImGui::TextDisabled("Sync: occasional shader-loading stutters; fewer visual glitches.");
    }
    {
        ImGui::TextDisabled("Display mode, resolution, FSR and sharpening apply live. Choices save on close.");
        if (s.anisotropy != s.startup_anisotropy)
            ImGui::TextWrapped("Restart the game to apply the selected anisotropic filtering.");
        else
            ImGui::TextDisabled("Anisotropic filtering changes require a game restart.");
        ImGui::TextDisabled("Render scale follows the fixed 1080p game input.");
        if (s.upscaler != Ps4RtSettings::UpscalerOff)
            if (const char* problem = s.temporal_problem.load()) ImGui::TextWrapped("%s", problem);
        if (!s.fsr4_supported) ImGui::TextWrapped("FSR 4 v07 requires GPU features unavailable on this device. FSR 3.1 remains available.");
        if (const char* problem = s.fsr4_problem.load()) ImGui::TextWrapped("%s", problem);
    }
}

void ImageTab() {
    namespace G = Ps4RtGraphics;
    auto& s = Ps4RtSettings::Get();
    ImGui::SeparatorText("Display");
    if (BeginRows("##display")) {
        ChoiceRow("Display mode", s.display_mode, G::DisplayModeNames.data(), nullptr, G::DisplayModeCount,
                  "Windowed, borderless window or exclusive fullscreen.");
        CheckRow("VSync", s.vsync, "Waits for the monitor: no tearing, a little more input delay.");
        ImGui::EndTable();
    }
    const int iw = s.image_width, ih = s.image_height, ww = s.window_width, wh = s.window_height;
    const bool downscaling = iw > ww || ih > wh;
    const bool rcas_blocked = s.rcas && !s.rcas_applied;
    ImGui::SeparatorText("Sharpening");
    if (BeginRows("##scaling")) {
        ImGui::BeginDisabled(rcas_blocked);
        CheckRow("Sharpening (RCAS)", s.rcas,
                 rcas_blocked && downscaling ? "No effect: the game's image is larger than the window."
                 : rcas_blocked              ? "No effect: the game's image is smaller than the window."
                                             : "Sharpens the final image.");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!s.rcas || rcas_blocked);
        SliderRow("Sharpening strength", s.rcas_strength, 0, 100, "%d%%", "How strong the sharpening is.");
        ImGui::EndDisabled();
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Textures (applied on restart)");
    if (BeginRows("##textures")) {
        static const char* const anisotropy_labels[] = {"Game default", "2x", "4x", "8x", "16x"};
        ChoiceRow("Anisotropic filtering", s.anisotropy, anisotropy_labels, G::Anisotropies.data(),
                  int(G::Anisotropies.size()),
                  "Sharper floors and walls seen at an angle. Little cost on most GPUs.");
        ImGui::EndTable();
    }
    ImGui::TextDisabled("F12 saves a screenshot to the user\\screenshots folder.");
    ImGui::SeparatorText("Information");
    if (BeginRows("##image_info")) {
        char text[96];
        std::snprintf(text, sizeof(text), "%d x %d", iw, ih);
        InfoRow("Game image", text);
        std::snprintf(text, sizeof(text), "%d x %d", ww, wh);
        InfoRow("Window", text);
        InfoRow("Sharpening", s.rcas_applied ? "applied" : "not applied");
        ImGui::EndTable();
    }
}

void PerformanceTab() {
    namespace G = Ps4RtGraphics;
    auto& s = Ps4RtSettings::Get();
    ImGui::SeparatorText("Live");
    if (BeginRows("##live")) {
        static const char* const fps_labels[] = {"30", "60", "120", "240", "Unlimited"};
        ChoiceRow("Frame rate limit", s.fps_limit, fps_labels, G::FpsLimits.data(), int(G::FpsLimits.size()),
                  "Caps the frame rate. The engine frame rate (below) is the highest it can go.");
        const int effective = G::EffectiveFps(s.fps_limit, s.applied_engine_fps);
        if (s.fps_limit == 0 || effective < s.fps_limit) {
            char text[48];
            std::snprintf(text, sizeof(text), "%d FPS (engine frame rate)", effective);
            InfoRow("Effective limit", text);
        }
        if (s.applied_engine_fps < s.startup_engine_fps) {
            InfoRow("Engine frame rate", "60 FPS: the frame rate patch is not available for this game build");
        }
        static const char* const queued_labels[] = {"1 (lowest latency)", "2", "Unlimited"};
        ChoiceRow("Frames queued", s.frames_queued, queued_labels, G::FramesQueued.data(),
                  int(G::FramesQueued.size()), "More frames queued: steadier FPS, slower response to input.");
        CheckRow("Compile new shaders in the background", s.async_shaders,
                 "Fewer stutters in new areas; an object or effect may appear a moment later.");
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Applied on restart");
    if (BeginRows("##restart")) {
        static const char* const resolution_labels[] = {"Native (1080p)", "480p", "720p", "1440p", "4K"};
        ChoiceRow("Render resolution", s.render_resolution, resolution_labels, nullptr, int(G::Resolutions.size()),
                  "The resolution the game draws at. Higher is sharper and slower.");
        static const char* const engine_labels[] = {"60 (original)", "120", "240"};
        ChoiceRow("Engine frame rate", s.engine_fps, engine_labels, G::EngineFps.data(), int(G::EngineFps.size()),
                  "The highest frame rate the game itself runs at.");
        CheckRow("Game reads GPU data without waiting", s.stale_readback,
                 "Big FPS gain. Switch it off if lighting or objects look wrong.");
        CheckRow("Deferred GPU readbacks", s.deferred_readback,
                 "Fewer waits for the GPU. Switch it off if textures or shadows look wrong.");
        ImGui::EndTable();
    }
}

void OverlayTab() {
    namespace P = Ps4RtPerfStats;
    auto& s = Ps4RtSettings::Get();
    if (BeginRows("##overlay_on")) {
        CheckRow("Show overlay", s.show_fps, "The performance overlay in a corner of the screen.");
        ImGui::EndTable();
    }
    ImGui::BeginDisabled(!s.show_fps);
    ImGui::SeparatorText("What to show");
    if (ImGui::BeginTable("##overlay_items", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableNextColumn();
        static const char* const names[] = {"FPS", "Frametime", "Upscaler", "GPU (name and use)", "CPU (game)",
                                            "RAM (game / total)", "VRAM (used / available)", "Application version", "Busiest CPU thread"};
        for (unsigned item = 0; item < std::size(names); ++item) {
            const unsigned bit = 1u << item;
            bool on = (s.overlay_items & bit) != 0;
            if (ImGui::Checkbox(names[item], &on)) {
                s.overlay_items = on ? (s.overlay_items | bit) : (s.overlay_items & ~bit);
                dirty = true;
            }
        }
        ImGui::TableNextColumn();
        ImGui::TextDisabled("Preview");
        ImGui::BeginChild("##preview", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::SetWindowFontScale(s.overlay_scale / 100.0f);
        const std::string text = OverlayText();
        ImGui::TextUnformatted(text.empty() ? "(nothing selected)" : text.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::EndChild();
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Appearance");
    if (BeginRows("##appearance")) {
        CheckRow("Show GPU model", s.overlay_gpu_model);
        CheckRow("Show CPU model", s.overlay_cpu_model);
        SliderRow("Font size", s.overlay_scale, 50, 300, "%d%%", "Size of the overlay text.");
        static const char* const corners[] = {"Top left", "Top right", "Bottom left", "Bottom right", "Top center", "Bottom center"};
        ChoiceRow("Position", s.overlay_corner, corners, nullptr, 6, "Where the overlay sits.");
        SliderRow("Background opacity", s.overlay_opacity, 0, 100, "%d%%", "0% is no background.");
        static const char* const layouts[] = {"One line", "One item per line", "Technical"};
        ChoiceRow("Overlay type", s.overlay_layout, layouts, nullptr, 3, "Items side by side or stacked.");
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
    ImGui::SeparatorText("About");
    if (BeginRows("##about")) {
        const auto& elf = Common::ElfInfo::Instance();
        char text[160];
        std::snprintf(text, sizeof(text), "%.*s v%.*s", int(elf.GameSerial().size()), elf.GameSerial().data(),
                      int(elf.AppVer().size()), elf.AppVer().data());
        InfoRow("Game", text);
        const u32 total = background_total;
        if (total) {
            std::snprintf(text, sizeof(text), "loading %u%%", u32(u64(background_done) * 100 / total));
        } else {
            std::snprintf(text, sizeof(text), "ready");
        }
        InfoRow("Shader cache", text);
        ImGui::EndTable();
    }
}

// Startup options changed since this launch (applied by "Apply and restart").
int RestartChanges() {
    const auto& s = Ps4RtSettings::Get();
    return (s.render_resolution != s.startup_render_resolution) + (s.engine_fps != s.startup_engine_fps) +
           (s.deferred_readback != s.startup_deferred_readback) + (s.stale_readback != s.startup_stale_readback) +
           (s.anisotropy != s.startup_anisotropy);
}

// Render game art only within the settings window, below all its controls.
// Retain the original image aspect ratio by center-cropping instead of stretching it.
void DrawMenuArtInWindow() {
    if (!menu_art_texture || menu_art_size.x <= 0.0f || menu_art_size.y <= 0.0f) return;

    const ImVec2 window_pos = ImGui::GetWindowPos();
    const ImVec2 window_size = ImGui::GetWindowSize();
    // Begin() has positioned the cursor below the title bar and within the window padding.
    const ImVec2 area_min = ImGui::GetCursorScreenPos();
    const float margin = 12.0f * base_scale;
    const ImVec2 area_max(window_pos.x + window_size.x - margin,
                          window_pos.y + window_size.y - margin);
    const float width = area_max.x - area_min.x;
    const float height = area_max.y - area_min.y;
    if (width <= 0.0f || height <= 0.0f) return;

    ImVec2 uv0(0.0f, 0.0f), uv1(1.0f, 1.0f);
    const float image_ratio = menu_art_size.x / menu_art_size.y;
    const float panel_ratio = width / height;
    if (image_ratio > panel_ratio) {
        const float crop = (1.0f - panel_ratio / image_ratio) * 0.5f;
        uv0.x = crop;
        uv1.x = 1.0f - crop;
    } else {
        const float crop = (1.0f - image_ratio / panel_ratio) * 0.5f;
        uv0.y = crop;
        uv1.y = 1.0f - crop;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(area_min, area_max, true);
    // The panel is a portrait-backed translucent surface, not a fullscreen takeover.
    draw->AddImage(menu_art_texture->GetTexRef(), area_min, area_max,
                   uv0, uv1, IM_COL32(255, 255, 255, 215));
    draw->AddRectFilled(area_min, area_max, IM_COL32(4, 14, 36, 154));
    // Slightly darker near the settings labels and footer.
    draw->AddRectFilledMultiColor(area_min, area_max,
                                 IM_COL32(3, 10, 30, 88), IM_COL32(4, 18, 47, 30),
                                 IM_COL32(3, 10, 28, 90), IM_COL32(3, 10, 30, 110));
    draw->PopClipRect();
}

const std::wstring& MenuLanguage();
s64 NowMs();
#include "ps4rt_trophy_ui.inc"
#include "ps4rt_cockpit.inc"

void Menu() {
    if(Ps4RtSettings::Get().native_scene) { CockpitMenu(); return; }
    auto& s = Ps4RtSettings::Get();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
                                   viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    // Room for 16:9 artwork while keeping gameplay visible around the window.
    const float target_width = (s.CompactGraphicsMenu() ? 1080.0f : 1120.0f) * base_scale;
    const float target_height = (s.CompactGraphicsMenu() ? 650.0f : 760.0f) * base_scale;
    ImGui::SetNextWindowSize(ImVec2(std::min(target_width, viewport->WorkSize.x * 0.88f),
                                   std::min(target_height, viewport->WorkSize.y * 0.82f)),
                             ImGuiCond_Appearing);
    bool keep_open = true;
    // ps4rt: the game's own title (param.sfo), not a fixed one.
    static const std::string heading = [] {
        const std::string_view title = Common::ElfInfo::Instance().Title();
        return std::string(title.empty() ? "PS4RT" : title) + PadText("  (Insert / R3+L2)", "  (Insert / RS+LT)", "  (Insert / RS+ZL)");
    }();
    if (!ImGui::Begin(heading.c_str(), &keep_open, ImGuiWindowFlags_NoCollapse |
            (s.CompactGraphicsMenu() ? ImGuiWindowFlags_NoResize : 0))) {
        ImGui::End();
        return;
    }
    DrawMenuArtInWindow();
    footer_help = nullptr;
    if (s.CompactGraphicsMenu()) {
        CompactGraphics();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", footer_help ? footer_help :
            PadText("D-pad: navigate. Cross: select. Circle: back.",
                    "D-pad: navigate. A: select. B: back.",
                    "D-pad: navigate. B: select. A: back."));
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Close")) keep_open = false;
        ImGui::SameLine();
        if (ImGui::Button("Exit Game"))
            ImGui::OpenPopup("Exit game?");
        // Confirm explicitly: closing the host process does not save in-game progress.
        if (ImGui::BeginPopupModal("Exit game?", nullptr,
                                  ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("Exit to desktop? Unsaved game progress will be lost.");
            ImGui::Spacing();
            if (ImGui::Button("Cancel") ||
                ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemDefaultFocus();
            ImGui::SameLine();
            if (ImGui::Button("Exit to desktop")) {
                // Use the existing window-close path, not an abrupt renderer-thread exit.
                // Save runtime graphics settings first; this is not an in-game save.
                Ps4RtSettings::Save();
                dirty = false;
                SDL_Event quit{};
                quit.type = SDL_EVENT_QUIT;
                if (SDL_PushEvent(&quit)) {
                    ImGui::CloseCurrentPopup();
                } else {
                    std::fprintf(stderr, "PS4RT: could not queue exit event: %s\n", SDL_GetError());
                }
            }
            ImGui::EndPopup();
        }
        // Circle first cancels a popup or slider; another press closes the panel.
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) &&
            !cancel_was_editing && !ImGui::IsPopupOpen("Exit game?"))
            keep_open = false;
        ImGui::End();
        if (!keep_open) SetOpen(false);
        return;
    }
    constexpr int TabCount = 5;
    if(s.menu_tab>=TabCount) s.menu_tab=0;
    if(requested_tab>=TabCount) requested_tab=0;
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantTextInput) {
        const int step = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_E, false) ? 1
                         : ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false)
                             ? -1
                             : 0;
        if (step) {
            requested_tab = (s.menu_tab + step + TabCount) % TabCount;
        }
    }
    const float footer = ImGui::GetFrameHeightWithSpacing() * 2.0f + ImGui::GetTextLineHeightWithSpacing() * 2.0f;
    if (ImGui::BeginTabBar("##tabs")) {
        const char* const tabs[TabCount] = {"Game", "Image", "Performance", "Overlay", Tr(L"Achievements",L"Succ\u00e8s")};
        for (int tab = 0; tab < TabCount; ++tab) {
            const ImGuiTabItemFlags flags = requested_tab == tab ? ImGuiTabItemFlags_SetSelected : 0;
            if (!ImGui::BeginTabItem(tabs[tab], nullptr, flags)) {
                continue;
            }
            if (s.menu_tab != tab && requested_tab < 0) {
                s.menu_tab = tab;
                dirty = true;
            }
            if (ImGui::BeginChild("##body", ImVec2(0, -footer))) {
                switch (tab) {
                case 0: GameTab(); break;
                case 1: ImageTab(); break;
                case 2: PerformanceTab(); break;
                case 3: OverlayTab(); break;
                default: AchievementsTab(); break;
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (requested_tab >= 0) {
            s.menu_tab = requested_tab;
            dirty = true;
            requested_tab = -1;
        }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", footer_help ? footer_help : PadText("L1 / R1 or Q / E: switch tabs. Settings are saved in ps4rt.ini.", "LB / RB or Q / E: switch tabs. Settings are saved in ps4rt.ini.", "L / R or Q / E: switch tabs. Settings are saved in ps4rt.ini."));
    ImGui::PopTextWrapPos();
    if (const int changes = RestartChanges()) {
        ImGui::TextColored(ImVec4(0.85f, 0.72f, 0.45f, 1.0f), "%d change%s need%s a restart (unsaved progress is lost).",
                           changes, changes == 1 ? "" : "s", changes == 1 ? "s" : "");
        ImGui::SameLine();
        ImGui::BeginDisabled(!std::getenv("PS4RT_RESTART_COMMAND"));
        if (ImGui::Button("Apply and restart")) {
            // The new launch confirms the options once the game shows; the launch preparation path restores the
            // previous ones if it never does (restart_unconfirmed).
            s.restart_unconfirmed = true;
            Ps4RtSettings::Save();
            runtime_restart();
        }
        ImGui::EndDisabled();
    } else {
        ImGui::NewLine();
    }
    const float close_width = ImGui::CalcTextSize("Close").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - close_width);
    if (ImGui::Button("Close")) {
        keep_open = false;
    }
    ImGui::End();
    if (!keep_open) {
        SetOpen(false);
    }
}

// The game's text dialog: what is typed, and how to finish (keyboard or controller).
void TextEntryBox() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
                                   viewport->WorkPos.y + viewport->WorkSize.y * 0.42f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(viewport->WorkSize.x * 0.32f, 0.0f),
                                        ImVec2(viewport->WorkSize.x * 0.8f, FLT_MAX));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::Begin("##text_entry", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(0.85f, 0.72f, 0.45f, 1.0f), "%s", text_entry_prompt.c_str());
    ImGui::Separator();
    ImGui::SetWindowFontScale(1.4f);
    ImGui::Text("%s_", text_entry_text.c_str());
    ImGui::SetWindowFontScale(1.0f);
    ImGui::Separator();
    ImGui::TextDisabled("Keyboard: type, Backspace to erase, Enter = OK, Esc = cancel");
    ImGui::TextDisabled("%s", PadText("Controller: Cross (A) = OK, Circle (B) = cancel", "Controller: A = OK, B = cancel", "Controller: B = OK, A = cancel"));
    ImGui::End();
}

void ChoiceBox() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
                                   viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(viewport->WorkSize.x * 0.36f, 0.0f),
                                        ImVec2(viewport->WorkSize.x * 0.8f, viewport->WorkSize.y * 0.8f));
    ImGui::SetNextWindowBgAlpha(0.94f);
    ImGui::Begin("##choice", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(0.85f, 0.72f, 0.45f, 1.0f), "%s", choice_title.c_str());
    ImGui::Separator();
    // Save pictures are 228x128; rows without one keep the text aligned when others have one.
    const bool pictures = std::any_of(choice_textures.begin(), choice_textures.end(),
                                      [](ImTextureData* tex) { return tex != nullptr; });
    const ImVec2 picture_size(228.0f * base_scale, 128.0f * base_scale);
    for (int i = 0; i < int(choice_items.size()); ++i) {
        const bool selected = i == choice_index;
        ImGui::BeginGroup();
        ImTextureData* tex = i < int(choice_textures.size()) ? choice_textures[i] : nullptr;
        if (tex) {
            ImGui::Image(tex->GetTexRef(), picture_size);
        } else if (pictures) {
            ImGui::Dummy(picture_size);
        }
        if (pictures) {
            ImGui::SameLine();
        }
        if (selected) {
            ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.55f, 1.0f), "> %s", choice_items[i].c_str());
        } else {
            ImGui::Text("  %s", choice_items[i].c_str());
        }
        ImGui::EndGroup();
        if (selected) {
            if (pictures) {
                const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
                const float pad = 3.0f * base_scale;
                ImGui::GetWindowDrawList()->AddRect(ImVec2(min.x - pad, min.y - pad),
                                                    ImVec2(max.x + pad, max.y + pad),
                                                    IM_COL32(255, 230, 140, 255), 0.0f, 0,
                                                    2.0f * base_scale);
            }
            ImGui::SetScrollHereY();
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("%s", PadText("Up/Down or D-pad: choose   Enter or Cross (A): OK   Esc or Circle (B): cancel", "Up/Down or D-pad: choose   Enter or A: OK   Esc or B: cancel", "Up/Down or D-pad: choose   Enter or B: OK   Esc or A: cancel"));
    ImGui::End();
}

void LoadingScreen() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
                                   viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.4f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::Begin("##loading", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    const u32 done = loading_done, total = loading_total;
    ImGui::SetWindowFontScale(1.6f);
    ImGui::TextUnformatted(total ? "Loading shader cache..." : "Preparing graphics...");
    ImGui::SetWindowFontScale(1.0f);
    if (total) {
        char count[64];
        std::snprintf(count, sizeof(count), "%u / %u (%u%%)", done, total,
                      u32(u64(done) * 100 / total));
        ImGui::ProgressBar(float(done) / float(total), ImVec2(-1.0f, 0.0f), count);
    }
    ImGui::TextDisabled("The first start after an update takes longer.");
    ImGui::End();
}

void FpsCounter() {
    const auto& s = Ps4RtSettings::Get();
    const auto sample = OverlaySample();
    if (s.overlay_layout == Ps4RtPerfStats::Technical) {
        Ps4RtTechnicalOverlay::Config cfg;
        cfg.base_scale = base_scale; cfg.scale = s.overlay_scale / 100.f;
        cfg.opacity = s.overlay_opacity / 100.f; cfg.corner = s.overlay_corner;
        cfg.render_width = s.active_render_width; cfg.render_height = s.active_render_height;
        // The first font includes the selected Windows CJK fallback, unlike the Latin monitoring font.
        cfg.font = ImGui::GetIO().Fonts->Fonts[0];
        Ps4RtTechnicalOverlay::Draw(sample, frame_history, cfg,
            [](const wchar_t* en, const wchar_t* fr) { return Tr(en, fr); });
        return;
    }
    const std::string text = Ps4RtPerfStats::Format(sample, s.overlay_items, s.overlay_layout == 0);
    if (text.empty()) return;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float pad = 12.0f * base_scale;
    const auto anchor = Ps4RtPerfStats::PositionAnchor(s.overlay_corner);
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + pad + (viewport->WorkSize.x - 2 * pad) * anchor.x,
                                  viewport->WorkPos.y + pad + (viewport->WorkSize.y - 2 * pad) * anchor.y),
                            ImGuiCond_Always, ImVec2(anchor.x, anchor.y));
    ImGui::SetNextWindowBgAlpha(s.overlay_opacity / 100.0f);
    ImGui::Begin("##fps", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::SetWindowFontScale(1.0f);
    if (performance_font) ImGui::PushFont(performance_font, 18.0f);
    ImGui::SetWindowFontScale(s.overlay_scale / 100.0f);
    ImGui::TextUnformatted(text.c_str());
    if (performance_font) ImGui::PopFont();
    ImGui::End();
}

void BackgroundLoading() {
    const u32 done = background_done, total = std::max(background_total.load(), 1u);
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float pad = 12.0f * base_scale;
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + pad,
                                   viewport->WorkPos.y + viewport->WorkSize.y - pad),
                            ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.35f);
    ImGui::Begin("##background_loading", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextDisabled("Loading shader cache %u%%", u32(u64(done) * 100 / total));
    ImGui::End();
}

s64 NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

bool NoticeActive() {
    return notice_until.load(std::memory_order_relaxed) > NowMs();
}

bool TrophyToastPending() {
    return queued_trophies.Pending();
}

void DrawTrophyToast() {
    TrophyUi::Event completed{-1,false};
    const auto frame=queued_trophies.Tick(NowMs(),!(loading||menu_open||choice_active||text_entry_active),&completed);
    AckTrophy(completed);
    if(!frame)return;
    const auto& entry=*TrophyCatalog()[frame->event.id];
    TrophyUi::Style style=TrophyStyle();
    if(!GradeTexture(entry.grade,false))style=TrophyUi::Style::Generic;
    if(frame->started) {
        TrophyState(true);
        PlayActiveTrophySound(entry.grade=='P');
    }
    const float opacity=TrophyUi::Opacity(*frame);
    const auto* viewport=ImGui::GetMainViewport();
    const float pad=16.f*base_scale;
    const bool legacy=style==TrophyUi::Style::Legacy;
    const float offset=style==TrophyUi::Style::Generic?0.f:(1.f-opacity)*(legacy?90.f:45.f)*base_scale;
    const float width=std::min(400.f*base_scale,std::max(100.f,viewport->WorkSize.x-2.f*pad));
    ImGui::SetNextWindowPos({legacy?viewport->WorkPos.x+pad-offset:viewport->WorkPos.x+viewport->WorkSize.x-pad+offset,
                            viewport->WorkPos.y+pad},ImGuiCond_Always,{legacy?0.f:1.f,0});
    ImGui::SetNextWindowSize({width,0.f});
    ImGui::SetNextWindowBgAlpha(.94f*opacity);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha,opacity);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,(style==TrophyUi::Style::Modern?16.f:legacy?2.f:8.f)*base_scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,legacy?ImVec4(.14f,.15f,.17f,1):ImVec4(.035f,.055f,.085f,1));
    ImGui::PushStyleColor(ImGuiCol_Border,style==TrophyUi::Style::Modern?ImVec4(.60f,.70f,.85f,.72f):TrophyGradeColor(entry.grade));
    ImGui::Begin("##so5-achievement-unlocked",nullptr,ImGuiWindowFlags_NoDecoration |
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings);
    const float icon=std::min(60.f*base_scale,width*.21f);
    if(style==TrophyUi::Style::Generic) {
        DrawGenericTrophy(ImGui::GetCursorScreenPos(),icon,entry.grade);
        ImGui::Dummy({icon,icon});
    } else {
        TrophyIllustration(frame->event.id,entry,true,icon);
        ImGui::SameLine(0,4*base_scale);TrophyGradeIcon(entry.grade,false,icon*.65f);
    }
    ImGui::SameLine();ImGui::BeginGroup();
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(TrophyGradeColor(entry.grade),"%s",Tr(L"Achievement unlocked",L"Succ\u00e8s d\u00e9bloqu\u00e9"));
    ImGui::TextUnformatted(entry.name.c_str());
    ImGui::PopTextWrapPos();ImGui::EndGroup();
    ImGui::End();
    ImGui::PopStyleColor(2);ImGui::PopStyleVar(3);
}

void Notice() {
    std::string text;
    {
        std::scoped_lock lock{notice_mutex};
        text = notice_text;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float pad = 12.0f * base_scale;
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - pad,
                                   viewport->WorkPos.y + viewport->WorkSize.y - pad),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("##notice", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextUnformatted(text.c_str());
    ImGui::End();
}

} // namespace

void ShowNotice(const std::string& text, int milliseconds) {
    {
        std::scoped_lock lock{notice_mutex};
        notice_text = text;
    }
    notice_until.store(NowMs() + milliseconds, std::memory_order_relaxed);
}

void ConfigureMenuAppearance() {
    ImGuiIO& io=ImGui::GetIO();
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 10.0f;
    style.ChildRounding = 7.0f;
    style.PopupRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.ScrollbarRounding = 7.0f;
    style.WindowBorderSize = 1.2f;
    style.FrameBorderSize = 0.7f;
    style.WindowPadding = ImVec2(16.0f, 14.0f);
    style.FramePadding = ImVec2(9.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.025f, 0.065f, 0.10f, 1.0f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.025f, 0.065f, 0.10f, 1.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.025f, 0.055f, 0.13f, 0.94f);
    colors[ImGuiCol_Border] = ImVec4(0.32f, 0.72f, 0.95f, 0.70f);
    colors[ImGuiCol_Text] = ImVec4(0.94f, 0.97f, 1.0f, 1.0f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.65f, 0.76f, 0.86f, 1.0f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.025f, 0.065f, 0.16f, 0.92f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.18f, 0.30f, 0.97f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.08f, 0.18f, 0.30f, 0.85f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.15f, 0.32f, 0.48f, 0.95f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.22f, 0.44f, 0.63f, 0.98f);
    colors[ImGuiCol_Button] = ImVec4(0.09f, 0.23f, 0.37f, 0.94f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.18f, 0.43f, 0.61f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.23f, 0.53f, 0.73f, 1.0f);
    colors[ImGuiCol_Header] = ImVec4(0.10f, 0.28f, 0.43f, 0.85f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.23f, 0.50f, 0.69f, 1.0f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.23f, 0.54f, 0.77f, 1.0f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.67f, 0.94f, 1.0f, 1.0f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.57f, 0.86f, 0.97f, 1.0f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.91f, 0.93f, 0.75f, 1.0f);
    colors[ImGuiCol_Separator] = ImVec4(0.32f, 0.67f, 0.85f, 0.42f);
    colors[ImGuiCol_NavCursor] = ImVec4(0.75f, 0.94f, 1.0f, 1.0f);

    ImFontConfig font_config;
    font_config.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(ps4rt_font_ttf),
                                   int(ps4rt_font_ttf_end - ps4rt_font_ttf), 20.0f, &font_config);
    // Use the player's Windows language fonts for CJK glyphs, without redistributing
    // Microsoft fonts. ImGui's dynamic atlas loads only the glyphs actually displayed.
    const auto& language=MenuLanguage();
    const wchar_t* candidates[4]{};
    if(language==L"简体中文") {candidates[0]=L"msyh.ttc";candidates[1]=L"simsun.ttc";}
    else if(language==L"繁體中文") {candidates[0]=L"msjh.ttc";candidates[1]=L"mingliu.ttc";}
    else if(language==L"한국어") {candidates[0]=L"malgun.ttf";candidates[1]=L"gulim.ttc";}
    else if(language==L"日本語") {candidates[0]=L"YuGothR.ttc";candidates[1]=L"meiryo.ttc";candidates[2]=L"msgothic.ttc";}
    if(candidates[0]) {
        wchar_t windows[MAX_PATH]{};GetWindowsDirectoryW(windows,MAX_PATH);
        bool merged=false;
        for(const auto* name:candidates) {
            if(!name) continue;
            const auto path=std::filesystem::path(windows)/L"Fonts"/name;
            if(!std::filesystem::is_regular_file(path)) continue;
            ImFontConfig fallback;fallback.MergeMode=true;
            if(io.Fonts->AddFontFromFileTTF(path.string().c_str(),20.0f,&fallback)) {merged=true;break;}
        }
        if(!merged) std::fprintf(stderr,"Overlay: Windows CJK font unavailable; install the selected Windows language's supplemental fonts.\n");
    }
    ImFontConfig monitoring;
    monitoring.FontDataOwnedByAtlas=false;
    performance_font=io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(ps4rt_font_ttf),
        int(ps4rt_font_ttf_end-ps4rt_font_ttf),18.0f,&monitoring);
    // The completion label is English in every locale. Use the player's native
    // bold UI font, without bundling or downloading platform font files.
    completion_bold_font=nullptr;
    wchar_t font_windows[MAX_PATH]{};
    const auto windows_length=GetWindowsDirectoryW(font_windows,MAX_PATH);
    if(windows_length && windows_length<MAX_PATH) {
        for(const auto* name:{L"segoeuib.ttf",L"arialbd.ttf"}) {
            const auto path=std::filesystem::path(font_windows)/L"Fonts"/name;
            std::error_code error;
            if(!std::filesystem::is_regular_file(path,error) || error)continue;
            completion_bold_font=io.Fonts->AddFontFromFileTTF(path.string().c_str(),28.f);
            if(completion_bold_font)break;
        }
    }

}

void Init(const Vulkan::Instance& instance, vk::Format format, u32 image_count) {
    std::scoped_lock lock{imgui_mutex};
    if (initialized) {
        return;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // window positions are not kept
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigNavCursorVisibleAlways = true;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.BackendPlatformName = "ps4rt";

    ConfigureMenuAppearance();

    const vk::Instance vk_instance = instance.GetInstance();
    ImGui_ImplVulkan_LoadFunctions(
        instance.ApiVersion(),
        [](const char* name, void* user) {
            return VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr(
                *static_cast<const vk::Instance*>(user), name);
        },
        const_cast<vk::Instance*>(&vk_instance));

    const VkFormat color_format = static_cast<VkFormat>(format);
    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = instance.ApiVersion();
    info.Instance = vk_instance;
    info.PhysicalDevice = instance.GetPhysicalDevice();
    info.Device = instance.GetDevice();
    info.QueueFamily = instance.GetGraphicsQueueFamilyIndex();
    info.Queue = instance.GetGraphicsQueue();
    // Font atlas, save pictures, and at most 82 bounded achievement thumbnails + five rank icons.
    info.DescriptorPoolSize = 256;
    info.MinImageCount = std::max(image_count, 2u);
    info.ImageCount = std::max(image_count, 2u);
    info.UseDynamicRendering = true;
    info.PipelineInfoMain.PipelineRenderingCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &color_format,
    };
    if (!ImGui_ImplVulkan_Init(&info)) {
        std::printf("Overlay: ImGui Vulkan backend init failed\n");
        ImGui::DestroyContext();
        return;
    }
    // Optional art is a single retained texture; the same Vulkan backend also
    // handles the save-dialog PNGs. No per-frame decoding or image upload.
    if (const char* path = std::getenv("PS4RT_OVERLAY_BACKGROUND"); path && *path) {
        Ps4RtPng::Image art;
        if (Ps4RtPng::LoadRgba(path, art) && !art.rgba.empty() &&
            art.width > 0 && art.height > 0 && art.width <= 4096 && art.height <= 4096) {
            menu_art_texture = IM_NEW(ImTextureData)();
            menu_art_texture->Create(ImTextureFormat_RGBA32, art.width, art.height);
            std::memcpy(menu_art_texture->GetPixels(), art.rgba.data(), art.rgba.size());
            ImGui::RegisterUserTexture(menu_art_texture);
            menu_art_size = ImVec2(float(art.width), float(art.height));
            std::printf("Overlay: loaded menu art %dx%d from %s\n", art.width, art.height, path);
        } else {
            std::fprintf(stderr, "Overlay: menu art unavailable or invalid: %s\n", path);
        }
    }
    if(const char* path=std::getenv("SO5_MENU_LOGO");path && *path) {
        Ps4RtPng::Image logo;
        if(Ps4RtPng::LoadRgba(path,logo) && logo.width>0 && logo.height>0 && logo.width<=4096 && logo.height<=4096) {
            menu_logo_texture=IM_NEW(ImTextureData)();
            menu_logo_texture->Create(ImTextureFormat_RGBA32,logo.width,logo.height);
            std::memcpy(menu_logo_texture->GetPixels(),logo.rgba.data(),logo.rgba.size());
            ImGui::RegisterUserTexture(menu_logo_texture);
            menu_logo_size=ImVec2(float(logo.width),float(logo.height));
        }
    }
    const auto trophy_sound_directory=TrophyUtf8(TrophyEnv(L"SO5_TROPHY_SOUND_DIR"));
    menu_sounds.Init(trophy_sound_directory.c_str()); // independent SDL3 stream; failures never prevent opening the menu
    QueuePendingTrophies();
    overlay_instance = &instance;
    initialized = true;
    std::printf("Overlay: menu ready (Insert or R3+L2)\n");
}

void UpdateTextInput(SDL_Window* window) {
    bool want = false;
    {
        std::scoped_lock lock{imgui_mutex};
        want = initialized && menu_open && ImGui::GetIO().WantTextInput;
    }
    if (want != SDL_TextInputActive(window)) {
        if (want) {
            SDL_StartTextInput(window);
        } else {
            SDL_StopTextInput(window);
        }
    }
}

void UpdateCursor(SDL_Window* window) {
    static Ps4RtWindow::MenuCursor cursor;
    const bool open=menu_open.load();
    cursor.Update(window,open);
    if(!open) return;
    std::scoped_lock lock{imgui_mutex};
    if(!initialized) return;
    ImGui::GetIO().MouseDrawCursor=false;
    const auto properties=SDL_GetWindowProperties(window);
    HWND hwnd=static_cast<HWND>(SDL_GetPointerProperty(properties,SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
    POINT point{};RECT client{};
    if(hwnd && GetCursorPos(&point) && ScreenToClient(hwnd,&point) && GetClientRect(hwnd,&client) && client.right>0 && client.bottom>0) {
        const auto size=ImGui::GetIO().DisplaySize;
        ImGui::GetIO().AddMousePosEvent(point.x*size.x/client.right,point.y*size.y/client.bottom);
    }
}

// imgui_mutex held. The backend frees a texture some frames after its last use.
void RetireChoiceTextures() {
    for (ImTextureData* tex : choice_textures) {
        if (tex) {
            tex->WantDestroyNextFrame = true;
            choice_retired.push_back(tex);
        }
    }
    choice_textures.clear();
    choice_pictures.clear();
    choice_retiring = !choice_retired.empty();
}

// imgui_mutex held, before NewFrame: new pictures become textures, destroyed ones are freed.
void UpdateChoiceTextures() {
    if (!choice_pictures.empty()) {
        choice_textures.assign(choice_pictures.size(), nullptr);
        for (size_t i = 0; i < choice_pictures.size(); ++i) {
            const Ps4RtPng::Image& picture = choice_pictures[i];
            if (picture.rgba.empty()) {
                continue;
            }
            ImTextureData* tex = IM_NEW(ImTextureData)();
            tex->Create(ImTextureFormat_RGBA32, picture.width, picture.height);
            std::memcpy(tex->GetPixels(), picture.rgba.data(), picture.rgba.size());
            ImGui::RegisterUserTexture(tex);
            choice_textures[i] = tex;
        }
        choice_pictures.clear();
    }
    std::erase_if(choice_retired, [](ImTextureData* tex) {
        if (tex->Status != ImTextureStatus_Destroyed) {
            return false;
        }
        ImGui::UnregisterUserTexture(tex);
        IM_DELETE(tex);
        return true;
    });
    choice_retiring = !choice_retired.empty();
}

// The save list takes the keys and buttons that move and confirm; the rest stays with the game
// (held neutral by CapturesInput).
bool ArmLoadChoiceFade(int index) {
    using namespace Ps4RtPortalFade;
    const auto now = ClockMs();
    if (choice_title != "Load game" || !Ps4RtUltrawide::live_available ||
        !Ps4RtUltrawide::Enabled() || !(Ps4RtUltrawide::Ratio(Ps4RtUltrawide::session_output.load())>1.8f) ||
        !FreshPreview(now, preview_heartbeat_ms.load(std::memory_order_acquire))) {
        return false;
    }
    // Keep these IDs distinct from the map-transition requests.
    const auto ticket = LoadChoiceTicketBit | ++choice_fade_sequence;
    std::uint64_t empty = 0;
    if (!requested.compare_exchange_strong(empty, ticket, std::memory_order_acq_rel)) return false;
    choice_fade_ticket = ticket;
    choice_fade_started = now;
    choice_after_fade = index;
    choice_fade_waiting.store(true, std::memory_order_release);
    return true;
}

void ClearLoadChoiceFade() {
    auto own_ticket = choice_fade_ticket;
    if (own_ticket) Ps4RtPortalFade::requested.compare_exchange_strong(
        own_ticket, 0, std::memory_order_acq_rel);
    choice_fade_ticket = 0;
    choice_fade_waiting.store(false, std::memory_order_release);
}
bool HandleChoiceEvent(const SDL_Event& event) {
    if (choice_fade_waiting.load(std::memory_order_acquire)) return true;
    int move = 0, finish = 0; // finish: 1 accept, 2 cancel
    if (event.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode key = event.key.key;
        move = key == SDLK_UP || key == SDLK_W ? -1 : key == SDLK_DOWN || key == SDLK_S ? 1 : 0;
        finish = key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE ? 1
                 : key == SDLK_ESCAPE || key == SDLK_BACKSPACE                   ? 2
                                                                                 : 0;
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        const u8 button = event.gbutton.button;
        move = button == SDL_GAMEPAD_BUTTON_DPAD_UP ? -1 : button == SDL_GAMEPAD_BUTTON_DPAD_DOWN ? 1 : 0;
        finish = button == SDL_GAMEPAD_BUTTON_SOUTH ? 1 : button == SDL_GAMEPAD_BUTTON_EAST ? 2 : 0;
    } else {
        return event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP;
    }
    const int count = int(choice_items.size());
    if (move && count) {
        choice_index = (choice_index + move + count) % count;
    }
    if (finish) {
        // Keep the list visible until the renderer has presented black.
        if (finish == 1 && count && ArmLoadChoiceFade(choice_index)) return true;
        choice_result = finish == 1 && count ? choice_index : -2;
        choice_active = false;
        RetireChoiceTextures();
    }
    return true;
}

bool HandleEvent(const SDL_Event& event) {
    std::scoped_lock lock{imgui_mutex};
    if (!initialized) {
        return false;
    }
    if (choice_active && !menu_open) {
        return HandleChoiceEvent(event);
    }
    ImGuiIO& io = ImGui::GetIO();
    const bool is_open = menu_open;
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        const bool down = event.type == SDL_EVENT_KEY_DOWN;
        if (is_open && event.key.key == SDLK_ESCAPE &&
            (cockpit_exit_confirmation || ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId))) {
            // Let Escape cancel the exit confirmation instead of closing the whole panel.
            if (down && !event.key.repeat) menu_sounds.Play(Ps4RtMenuSounds::Cue::Cancel);
            io.AddKeyEvent(ImGuiKey_Escape, down);
            return true;
        }
        if (down && !event.key.repeat &&
            (event.key.key == SDLK_INSERT || (is_open && event.key.key == SDLK_ESCAPE))) {
            if (is_open) menu_sounds.Play(Ps4RtMenuSounds::Cue::Cancel);
            SetOpen(event.key.key == SDLK_INSERT ? !is_open : false);
            return true;
        }
        if (!is_open) {
            return false;
        }
        io.AddKeyEvent(ImGuiMod_Ctrl, (event.key.mod & SDL_KMOD_CTRL) != 0);
        io.AddKeyEvent(ImGuiMod_Shift, (event.key.mod & SDL_KMOD_SHIFT) != 0);
        io.AddKeyEvent(ImGuiMod_Alt, (event.key.mod & SDL_KMOD_ALT) != 0);
        if (const ImGuiKey key = KeyFromSdl(event.key.key); key != ImGuiKey_None) {
            io.AddKeyEvent(key, down);
        }
        if (down && !event.key.repeat) {
            using Cue = Ps4RtMenuSounds::Cue;
            switch (event.key.key) {
            case SDLK_UP: case SDLK_DOWN: case SDLK_LEFT: case SDLK_RIGHT:
            case SDLK_TAB: case SDLK_Q: case SDLK_E:
                menu_sounds.Play(Cue::Navigate); break;
            case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
                menu_sounds.Play(Cue::Confirm); break;
            case SDLK_BACKSPACE:
                menu_sounds.Play(Cue::Cancel); break;
            default: break;
            }
        }
        return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        const bool down = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const u8 button = event.gbutton.button;
        // R3+L2 opens the menu; L3+R3 may be reserved for in-game actions.
        if (button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) {
            if (menu_controllers.RightStick(event.gbutton.which, down)) {
                if (is_open && !menu_controllers.Accept(event.gbutton.which)) return true;
                SetOpen(!is_open);
                if (!is_open) menu_controllers.Focus(event.gbutton.which);
                return true;
            }
        }
        if (!is_open) {
            return false;
        }
        if (!menu_controllers.Accept(event.gbutton.which, down)) return true;
        if (const ImGuiKey key = KeyFromGamepad(button); key != ImGuiKey_None) {
            io.AddKeyEvent(key, down);
        }
        if (down) {
            using Cue = Ps4RtMenuSounds::Cue;
            switch (button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                menu_sounds.Play(Cue::Navigate); break;
            case SDL_GAMEPAD_BUTTON_SOUTH:
                menu_sounds.Play(Cue::Confirm); break;
            case SDL_GAMEPAD_BUTTON_EAST:
                menu_sounds.Play(Cue::Cancel); break;
            default: break;
            }
        }
        return true;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
            if (menu_controllers.Trigger(event.gaxis.which, event.gaxis.value)) {
                if (is_open && !menu_controllers.Accept(event.gaxis.which)) return true;
                SetOpen(!is_open);
                if (!is_open) menu_controllers.Focus(event.gaxis.which);
                return true;
            }
        }
        if (!is_open) return false;
        if ((event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ||
             event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) &&
            menu_controllers.Accept(event.gaxis.which, std::abs(int(event.gaxis.value)) > 9000)) {
            const bool horizontal = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX;
            // One navigation tick per crossing, not on every analog motion event.
            int& previous = menu_stick_directions[event.gaxis.which][horizontal ? 0 : 1];
            const int value = int(event.gaxis.value);
            const int direction = value > 19000 ? 1 : value < -19000 ? -1 :
                                  std::abs(value) < 9000 ? 0 : previous;
            if (direction != 0 && direction != previous)
                menu_sounds.Play(Ps4RtMenuSounds::Cue::Navigate);
            previous = direction;
            const float negative = Ps4RtMenuInput::Axis(event.gaxis.value, false);
            const float positive = Ps4RtMenuInput::Axis(event.gaxis.value, true);
            io.AddKeyAnalogEvent(horizontal ? ImGuiKey_GamepadLStickLeft : ImGuiKey_GamepadLStickUp,
                                 negative > 0.0f, negative);
            io.AddKeyAnalogEvent(horizontal ? ImGuiKey_GamepadLStickRight : ImGuiKey_GamepadLStickDown,
                                 positive > 0.0f, positive);
        }
        return true;
    }
    case SDL_EVENT_GAMEPAD_REMOVED:
        menu_controllers.Remove(event.gdevice.which);
        menu_stick_directions.erase(event.gdevice.which);
        io.ClearInputKeys();
        return is_open;
    case SDL_EVENT_TEXT_INPUT: {
        // Typed characters (Ctrl+click on a slider, a text field): key events alone erase but
        // do not type. SDL sends them while text input is on (UpdateTextInput).
        if (!is_open) {
            return false;
        }
        io.AddInputCharactersUTF8(event.text.text);
        return true;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        if (!is_open) {
            return false;
        }
        const float density = PixelDensity(event.motion.windowID);
        io.AddMousePosEvent(event.motion.x * density, event.motion.y * density);
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (!is_open) {
            return false;
        }
        const int button = event.button.button == SDL_BUTTON_LEFT    ? 0
                           : event.button.button == SDL_BUTTON_RIGHT  ? 1
                           : event.button.button == SDL_BUTTON_MIDDLE ? 2
                                                                      : -1;
        if (button >= 0) {
            io.AddMouseButtonEvent(button, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && button == 0)
                menu_sounds.Play(Ps4RtMenuSounds::Cue::Confirm);
        }
        return true;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (!is_open) {
            return false;
        }
        io.AddMouseWheelEvent(event.wheel.x, event.wheel.y);
        return true;
    default:
        return false;
    }
}

// After "Apply and restart", the new options are kept once the game has shown about ten
// seconds of frames after loading (the launch preparation path restores the previous ones otherwise).
void ConfirmRestart() {
    static u32 frames = 0;
    auto& s = Ps4RtSettings::Get();
    if (!s.restart_unconfirmed || loading || ++frames < 600) {
        return;
    }
    s.restart_unconfirmed = false;
    Ps4RtSettings::Save();
    std::puts("Settings: graphics options confirmed after restart");
}

void SetBackgroundLoading(u32 done, u32 total) {
    background_done = done;
    background_total = total;
}

void SetLoading(bool active, u32 done, u32 total) {
    loading_done = done;
    loading_total = total;
    loading = active;
}

bool Visible() {
    const auto& s = Ps4RtSettings::Get();
    return initialized && (loading || background_total || menu_open || text_entry_active || choice_active ||
                           choice_retiring || s.show_fps || NoticeActive() || TrophyToastPending());
}

bool CapturesInput() {
    return menu_open || text_entry_active || choice_active || choice_fade_waiting;
}

void BeginChoice(const std::string& title, const std::vector<std::string>& items,
                 std::vector<Ps4RtPng::Image> pictures, int focus) {
    std::scoped_lock lock{imgui_mutex};
    RetireChoiceTextures();
    ClearLoadChoiceFade();
    choice_pictures = std::move(pictures);
    choice_pictures.resize(items.size());
    choice_title = title;
    choice_items = items;
    choice_index = focus >= 0 && focus < int(items.size()) ? focus : 0;
    choice_result = -1;
    choice_active = true;
}

int PollChoice() {
    if (!choice_fade_waiting.load(std::memory_order_acquire)) return choice_result;
    // The guest keeps polling its existing dialog, without sleeping or blocking
    // the render thread. A presentation failure falls back to native behavior.
    std::scoped_lock lock{imgui_mutex};
    const auto ticket = choice_fade_ticket;
    const auto ack = Ps4RtPortalFade::acknowledged.load(std::memory_order_acquire);
    if (ticket && Ps4RtPortalFade::DecideLoadChoice(ticket,ack,
            Ps4RtPortalFade::ClockMs()-choice_fade_started) == Ps4RtPortalFade::Release::Run) {
        choice_result = choice_after_fade;
        choice_active = false;
        RetireChoiceTextures();
        ClearLoadChoiceFade();
    }
    return choice_result;
}

void SetTextEntry(bool active, const std::string& prompt, const std::string& text) {
    std::scoped_lock lock{imgui_mutex};
    text_entry_active = active;
    text_entry_prompt = prompt;
    text_entry_text = text;
}

void Render(vk::CommandBuffer cmdbuf, vk::ImageView view, vk::Extent2D extent,
            bool title_screen, unsigned reconstruction_state) {
    // Present interval for the FPS readout (measured also while nothing is drawn).
    const auto now = std::chrono::steady_clock::now();
    const bool have_previous = last_present != std::chrono::steady_clock::time_point{};
    const float ms = std::chrono::duration<float, std::milli>(now - last_present).count();
    last_present = now;
    if (have_previous) frame_history.Add(ms);
    if (ms > 0.0f && ms < 1000.0f) {
        frame_ms_avg = frame_ms_avg == 0.0f ? ms : frame_ms_avg * 0.95f + ms * 0.05f;
    }
    ConfirmRestart();
    if (!Visible() && !title_screen) {
        return;
    }
    std::scoped_lock lock{imgui_mutex};
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(extent.width), float(extent.height));
    presented_reconstruction = reconstruction_state;
    io.DeltaTime = ms > 0.0f && ms < 1000.0f ? ms / 1000.0f : 1.0f / 60.0f;
    // UI scale follows the display height (1080p = 1).
    const float scale = std::max(float(extent.height) / 1080.0f, 0.75f);
    if (std::abs(scale - base_scale) > 0.01f) {
        ImGuiStyle& style = ImGui::GetStyle();
        style.ScaleAllSizes(scale / base_scale);
        style.FontScaleMain = scale;
        base_scale = scale;
    }

    UpdateChoiceTextures();
    ImGui_ImplVulkan_NewFrame();
    cancel_was_editing = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) || ImGui::GetActiveID();
    ImGui::NewFrame();
    if(Ps4RtSettings::Get().scene_preset_failed.exchange(false)) {
        pending_scene_preset=Ps4RtSettings::Get().scene_preset;
        ShowNotice(Tr(L"The preset could not be applied. Safe rendering has been restored.",L"Le preset n’a pas pu être appliqué. Un rendu sûr a été rétabli."),6000);
    }
    if (loading) {
        LoadingScreen();
    }
    if (menu_open) {
        Menu();
        // ImGui produces held-key repeats internally; SDL reports only the initial
        // gamepad button-down. Play each repeat while a D-pad/arrow is held.
        // The Player debounces the first frame against the SDL press cue.
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft, true) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight, true) ||
            ImGui::IsKeyPressed(ImGuiKey_UpArrow, true) ||
            ImGui::IsKeyPressed(ImGuiKey_DownArrow, true) ||
            ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) ||
            ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) {
            menu_sounds.Play(Ps4RtMenuSounds::Cue::Navigate);
        }
    }
    if (Ps4RtSettings::Get().show_fps && !menu_open) {
        FpsCounter();
    }
    if (NoticeActive()) {
        Notice();
    }
    if(TrophyToastPending())DrawTrophyToast();
    if (background_total && !loading && !menu_open) {
        BackgroundLoading();
    }
    if (text_entry_active) {
        TextEntryBox();
    }
    if (choice_active && !menu_open) {
        ChoiceBox();
    }
    if(title_screen && !menu_open && !loading && !choice_active) {
        const std::string version=std::string("Windows v")+PS4RT_DISPLAY_VERSION_STRING;
        const float font=18.0f*scale,margin=24.0f*scale;
        const auto size=ImGui::GetFont()->CalcTextSizeA(font,FLT_MAX,0,version.c_str());
        auto* draw=ImGui::GetForegroundDrawList();
        const ImVec2 pos(io.DisplaySize.x-size.x-margin,io.DisplaySize.y-size.y-margin);
        draw->AddText(ImGui::GetFont(),font,ImVec2(pos.x+scale,pos.y+scale),IM_COL32(0,0,0,220),version.c_str());
        draw->AddText(ImGui::GetFont(),font,pos,IM_COL32(225,240,250,230),version.c_str());
    }
    ImGui::Render();

    const vk::RenderingAttachmentInfo attachment{
        .imageView = view,
        .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .loadOp = vk::AttachmentLoadOp::eLoad,
        .storeOp = vk::AttachmentStoreOp::eStore,
    };
    cmdbuf.beginRendering(vk::RenderingInfo{
        .renderArea = {{0, 0}, extent},
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &attachment,
    });
    {
        // Font atlas uploads submit to the graphics queue themselves.
        std::scoped_lock submit_lock{Vulkan::Scheduler::submit_mutex};
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmdbuf);
    }
    cmdbuf.endRendering();
}

} // namespace Ps4RtOverlay

extern "C" void ps4rtgpu_trophy_unlocked(int32_t id) {
    Ps4RtOverlay::queued_trophies.Push(id,false);
}
extern "C" void ps4rtgpu_trophy_unlocked_imported(int32_t id) {
    Ps4RtOverlay::queued_trophies.Push(id,true);
}
