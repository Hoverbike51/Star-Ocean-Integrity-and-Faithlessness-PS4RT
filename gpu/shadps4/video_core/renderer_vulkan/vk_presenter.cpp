#include "ps4rt_title_screen.h"
// SPDX-FileCopyrightText: Copyright 2024-2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <chrono>

#include "ps4rt_stream_events.h"
#include "common/debug.h"
#include "common/elf_info.h"
#include "common/io_file.h"
#include "common/path_util.h"
#include "common/singleton.h"
#include "core/debug_state.h"
#include "core/emulator_settings.h"
#include "sdl_window.h"
#include "video_core/buffer_cache/buffer.h"

#include "video_core/renderer_vulkan/vk_platform.h"
#include "ps4rt_overlay.h"
#include "ps4rt_performance_probe.h"
#include "ps4rt_settings.h"
#include "ps4rt_ultrawide.h"
#include "ps4rt_graphics.h"
#include "video_core/renderer_vulkan/vk_temporal_upscaler.h"
#include "video_core/renderer_vulkan/vk_presenter.h"

#include "video_core/renderer_vulkan/vk_warmup_inbox.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#include "video_core/texture_cache/image.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <csetjmp>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <span>
#include <sstream>
#include <system_error>
#include <vector>
#include <vk_mem_alloc.h>
#ifdef MemoryBarrier
#undef MemoryBarrier // ps4rt: winnt.h macro (through fmt), clashes with vk::MemoryBarrier
#endif

namespace Vulkan {

bool CanBlitToSwapchain(const vk::PhysicalDevice physical_device, vk::Format format) {
    const vk::FormatProperties props{physical_device.getFormatProperties(format)};
    return static_cast<bool>(props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eBlitDst);
}

[[nodiscard]] vk::ImageSubresourceLayers MakeImageSubresourceLayers() {
    return vk::ImageSubresourceLayers{
        .aspectMask = vk::ImageAspectFlagBits::eColor,
        .mipLevel = 0,
        .baseArrayLayer = 0,
        .layerCount = 1,
    };
}

[[nodiscard]] vk::ImageBlit MakeImageBlit(s32 frame_width, s32 frame_height, s32 dst_width,
                                          s32 dst_height, s32 offset_x, s32 offset_y) {
    return vk::ImageBlit{
        .srcSubresource = MakeImageSubresourceLayers(),
        .srcOffsets =
            std::array{
                vk::Offset3D{
                    .x = 0,
                    .y = 0,
                    .z = 0,
                },
                vk::Offset3D{
                    .x = frame_width,
                    .y = frame_height,
                    .z = 1,
                },
            },
        .dstSubresource = MakeImageSubresourceLayers(),
        .dstOffsets =
            std::array{
                vk::Offset3D{
                    .x = offset_x,
                    .y = offset_y,
                    .z = 0,
                },
                vk::Offset3D{
                    .x = offset_x + dst_width,
                    .y = offset_y + dst_height,
                    .z = 1,
                },
            },
    };
}

[[nodiscard]] vk::ImageBlit MakeImageBlitStretch(s32 frame_width, s32 frame_height,
                                                 s32 swapchain_width, s32 swapchain_height) {
    return MakeImageBlit(frame_width, frame_height, swapchain_width, swapchain_height, 0, 0);
}

static vk::Rect2D FitImage(s32 frame_width, s32 frame_height, s32 swapchain_width,
                           s32 swapchain_height) {
    float frame_aspect = static_cast<float>(frame_width) / frame_height;
    float swapchain_aspect = static_cast<float>(swapchain_width) / swapchain_height;

    u32 dst_width = swapchain_width;
    u32 dst_height = swapchain_height;

    if (frame_aspect > swapchain_aspect) {
        dst_height = static_cast<s32>(swapchain_width / frame_aspect);
    } else {
        dst_width = static_cast<s32>(swapchain_height * frame_aspect);
    }

    const s32 offset_x = (swapchain_width - dst_width) / 2;
    const s32 offset_y = (swapchain_height - dst_height) / 2;

    return vk::Rect2D{{offset_x, offset_y}, {dst_width, dst_height}};
}

[[nodiscard]] vk::ImageBlit MakeImageBlitFit(s32 frame_width, s32 frame_height, s32 swapchain_width,
                                             s32 swapchain_height) {
    const auto& dst_rect = FitImage(frame_width, frame_height, swapchain_width, swapchain_height);

    return MakeImageBlit(frame_width, frame_height, dst_rect.extent.width, dst_rect.extent.height,
                         dst_rect.offset.x, dst_rect.offset.y);
}

Presenter::Presenter(Frontend::WindowSDL& window_, AmdGpu::Liverpool* liverpool_)
    : window{window_}, liverpool{liverpool_},
      instance{window, EmulatorSettings.GetGpuId(), EmulatorSettings.IsVkValidationEnabled(),
               EmulatorSettings.IsVkCrashDiagnosticEnabled()},
      draw_scheduler{instance, true}, present_scheduler{instance}, flip_scheduler{instance},
      swapchain{instance, window}, runtime{instance, draw_scheduler},
      rasterizer{std::make_unique<Rasterizer>(instance, draw_scheduler, runtime, liverpool)},
      texture_cache{rasterizer->GetTextureCache()} {
    const u32 num_images = swapchain.GetImageCount();
    const vk::Device device = instance.GetDevice();

    // Create presentation frames.
    present_frames.resize(num_images);
    for (u32 i = 0; i < num_images; i++) {
        Frame& frame = present_frames[i];
        frame.id = i;
        auto fence = Check<"create present done fence">(
            device.createFence({.flags = vk::FenceCreateFlagBits::eSignaled}));
        frame.present_done = fence;
        free_queue.push(&frame);
    }

    fsr_pass.Create(device, instance.GetAllocator(), num_images);
    pp_pass.Create(device, swapchain.GetSurfaceFormat().format);
    Ps4RtOverlay::Init(instance, swapchain.GetSurfaceFormat().format, num_images);
    Ps4RtPerformanceProbe::Start(instance, *rasterizer);

    const bool binary_cache = EmulatorSettingsImpl::Flag("PS4RT_PIPELINE_BINARIES", true) &&
                              EmulatorSettings.IsPipelineCacheEnabled();
    const bool capture_only = false;
    const char* background_warmup = std::getenv("PS4RT_BACKGROUND_WARMUP");
    const bool explicit_warmup = background_warmup && *background_warmup == '1';
    const char* one_time_warmup = std::getenv("PS4RT_WARMUP_ONCE");
    auto& pipeline_cache = rasterizer->GetPipelineCache();
    if (one_time_warmup && *one_time_warmup == '1' && pipeline_cache.NeedsOneTimeWarmUp()) {
        std::printf("Pipeline warm-up: preparing the known cache before gameplay\n");
        Ps4RtOverlay::SetLoading(true, 0, 0);
        PresentLoadingFrame();
        auto last = std::chrono::steady_clock::now();
        pipeline_cache.WarmUp([&](u32 done, u32 total) {
            const auto now = std::chrono::steady_clock::now();
            if (now - last < std::chrono::milliseconds(250)) return;
            last = now;
            Ps4RtOverlay::SetLoading(true, done, total);
            PresentLoadingFrame();
        });
        pipeline_cache.MarkOneTimeWarmUpComplete();
        Ps4RtOverlay::SetLoading(false, 0, 0);
        return;
    }
    if (UseOnDemandPipelines(binary_cache, instance.GetPipelineBinaryGlobalKey().keySize != 0,
                            capture_only, explicit_warmup)) {
        pipeline_cache.StartOnDemand();
        return;
    }

    // ps4rt: by default the cached pipelines load while the game runs (a corner note shows the
    // progress). Otherwise rebuilding them takes up to minutes before the first game frame:
    // show what is happening instead of a black window.
    if ((!background_warmup || *background_warmup != '0') &&
        pipeline_cache.StartBackgroundWarmUp()) {
        return;
    }
    Ps4RtOverlay::SetLoading(true, 0, 0);
    PresentLoadingFrame();
    auto last = std::chrono::steady_clock::now();
    pipeline_cache.WarmUp([&](u32 done, u32 total) {
        const auto now = std::chrono::steady_clock::now();
        if (now - last < std::chrono::milliseconds(250)) {
            return;
        }
        last = now;
        Ps4RtOverlay::SetLoading(true, done, total);
        PresentLoadingFrame();
    });
    Ps4RtOverlay::SetLoading(false, 0, 0);

}

Presenter::~Presenter() {

    draw_scheduler.Finish();
    present_scheduler.Finish();
    flip_scheduler.Finish();
    Check(draw_scheduler.CommandBuffer().reset());
    Check(present_scheduler.CommandBuffer().reset());
    Check(flip_scheduler.CommandBuffer().reset());

    const vk::Device device = instance.GetDevice();
    for(auto& slot:lookahead_images) {
        if(slot.frame.image_view)device.destroyImageView(slot.frame.image_view);
        if(slot.frame.image)vmaDestroyImage(instance.GetAllocator(),slot.frame.image,slot.frame.allocation);
    }
    if (portal_preview.image_view) device.destroyImageView(portal_preview.image_view);
    if (portal_preview.image)
        vmaDestroyImage(instance.GetAllocator(),portal_preview.image,portal_preview.allocation);
    for (auto& frame : present_frames) {
        vmaDestroyImage(instance.GetAllocator(), frame.image, frame.allocation);
        device.destroyImageView(frame.image_view);
        device.destroyFence(frame.present_done);
    }
}

bool Presenter::IsVideoOutSurface(const AmdGpu::ColorBuffer& color_buffer) const {
    return std::ranges::find(vo_buffers_addr, color_buffer.Address()) != vo_buffers_addr.cend();
}

void Presenter::RecreateFrame(Frame* frame, u32 width, u32 height) {
    const vk::Device device = instance.GetDevice();
    if (frame->image_view) {
        device.destroyImageView(frame->image_view);
    }
    if (frame->image) {
        vmaDestroyImage(instance.GetAllocator(), frame->image, frame->allocation);
    }

    const vk::Format format = swapchain.GetSurfaceFormat().format;
    const vk::ImageCreateInfo image_info = {
        .flags = vk::ImageCreateFlagBits::eMutableFormat,
        .imageType = vk::ImageType::e2D,
        .format = format,
        .extent = {width, height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = vk::SampleCountFlagBits::e1,
        .usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferDst |
                 vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eSampled,
    };

    const VmaAllocationCreateInfo alloc_info = {
        .flags = VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
        .requiredFlags = 0,
        .preferredFlags = 0,
        .pool = VK_NULL_HANDLE,
        .pUserData = nullptr,
    };

    VkImage unsafe_image{};
    VkImageCreateInfo unsafe_image_info = static_cast<VkImageCreateInfo>(image_info);

    VkResult result = vmaCreateImage(instance.GetAllocator(), &unsafe_image_info, &alloc_info,
                                     &unsafe_image, &frame->allocation, nullptr);
    if (result != VK_SUCCESS) [[unlikely]] {
        LOG_CRITICAL(Render_Vulkan, "Failed allocating texture with error {}",
                     vk::to_string(vk::Result{result}));
        UNREACHABLE();
    }
    frame->image = vk::Image{unsafe_image};
    SetObjectName(device, frame->image, "Frame image #{}", frame->id);

    const vk::ImageViewCreateInfo view_info = {
        .image = frame->image,
        .viewType = vk::ImageViewType::e2D,
        .format = format,
        .subresourceRange{
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    auto view = Check<"create frame image view">(device.createImageView(view_info));
    frame->image_view = view;
    frame->width = width;
    frame->height = height;

    frame->is_hdr = swapchain.GetHDR();
    frame->format = format;
}

Frame* Presenter::PrepareLastFrame() {
    if (last_submit_frame == nullptr) {
        return nullptr;
    }

    Frame* frame = last_submit_frame;

    while (true) {
        vk::Result result = instance.GetDevice().waitForFences(frame->present_done, false,
                                                               std::numeric_limits<u64>::max());
        if (result == vk::Result::eSuccess) {
            break;
        }
        if (result == vk::Result::eTimeout) {
            continue;
        }
        ASSERT_MSG(result != vk::Result::eErrorDeviceLost,
                   "Device lost during waiting for a frame");
    }

    auto& scheduler = flip_scheduler;
    scheduler.EndRendering();
    const auto cmdbuf = scheduler.CommandBuffer();

    const auto frame_subresources = vk::ImageSubresourceRange{
        .aspectMask = vk::ImageAspectFlagBits::eColor,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = VK_REMAINING_ARRAY_LAYERS,
    };

    const auto pre_barrier =
        vk::ImageMemoryBarrier2{.srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                                .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentRead,
                                .dstStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                                .dstAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
                                .oldLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
                                .newLayout = vk::ImageLayout::eGeneral,
                                .image = frame->image,
                                .subresourceRange{frame_subresources}};

    cmdbuf.pipelineBarrier2(vk::DependencyInfo{
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &pre_barrier,
    });

    // Flush frame creation commands.
    frame->ready_semaphore = scheduler.GetWorkSemaphore()->Handle();
    frame->ready_tick = scheduler.CurrentTick();
    SubmitInfo info{};
    scheduler.Flush(info);
    return frame;
}

static vk::Format GetFrameViewFormat(const Libraries::VideoOut::PixelFormat format) {
    switch (format) {
    case Libraries::VideoOut::PixelFormat::A8B8G8R8Srgb:
        return vk::Format::eR8G8B8A8Srgb;
    case Libraries::VideoOut::PixelFormat::A8R8G8B8Srgb:
        return vk::Format::eB8G8R8A8Srgb;
    case Libraries::VideoOut::PixelFormat::A2R10G10B10:
    case Libraries::VideoOut::PixelFormat::A2R10G10B10Srgb:
    case Libraries::VideoOut::PixelFormat::A2R10G10B10Bt2020Pq:
        return vk::Format::eA2R10G10B10UnormPack32;
    default:
        break;
    }
    UNREACHABLE_MSG("Unknown format={}", static_cast<u32>(format));
    return {};
}


static void CopyTransitionFrame(vk::CommandBuffer cmdbuf,const Frame& frame,Frame& destination,
                                vk::ImageLayout source_layout,vk::ImageLayout destination_layout,
                                vk::ImageLayout final_layout) {
    const auto barrier=[](vk::Image image,vk::ImageLayout from,vk::ImageLayout to) {
        return vk::ImageMemoryBarrier2{
            .srcStageMask=vk::PipelineStageFlagBits2::eAllCommands,
            .srcAccessMask=vk::AccessFlagBits2::eMemoryWrite|vk::AccessFlagBits2::eMemoryRead,
            .dstStageMask=vk::PipelineStageFlagBits2::eAllCommands,
            .dstAccessMask=vk::AccessFlagBits2::eMemoryWrite|vk::AccessFlagBits2::eMemoryRead,
            .oldLayout=from,.newLayout=to,
            .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
            .image=image,.subresourceRange={vk::ImageAspectFlagBits::eColor,0,1,0,1}};
    };
    const std::array before{
        barrier(frame.image,source_layout,vk::ImageLayout::eTransferSrcOptimal),
        barrier(destination.image,destination_layout,vk::ImageLayout::eTransferDstOptimal)};
    cmdbuf.pipelineBarrier2({.imageMemoryBarrierCount=2,.pImageMemoryBarriers=before.data()});
    const vk::ImageCopy copy{
        .srcSubresource=MakeImageSubresourceLayers(),.dstSubresource=MakeImageSubresourceLayers(),
        .extent={frame.width,frame.height,1}};
    cmdbuf.copyImage(frame.image,vk::ImageLayout::eTransferSrcOptimal,destination.image,
                     vk::ImageLayout::eTransferDstOptimal,copy);
    const std::array after{
        barrier(frame.image,vk::ImageLayout::eTransferSrcOptimal,source_layout),
        barrier(destination.image,vk::ImageLayout::eTransferDstOptimal,final_layout)};
    cmdbuf.pipelineBarrier2({.imageMemoryBarrierCount=2,.pImageMemoryBarriers=after.data()});
}

void Presenter::RetainPortalPreview(vk::CommandBuffer cmdbuf,const Frame& frame) {
    CopyTransitionFrame(cmdbuf,frame,portal_preview,vk::ImageLayout::eGeneral,
        portal_preview_valid ? vk::ImageLayout::eShaderReadOnlyOptimal : vk::ImageLayout::eUndefined,
        vk::ImageLayout::eShaderReadOnlyOptimal);
}
void Presenter::PrepareLookAhead(const Frame& frame,int output) {
    if (lookahead_output==output && lookahead_images[0].frame.width==frame.width &&
        lookahead_images[0].frame.height==frame.height &&
        lookahead_images[0].frame.format==frame.format) return;
    draw_scheduler.Finish();
    lookahead={};
    for(auto& slot:lookahead_images) {
        if(!slot.frame.image || slot.frame.width!=frame.width || slot.frame.height!=frame.height ||
           slot.frame.format!=frame.format) {
            RecreateFrame(&slot.frame,frame.width,frame.height);
            slot.initialized=false;
        }
    }
    lookahead_output=output;
}
void Presenter::ApplyLookAhead(vk::CommandBuffer cmdbuf,Frame& frame) {
    const auto indices=lookahead.Push();
    auto& write=lookahead_images[indices.store];
    auto& read=lookahead_images[indices.show];
    CopyTransitionFrame(cmdbuf,frame,write.frame,vk::ImageLayout::eGeneral,
        write.initialized ? vk::ImageLayout::eGeneral : vk::ImageLayout::eUndefined,
        vk::ImageLayout::eGeneral);
    write.initialized=true;
    write.frame.reconstruction_state=frame.reconstruction_state;
    if(indices.store!=indices.show) {
        CopyTransitionFrame(cmdbuf,read.frame,frame,vk::ImageLayout::eGeneral,
            vk::ImageLayout::eGeneral,vk::ImageLayout::eGeneral);
        frame.reconstruction_state=read.frame.reconstruction_state;

    }
}
Frame* Presenter::PrepareFrame(const Libraries::VideoOut::BufferAttributeGroup& attribute,
                               VAddr cpu_address) {
    // as raw 32-bit pixels (menus and movies included; the upscaler dumps scene frames only).



    // ps4rt: scaled upscaler presets: the output-size display buffer drawn by the port.
    TemporalUpscaler::Display display{};
    auto& upscaler=rasterizer->GetUpscaler();
    const bool upscaled=upscaler.DisplayOverride(cpu_address,display);
    const bool preview_enabled=Ps4RtUltrawide::live_available &&
                              Ps4RtUltrawide::Enabled() && Ps4RtUltrawide::Ratio(Ps4RtUltrawide::session_output.load())>1.8f;
    const int current_output=Ps4RtUltrawide::session_output.load();
    const auto now_ms=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    const bool preview_ready=portal_preview_valid && portal_preview_output==current_output &&
                             now_ms-portal_preview_ms<=1000;
    if (!preview_enabled || (portal_fade.running && portal_preview_output!=current_output))
        portal_fade={};
    const float scene_brightness=upscaler.TransitionBrightness(upscaled);
    auto fade=preview_enabled ? portal_fade.Update(now_ms,false,
        preview_ready,scene_brightness) : Ps4RtPortalFade::Phase::Result{false,scene_brightness};
    const auto native_pending=Ps4RtPortalFade::requested.load(std::memory_order_acquire);
    std::uint64_t black_ticket=0;
    const bool proven_scene=upscaled && upscaler.VerifiedTransitionSource();
    if (!preview_enabled) {
        deferred_mask={};
    } else if (native_pending || deferred_mask.ticket) {
        const auto mask=deferred_mask.Update(now_ms,native_pending,
            Ps4RtPortalFade::map_epoch.load(std::memory_order_acquire),
            preview_ready,proven_scene,scene_brightness);
        fade={mask.hold,mask.light};
        black_ticket=mask.ack;
        // Never allow the separate fallback fade to restart after this mask.
        portal_fade={};
    }
    const bool title_screen=Ps4RtTitle::ConsumeFrame();
    const bool guarded_mode=preview_enabled;
    const bool transition_pending=portal_fade.running || deferred_mask.ticket;
    const bool protect_handoff=guarded_handoff.Hold(guarded_mode,
        upscaled && !title_screen && !transition_pending && fade.light==1.f,
        proven_scene, preview_ready && now_ms-portal_preview_ms<=100);
    if (protect_handoff) {
        fade={true,fade.light};

    }
    VideoCore::ImageId image_id{};
    if (!upscaled) {
        auto desc = VideoCore::TextureCache::ImageDesc{attribute, cpu_address};
        image_id = texture_cache.FindImage(desc);
        texture_cache.UpdateImage(image_id);
    }

    // Guest-only title/movie frames have no wide scene override. Preserve their
    // raster aspect before the final fit instead of stretching them to 32:9.
    Frame* frame = GetRenderFrame(Ps4RtUltrawide::Enabled() && !upscaled && !fade.hold);
    frame->original_aspect=Ps4RtUltrawide::Enabled() && !upscaled && !fade.hold;
    const bool use_preview=fade.hold && portal_preview.width==frame->width &&
                           portal_preview.height==frame->height && portal_preview.format==frame->format;
    frame->black_portal_ticket=black_ticket;
    frame->force_transition_black=false;
    frame->title_screen=title_screen;
    const bool lookahead_active=preview_enabled &&
        upscaled && !frame->title_screen && !fade.hold && fade.light==1.f &&
        !transition_pending && (!guarded_mode || proven_scene);
    if(lookahead_active) {
        PrepareLookAhead(*frame,current_output);
    } else if(lookahead.filled) {

        lookahead.Reset();
    }
    const bool capture_preview=preview_enabled && !transition_pending && proven_scene &&
        !title_screen && !fade.hold && scene_brightness==1.f && (++portal_preview_skip%3==0 ||
        !portal_preview_valid || portal_preview_output!=current_output);
    if (capture_preview && (!portal_preview.image || portal_preview.width!=frame->width ||
        portal_preview.height!=frame->height || portal_preview.format!=frame->format)) {
        draw_scheduler.Finish();
        RecreateFrame(&portal_preview,frame->width,frame->height);
        portal_preview_valid=false;
    }
    frame->reconstruction_state = !Ps4RtSettings::Get().native_scene || upscaled
        ? Ps4RtSettings::Get().overlay_reconstruction.load() : 0;


    const auto frame_subresources = vk::ImageSubresourceRange{
        .aspectMask = vk::ImageAspectFlagBits::eColor,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = VK_REMAINING_ARRAY_LAYERS,
    };

    const auto pre_barrier = vk::ImageMemoryBarrier2{
        .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentRead,
        .dstStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .dstAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .oldLayout = vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .image = frame->image,
        .subresourceRange{frame_subresources},
    };

    draw_scheduler.EndRendering();
    const auto cmdbuf = draw_scheduler.CommandBuffer();
    cmdbuf.pipelineBarrier2(vk::DependencyInfo{
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &pre_barrier,
    });

    VideoCore::ImageViewInfo view_info{};
    view_info.format = GetFrameViewFormat(attribute.attrib.pixel_format);
    // Exclude alpha from output frame to avoid blending with UI.
    view_info.mapping.a = vk::ComponentSwizzle::eOne;

    vk::ImageView image_view{};
    vk::Extent2D image_size{};
    if (upscaled) {
        const auto device = instance.GetDevice();
        image_view = Check(device.createImageView({
            .image = display.image,
            .viewType = vk::ImageViewType::e2D,
            .format = view_info.format,
            .components = {vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity,
                           vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eOne},
            .subresourceRange = {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1},
        }));
        draw_scheduler.DeferOperation([device, image_view] { device.destroyImageView(image_view); });
        image_size = vk::Extent2D{display.width, display.height};
        const vk::ImageMemoryBarrier2 to_read{
            .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
            .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
            .dstStageMask = vk::PipelineStageFlagBits2::eAllCommands,
            .dstAccessMask = vk::AccessFlagBits2::eShaderRead,
            .oldLayout = vk::ImageLayout::eGeneral,
            .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
            .image = display.image,
            .subresourceRange = {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1},
        };
        cmdbuf.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &to_read});
    } else {
        auto& image = texture_cache.GetImage(image_id);
        
        image_view = *image.FindView(view_info).image_view;
        image_size = vk::Extent2D{image.info.size.width, image.info.size.height};
        runtime.Transit(&image, vk::ImageLayout::eShaderReadOnlyOptimal,
                        vk::PipelineStageFlagBits2::eFragmentShader | vk::PipelineStageFlagBits2::eComputeShader,
                        vk::AccessFlagBits2::eShaderRead);
        runtime.FlushBarriers();
    }
    
    expected_ratio = static_cast<float>(image_size.width) / static_cast<float>(image_size.height);

    // ps4rt: FSR 1, RCAS and its strength come from the in-game menu, every frame.
    const auto& graphics = Ps4RtSettings::Get();
    fsr_settings.enable = graphics.fsr1;
    fsr_settings.use_rcas = graphics.rcas;
    if (graphics.native_scene && graphics.temporal_problem && graphics.sharpen)
        fsr_settings.use_rcas = true; // Native fallback retains the user's sharpening.
    fsr_settings.rcas_attenuation = Ps4RtGraphics::RcasAttenuation(graphics.rcas_strength);
    fsr_settings.anti_aliasing = graphics.spatial_aa;
    fsr_settings.srgb_input =
        attribute.attrib.pixel_format == Libraries::VideoOut::PixelFormat::A2R10G10B10Srgb;
    Ps4RtSettings::Get().image_width = int(image_size.width);
    Ps4RtSettings::Get().image_height = int(image_size.height);
    Ps4RtSettings::Get().window_width = int(frame->width);
    Ps4RtSettings::Get().window_height = int(frame->height);
    // Native-scene profiles sharpen at source resolution before ordinary display scaling.
    const vk::Extent2D filter_size = graphics.CompactGraphicsMenu() && !fsr_settings.enable
        ? image_size : vk::Extent2D{frame->width, frame->height};
    Ps4RtSettings::Get().rcas_applied =
        fsr_settings.use_rcas &&
        Ps4RtGraphics::FsrPassRuns(fsr_settings.enable, true, int(image_size.width), int(image_size.height),
                                  int(filter_size.width), int(filter_size.height));
    image_view = fsr_pass.Render(cmdbuf, image_view, image_size, filter_size,
                                 fsr_settings, frame->is_hdr);

    // Vulkan has no sRGB variant of the 10-bit format, so an A2R10G10B10Srgb buffer reaches
    // the post process pass still sRGB encoded and has to be decoded there instead.
    pp_settings.srgb_input =
        attribute.attrib.pixel_format == Libraries::VideoOut::PixelFormat::A2R10G10B10Srgb;
    auto frame_pp=pp_settings;
    frame_pp.transition_brightness=fade.hold && !use_preview ? 0.f :
                                  (!use_preview && !upscaled && portal_fade.running ? 0.f : fade.light);
    if(use_preview) {
        frame_pp.already_processed=1;
        pp_pass.Render(cmdbuf,portal_preview.image_view,{portal_preview.width,portal_preview.height},
                       *frame,frame_pp);
    } else {
        pp_pass.Render(cmdbuf,image_view,image_size,*frame,frame_pp);
    }
    if(lookahead_active && !frame->title_screen) ApplyLookAhead(cmdbuf,*frame);
    if(preview_enabled && frame_pp.transition_brightness<=0.f) {
        frame->force_transition_black=true;

    }
    if(preview_enabled) Ps4RtPortalFade::preview_heartbeat_ms.store(
        (preview_ready || capture_preview) && proven_scene ?
        now_ms : 0,std::memory_order_release);
    if(capture_preview) {
        RetainPortalPreview(cmdbuf,*frame);
        portal_preview_output=current_output;
        portal_preview_ms=now_ms;
        portal_preview_valid=true;
    }
    if (upscaled && graphics.native_scene) {
        // DisplayOverride and later HUD writes use General. Restore it after
        // sampling; a held/repeated display has no intervening draw to do so.
        draw_scheduler.EndRendering();
        const vk::ImageMemoryBarrier2 restore_display{
            .srcStageMask = vk::PipelineStageFlagBits2::eFragmentShader |
                            vk::PipelineStageFlagBits2::eComputeShader,
            .srcAccessMask = vk::AccessFlagBits2::eShaderRead,
            .dstStageMask = vk::PipelineStageFlagBits2::eAllCommands,
            .dstAccessMask = vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite,
            .oldLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
            .newLayout = vk::ImageLayout::eGeneral,
            .image = display.image,
            .subresourceRange = {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1},
        };
        cmdbuf.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &restore_display});
    }
    
    
    

    // Flush frame creation commands.
    frame->ready_semaphore = draw_scheduler.GetWorkSemaphore()->Handle();
    frame->ready_tick = draw_scheduler.CurrentTick();
    SubmitInfo info{};
    draw_scheduler.Flush(info);

    // ps4rt: the GPU command thread runs at most PS4RT_FRAMES_AHEAD (default 2) guest frames
    // ahead of the GPU: it waits here for the frame that many flips back. When the GPU is the
    // bottleneck it finishes frames at an even rate; without this bound the command thread ran
    // ahead and then blocked wherever a resource ran out, so flips (and the guest's frame
    // timing) came in bursts: 12.5/25 ms alternation at 80 FPS. 0 turns it off.
    // The in-game menu changes it live (Ps4RtSettings::frames_queued; PS4RT_FRAMES_AHEAD at start).
    const u32 frames_ahead = u32(std::max(0, Ps4RtSettings::Get().frames_queued.load()));
    if (!frames_ahead) {
        recent_frame_ticks.clear();
    } else {
        recent_frame_ticks.push_back(frame->ready_tick);
        while (recent_frame_ticks.size() > frames_ahead) {
            const u64 tick = recent_frame_ticks.front();
            recent_frame_ticks.pop_front();
            if (recent_frame_ticks.size() == frames_ahead) {
                draw_scheduler.Wait(tick);
            }
        }
    }
    return frame;
}

Frame* Presenter::PrepareBlankFrame(bool present_thread) {
    // Request a free presentation frame.
    Frame* frame = GetRenderFrame();
    frame->original_aspect=false;
    frame->force_transition_black=false;
    frame->black_portal_ticket=0;
    frame->reconstruction_state=0;
    frame->title_screen=Ps4RtTitle::ConsumeFrame();

    auto& scheduler = present_thread ? present_scheduler : draw_scheduler;

    scheduler.EndRendering();

    const auto cmdbuf = scheduler.CommandBuffer();

    constexpr vk::ImageSubresourceRange simple_subresource = {
        .aspectMask = vk::ImageAspectFlagBits::eColor,
        .levelCount = 1,
        .layerCount = 1,
    };
    const auto pre_barrier = vk::ImageMemoryBarrier2{
        .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentRead,
        .dstStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .dstAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .oldLayout = vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .image = frame->image,
        .subresourceRange = simple_subresource,
    };

    const auto post_barrier = vk::ImageMemoryBarrier2{
        .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
        .dstAccessMask = vk::AccessFlagBits2::eShaderRead,
        .oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .newLayout = vk::ImageLayout::eGeneral,
        .image = frame->image,
        .subresourceRange = simple_subresource,
    };

    const vk::RenderingAttachmentInfo attachment = {
        .imageView = frame->image_view,
        .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .loadOp = vk::AttachmentLoadOp::eClear,
        .storeOp = vk::AttachmentStoreOp::eStore,
    };
    const vk::RenderingInfo rendering_info = {
        .renderArea =
            {
                .extent = {frame->width, frame->height},
            },
        .layerCount = 1,
        .colorAttachmentCount = 1u,
        .pColorAttachments = &attachment,
    };

    cmdbuf.pipelineBarrier2(vk::DependencyInfo{
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &pre_barrier,
    });

    cmdbuf.beginRendering(rendering_info);
    cmdbuf.endRendering();

    cmdbuf.pipelineBarrier2(vk::DependencyInfo{
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &post_barrier,
    });

    

    // Flush frame creation commands.
    frame->ready_semaphore = scheduler.GetWorkSemaphore()->Handle();
    frame->ready_tick = scheduler.CurrentTick();
    SubmitInfo info{};
    scheduler.Flush(info);
    return frame;
}

void Presenter::PresentLoadingFrame() {
    if (window.GetWidth() == 0 || window.GetHeight() == 0) {
        return;
    }
    swapchain.UpdateVsync();
    if (window.GetWidth() != swapchain.GetWidth() || window.GetHeight() != swapchain.GetHeight()) {
        swapchain.Recreate(window.GetWidth(), window.GetHeight());
    }
    if (!swapchain.AcquireNextImage()) {
        return;
    }
    const vk::Image image = swapchain.Image();
    const vk::Extent2D extent = swapchain.GetExtent();
    const auto cmdbuf = present_scheduler.CommandBuffer();
    const vk::ImageSubresourceRange range{
        .aspectMask = vk::ImageAspectFlagBits::eColor,
        .levelCount = 1,
        .layerCount = VK_REMAINING_ARRAY_LAYERS,
    };
    const auto barrier = [&](vk::ImageLayout from, vk::ImageLayout to, vk::AccessFlags src,
                             vk::AccessFlags dst) {
        cmdbuf.pipelineBarrier(vk::PipelineStageFlagBits::eAllCommands,
                               vk::PipelineStageFlagBits::eAllCommands, {}, {}, {},
                               vk::ImageMemoryBarrier{
                                   .srcAccessMask = src,
                                   .dstAccessMask = dst,
                                   .oldLayout = from,
                                   .newLayout = to,
                                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .image = image,
                                   .subresourceRange = range,
                               });
    };
    barrier(vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal, {},
            vk::AccessFlagBits::eTransferWrite);
    cmdbuf.clearColorImage(image, vk::ImageLayout::eTransferDstOptimal,
                           vk::ClearColorValue{std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}},
                           range);
    barrier(vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eColorAttachmentOptimal,
            vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eColorAttachmentWrite);
    Ps4RtOverlay::Render(cmdbuf, swapchain.ImageView(), extent);
    barrier(vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR,
            vk::AccessFlagBits::eColorAttachmentWrite, {});
    SubmitInfo info{};
    info.AddWait(swapchain.GetImageAcquiredSemaphore());
    info.AddSignal(swapchain.GetPresentReadySemaphore());
    present_scheduler.Flush(info);
    {
        std::scoped_lock submit_lock{Scheduler::submit_mutex};
        swapchain.Present();
    }
    // A few frames a second during start-up: waiting keeps semaphores and the swapchain simple.
    present_scheduler.Finish();
}

void Presenter::Present(Frame* frame, bool is_reusing_frame, bool is_game_frame) {
    const bool capture_performance = Ps4RtPerformanceProbe::Active() && !is_reusing_frame && is_game_frame;
    const auto performance_start = capture_performance ? std::chrono::steady_clock::now()
                                                       : std::chrono::steady_clock::time_point{};
    Ps4RtPerformanceProbe::PresentTiming timing{};
    auto checkpoint = performance_start;
    const auto measure = [&](std::uint64_t& value) {
        if (!capture_performance) return;
        const auto now = std::chrono::steady_clock::now();
        value = std::chrono::duration_cast<std::chrono::nanoseconds>(now-checkpoint).count();
        checkpoint = now;
    };
    // Save queued-frame state before free_frame publishes it for reuse.
    if (capture_performance) {
        timing.reconstruction_state = frame->reconstruction_state;
    }
    // Free the frame for reuse
    const auto free_frame = [&] {
        if (!is_reusing_frame) {
            last_submit_frame = frame;
            std::scoped_lock fl{free_mutex};
            free_queue.push(frame);
            free_cv.notify_one();
        }
    };

    // ps4rt: a minimized window has no pixels on Windows (0x0); keep the swapchain and skip
    // presenting until the window is restored.
    if (window.GetWidth() == 0 || window.GetHeight() == 0) {
        free_frame();
        return;
    }

    // Recreate the swapchain if the window was resized.
    swapchain.UpdateVsync();
    if (window.GetWidth() != swapchain.GetWidth() || window.GetHeight() != swapchain.GetHeight()) {
        swapchain.Recreate(window.GetWidth(), window.GetHeight());
    }

    if (!swapchain.AcquireNextImage()) {
        swapchain.Recreate(window.GetWidth(), window.GetHeight());
        if (!swapchain.AcquireNextImage()) {
            // User resizes the window too fast and GPU can't keep up. Skip this frame.
            LOG_WARNING(Render_Vulkan, "Skipping frame!");
            free_frame();
            return;
        }
    }

    measure(timing.acquire_ns);
    if (capture_performance) {
        const auto size = swapchain.GetExtent();
        timing.output_width=size.width; timing.output_height=size.height;
    }
    // Reset fence for queue submission. Do it here instead of GetRenderFrame() because we may
    // skip frame because of slow swapchain recreation. If a frame skip occurs, we skip signal
    // the frame's present fence and future GetRenderFrame() call will hang waiting for this frame.
    const auto reset_result = instance.GetDevice().resetFences(frame->present_done);
    ASSERT_MSG(reset_result == vk::Result::eSuccess,
               "Unexpected error resetting present done fence: {}", vk::to_string(reset_result));

    // ps4rt: the game frame is blitted (letterboxed) straight into the swapchain image.
    const vk::Image swapchain_image = swapchain.Image();
    auto& scheduler = present_scheduler;
    const auto cmdbuf = scheduler.CommandBuffer();

    if (EmulatorSettings.IsVkHostMarkersEnabled()) {
        cmdbuf.beginDebugUtilsLabelEXT(vk::DebugUtilsLabelEXT{
            .pLabelName = "Present",
        });
    }

    {
        const vk::Extent2D extent = swapchain.GetExtent();
        SetExpectedGameSize(s32(extent.width), s32(extent.height));
        const vk::ImageSubresourceRange color_range{
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = VK_REMAINING_ARRAY_LAYERS,
        };
        const std::array pre_barriers{
            vk::ImageMemoryBarrier{
                .srcAccessMask = vk::AccessFlagBits::eNone,
                .dstAccessMask = vk::AccessFlagBits::eTransferWrite,
                .oldLayout = vk::ImageLayout::eUndefined,
                .newLayout = vk::ImageLayout::eTransferDstOptimal,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = swapchain_image,
                .subresourceRange = color_range,
            },
            vk::ImageMemoryBarrier{
                .srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
                .dstAccessMask = vk::AccessFlagBits::eTransferRead,
                .oldLayout = vk::ImageLayout::eGeneral,
                .newLayout = vk::ImageLayout::eTransferSrcOptimal,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = frame->image,
                .subresourceRange = color_range,
            },
        };
        cmdbuf.pipelineBarrier(vk::PipelineStageFlagBits::eAllCommands,
                               vk::PipelineStageFlagBits::eTransfer, vk::DependencyFlagBits::eByRegion,
                               {}, {}, pre_barriers);
        const vk::ClearColorValue black{std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}};
        cmdbuf.clearColorImage(swapchain_image, vk::ImageLayout::eTransferDstOptimal, black, color_range);
        const vk::MemoryBarrier clear_done{
            .srcAccessMask = vk::AccessFlagBits::eTransferWrite,
            .dstAccessMask = vk::AccessFlagBits::eTransferWrite,
        };
        cmdbuf.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eTransfer,
                               vk::DependencyFlagBits::eByRegion, clear_done, {}, {});
        
        const auto& graphics = Ps4RtSettings::Get();
        const auto blit = !frame->original_aspect && Ps4RtGraphics::StretchWindow(graphics.display_mode, graphics.window_stretch)
            ? MakeImageBlitStretch(frame->width, frame->height, extent.width, extent.height)
            : MakeImageBlitFit(frame->width, frame->height, extent.width, extent.height);
        if(!frame->force_transition_black)
            cmdbuf.blitImage(frame->image, vk::ImageLayout::eTransferSrcOptimal, swapchain_image,
                             vk::ImageLayout::eTransferDstOptimal,blit,vk::Filter::eLinear);
        
        
        // ps4rt: the settings menu / FPS counter over the frame, at display resolution.
        const bool overlay = !frame->force_transition_black &&
            (Ps4RtOverlay::Visible() || frame->title_screen);
        const std::array post_barriers{
            vk::ImageMemoryBarrier{
                .srcAccessMask = vk::AccessFlagBits::eTransferWrite,
                .dstAccessMask = overlay ? vk::AccessFlagBits::eColorAttachmentRead |
                                               vk::AccessFlagBits::eColorAttachmentWrite
                                         : vk::AccessFlagBits::eNone,
                .oldLayout = vk::ImageLayout::eTransferDstOptimal,
                .newLayout = overlay ? vk::ImageLayout::eColorAttachmentOptimal
                                     : vk::ImageLayout::ePresentSrcKHR,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = swapchain_image,
                .subresourceRange = color_range,
            },
            vk::ImageMemoryBarrier{
                .srcAccessMask = vk::AccessFlagBits::eTransferRead,
                .dstAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
                .oldLayout = vk::ImageLayout::eTransferSrcOptimal,
                .newLayout = vk::ImageLayout::eGeneral,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = frame->image,
                .subresourceRange = color_range,
            },
        };
        cmdbuf.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,
                               vk::PipelineStageFlagBits::eAllCommands,
                               vk::DependencyFlagBits::eByRegion, {}, {}, post_barriers);
        if (overlay) {
            Ps4RtOverlay::Render(cmdbuf, swapchain.ImageView(), extent, frame->title_screen,
                                 frame->reconstruction_state);
            const vk::ImageMemoryBarrier to_present{
                .srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
                .dstAccessMask = vk::AccessFlagBits::eNone,
                .oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
                .newLayout = vk::ImageLayout::ePresentSrcKHR,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = swapchain_image,
                .subresourceRange = color_range,
            };
            cmdbuf.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput,
                                   vk::PipelineStageFlagBits::eBottomOfPipe,
                                   vk::DependencyFlagBits::eByRegion, {}, {}, to_present);
        }
    }
    if (EmulatorSettings.IsVkHostMarkersEnabled()) {
        cmdbuf.endDebugUtilsLabelEXT();
    }

    // Flush vulkan commands.

    SubmitInfo info{};
    info.AddWait(swapchain.GetImageAcquiredSemaphore());
    info.AddWait(frame->ready_semaphore, frame->ready_tick);
    info.AddSignal(swapchain.GetPresentReadySemaphore());
    info.AddSignal(frame->present_done);
    measure(timing.compose_ns);
    scheduler.Flush(info);
    measure(timing.submit_ns);

    // Present to swapchain.
    {
        std::scoped_lock submit_lock{Scheduler::submit_mutex};
        const bool queued=swapchain.Present();
        if (queued && !is_reusing_frame && is_game_frame && frame->black_portal_ticket &&
            Ps4RtPortalFade::requested.load(std::memory_order_acquire)==frame->black_portal_ticket)
            Ps4RtPortalFade::acknowledged.store(frame->black_portal_ticket,std::memory_order_release);
        if (!queued && window.GetWidth() != 0 && window.GetHeight() != 0) {
            swapchain.Recreate(window.GetWidth(), window.GetHeight());
        }
    }

    measure(timing.present_ns);
    free_frame();
    if (!is_reusing_frame && is_game_frame) {
        DebugState.IncFlipFrameNum();
        // No per-frame buffer in stream mode; aggregate only unique game presents.
        const bool stream=So5StreamEvents::Enabled();
        if(stream) {
            using StreamClock=std::chrono::steady_clock;
            static auto anchor=StreamClock::now(), previous=anchor;
            static unsigned count{},worst{},stalls{};
            const auto time=StreamClock::now();
            const auto gap=std::chrono::duration_cast<std::chrono::milliseconds>(time-previous).count();
            const auto span=std::chrono::duration_cast<std::chrono::milliseconds>(time-anchor).count();
            previous=time;++count;
            const auto safe_gap=static_cast<unsigned>(std::clamp<long long>(gap,0,0xffffffffLL));
            worst=std::max(worst,safe_gap);
            if(gap>=100)++stalls;
            if(span>=30000){
                const auto ms=static_cast<unsigned>(std::clamp<long long>(span,0,0xffffffffLL));
                So5StreamEvents::Submit({"perf",{count,ms,worst,stalls,0,0}});
                count=worst=stalls=0;anchor=time;
            }
        }
    }
    if (capture_performance) {
        measure(timing.retire_ns);
        timing.total_ns = timing.acquire_ns + timing.compose_ns + timing.submit_ns +
                          timing.present_ns + timing.retire_ns;
        Ps4RtPerformanceProbe::RecordFrame(timing);
    }
}

Frame* Presenter::GetRenderFrame(bool original_aspect) {
    // Wait for free presentation frames
    Frame* frame;
    {
        std::unique_lock lock{free_mutex};
        free_cv.wait(lock, [this] { return !free_queue.empty(); });
        LOG_DEBUG(Render_Vulkan, "Got render frame, remaining {}", free_queue.size() - 1);

        // Take the frame from the queue
        frame = free_queue.front();
        free_queue.pop();
    }

    const vk::Device device = instance.GetDevice();
    vk::Result result{};

    const auto wait = [&]() {
        const bool capture_performance = Ps4RtPerformanceProbe::Active();
        const auto started = capture_performance ? std::chrono::steady_clock::now()
                                                 : std::chrono::steady_clock::time_point{};
        result = device.waitForFences(frame->present_done, false, std::numeric_limits<u64>::max());
        if (capture_performance) {
            const auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - started).count();
            Ps4RtPerformanceProbe::AddPresentWait(static_cast<std::uint64_t>(nanoseconds));
        }
        return result;
    };

    // Wait for the presentation to be finished so all frame resources are free
    while (wait() != vk::Result::eSuccess) {
        ASSERT_MSG(result != vk::Result::eErrorDeviceLost,
                   "Device lost during waiting for a frame");
        // Retry if the waiting times out
        if (result == vk::Result::eTimeout) {
            continue;
        }
    }

    const auto menu=Ps4RtOutput::Content(Ps4RtSettings::Get().output_res);
    const int wanted_width=original_aspect?menu.width:expected_frame_width;
    const int wanted_height=original_aspect?menu.height:expected_frame_height;
    if (frame->width != wanted_width || frame->height != wanted_height ||
        frame->is_hdr != swapchain.GetHDR()) {
        RecreateFrame(frame, wanted_width, wanted_height);
    }

    return frame;
}

void Presenter::SetExpectedGameSize(s32 width, s32 height) {
    const auto& graphics = Ps4RtSettings::Get();
    if (graphics.CompactGraphicsMenu()) {
        const int output = std::clamp(graphics.output_res.load(),0,Ps4RtSettings::OutputCount-1);
        const auto content=Ps4RtUltrawide::Content(output);
        expected_frame_width = content.width;
        expected_frame_height = content.height;
        return;
    }
    if (width <= 0 || height <= 0) {
        return; // no surface (minimized window): keep the last frame size
    }
    const float ratio = (float)width / (float)height;

    expected_frame_height = height;
    expected_frame_width = width;
    if (ratio > expected_ratio) {
        expected_frame_width = static_cast<s32>(height * expected_ratio);
    } else {
        expected_frame_height = static_cast<s32>(width / expected_ratio);
    }
}

} // namespace Vulkan
