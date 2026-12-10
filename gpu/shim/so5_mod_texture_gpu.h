// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <vk_mem_alloc.h>
#include "ps4rt_png.h"
#include "so5_texture_mods.h"
#include <fstream>
#include <filesystem>
#include <cstdio>

namespace Vulkan {
namespace {
class So5HudHd {
    struct Entry {
        u32 nw{}, nh{}, size{}, w{}, h{};
        u64 quick{}, full{};
        std::filesystem::path file;
        std::string name;
        VkImage image{};
        VmaAllocation alloc{};
        vk::ImageView view{};
        vk::Format format{};
        vk::ComponentMapping mapping{};
        bool failed{};
    };
    const Instance& inst;
    Scheduler& sched;
    const std::filesystem::path root;
    std::vector<Entry> entries;
    using QuickIndex = std::map<std::uint64_t, std::vector<std::size_t>>;
    std::map<std::uint64_t, QuickIndex> buckets;
    static std::uint64_t Shape(u32 w,u32 h) {return (std::uint64_t(w)<<32)|h;}
    u64 live_bytes{};
    static constexpr u64 Budget = 512ull << 20;
public:
    So5HudHd(const Instance& i, Scheduler& s, const std::filesystem::path& mods_root,
             std::vector<So5TextureMods::Texture> mods)
        : inst(i),sched(s),root(mods_root) {
        for(const auto& item:mods) {
            auto sig=So5TextureMods::FirstSignature(item.name);
            for(;sig!=std::end(So5TextureMods::Catalog) && sig->name==item.name;++sig) {
                // Catalog layout is native RGBA8/BGRA8: one size per shape.
                // Reject unsupported fingerprints rather than reading a guessed size.
                if (sig->size != u64(sig->width) * sig->height * 4 || sig->size < 256)
                    continue;
                buckets[Shape(sig->width,sig->height)][sig->quick].push_back(entries.size());
                entries.push_back({sig->width,sig->height,sig->size,item.pixels.width,
                                   item.pixels.height,sig->quick,sig->full,item.file,item.name});
            }
        }
        std::printf("SO5 Mods: %zu texture names active, %zu native fingerprints\n",mods.size(),entries.size());
    }
    // A cached native descriptor can be reused only if the underlying
    // image can never qualify for this pack. Use actual image dimensions,
    // not the guest descriptor's view dimensions or hashed texture bytes.
    bool MayReplace(const VideoCore::Image& im) const {
        const auto& g=im.info;
        return g.resources.layers==1 && g.resources.levels==1 && g.num_samples==1 &&
               buckets.contains(Shape(g.size.width,g.size.height));
    }
    void Release() {
        for(auto& e:entries) {
            if(e.view) inst.GetDevice().destroyImageView(e.view);
            if(e.image) vmaDestroyImage(inst.GetAllocator(),e.image,e.alloc);
        }
    }
    vk::ImageView Sample(const VideoCore::Image& im,const VideoCore::ImageViewInfo& vi,Core::MemoryManager& mem) {
        const auto& g=im.info;
        if (vi.type!=AmdGpu::ImageType::Color2D || vi.range.base.level || vi.range.base.layer ||
            vi.range.extent.levels!=1 || vi.range.extent.layers!=1 ||
            g.resources.layers!=1 || g.resources.levels!=1 || g.num_samples!=1 ||
            (vi.format!=vk::Format::eR8G8B8A8Unorm && vi.format!=vk::Format::eR8G8B8A8Srgb &&
             vi.format!=vk::Format::eB8G8R8A8Unorm && vi.format!=vk::Format::eB8G8R8A8Srgb) ||
            True(im.flags & VideoCore::ImageFlagBits::GpuModified)) return {};
        const auto addr=g.guest_address;
        const auto* ptr=reinterpret_cast<const unsigned char*>(addr);
        const auto bucket=buckets.find(Shape(g.size.width,g.size.height));
        if(bucket==buckets.end()) return {};
        const u64 size = u64(g.size.width) * g.size.height * 4;
        if (g.guest_size < size || !addr || !mem.IsValidGpuMapping(addr, 0) ||
            mem.ClampRangeSize(addr, size) < size)
            return {};
        const auto group = bucket->second.find(XXH3_64bits(ptr + size / 2, 128));
        if (group == bucket->second.end()) return {};
        // Many different atlases have a blank centre; their quick hashes are
        // identical. Hash the current image once, not once per candidate atlas.
        const u64 full = XXH3_64bits(ptr, size);
        for (const auto index : group->second) {
            auto& e = entries[index];
            if (e.failed || full != e.full) continue;
            if(e.view) return (e.format==vi.format && e.mapping==vi.mapping)?e.view:vk::ImageView{};
            e.failed=true;
            const auto view=Upload(e,vi);
            if(!view)std::printf("SO5 Mods: stock fallback for %s (upload refused)\n",e.name.c_str());
            return view;
        }
        return {};
    }
private:
    vk::ImageView Upload(Entry& e,const VideoCore::ImageViewInfo& vi) {
        const auto device=inst.GetDevice();
        const auto limit=inst.GetPhysicalDevice().getProperties().limits.maxImageDimension2D;
        const u64 bytes=u64(e.w)*e.h*4;
        if(e.w>limit || e.h>limit || bytes>Budget-live_bytes)return {};
        // Recheck the actual bytes before invoking the decoder, even if a pack
        // was edited after startup. Do not follow junctions inside pack paths.
        if(!So5TextureMods::PlainTexturePath(root,e.file)) return {};
        std::error_code ec;
        const auto length=std::filesystem::file_size(e.file,ec);
        if(ec || length<33 || length>So5TextureMods::MaxFileBytes) return {};
        std::ifstream input(e.file,std::ios::binary);
        std::array<unsigned char,33> head{};
        if(!input.read(reinterpret_cast<char*>(head.data()),head.size())) return {};
        const auto dims=So5TextureMods::ReadPngHeader(head.data(),head.size());
        if(dims.width!=e.w || dims.height!=e.h)return {};
        std::vector<unsigned char> data(static_cast<std::size_t>(length));
        std::copy(head.begin(),head.end(),data.begin());
        if(!input.read(reinterpret_cast<char*>(data.data()+head.size()),data.size()-head.size())) return {};
        Ps4RtPng::Image png;
        if(!Ps4RtPng::DecodeRgba(data.data(),data.size(),png) || u32(png.width)!=e.w ||
           u32(png.height)!=e.h || png.rgba.size()!=bytes) return {};
        if(vi.format==vk::Format::eB8G8R8A8Unorm || vi.format==vk::Format::eB8G8R8A8Srgb)
            for(size_t p=0;p<png.rgba.size();p+=4)std::swap(png.rgba[p],png.rgba[p+2]);
        auto allocator=inst.GetAllocator();
        VkBuffer buffer{};
        VmaAllocation stage{};
        VmaAllocationInfo ai{};
        const vk::BufferCreateInfo bci{.size=bytes,.usage=vk::BufferUsageFlagBits::eTransferSrc};
        const auto bc=static_cast<VkBufferCreateInfo>(bci);
        VmaAllocationCreateInfo ba{};
        ba.usage=VMA_MEMORY_USAGE_AUTO;
        ba.flags=VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT|VMA_ALLOCATION_CREATE_MAPPED_BIT;
        if(vmaCreateBuffer(allocator,&bc,&ba,&buffer,&stage,&ai)!=VK_SUCCESS)return {};
        if(!ai.pMappedData){vmaDestroyBuffer(allocator,buffer,stage);return {};}
        std::memcpy(ai.pMappedData,png.rgba.data(),size_t(bytes));
        if(vmaFlushAllocation(allocator,stage,0,bytes)!=VK_SUCCESS){vmaDestroyBuffer(allocator,buffer,stage);return {};}
        constexpr vk::ImageSubresourceRange range{vk::ImageAspectFlagBits::eColor,0,1,0,1};
        const vk::ImageCreateInfo ici{.imageType=vk::ImageType::e2D,.format=vi.format,
            .extent={e.w,e.h,1},.mipLevels=1,.arrayLayers=1,.samples=vk::SampleCountFlagBits::e1,
            .tiling=vk::ImageTiling::eOptimal,.usage=vk::ImageUsageFlagBits::eTransferDst|vk::ImageUsageFlagBits::eSampled};
        const auto ic=static_cast<VkImageCreateInfo>(ici);
        VmaAllocationCreateInfo ia{};
        ia.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;ia.flags=VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
        if(vmaCreateImage(allocator,&ic,&ia,&e.image,&e.alloc,nullptr)!=VK_SUCCESS){
            e.image={};vmaDestroyBuffer(allocator,buffer,stage);return {};
        }
        const vk::Image image(e.image);
        // A decoded PNG supplies logical RGBA, not the original guest's
        // physical channel order. The upload already handles BGRA storage.
        // Normalize only the observed B/G/R/A permutation. Keep other
        // mappings, e.g. sources that select a constant or repurpose alpha.
        using Swizzle = vk::ComponentSwizzle;
        const auto mapping = vi.mapping;
        const bool guest_rb = mapping.r == Swizzle::eB && mapping.b == Swizzle::eR &&
                              (mapping.g == Swizzle::eG || mapping.g == Swizzle::eIdentity) &&
                              (mapping.a == Swizzle::eA || mapping.a == Swizzle::eIdentity);
        const auto png_mapping = guest_rb ? vk::ComponentMapping{} : mapping;
        if (guest_rb)
            std::printf("SO5 Mods: normalized guest B/G/R/A for %s\n", e.name.c_str());
        auto [res,view]=device.createImageView(vk::ImageViewCreateInfo{
            .image=image,.viewType=vk::ImageViewType::e2D,.format=vi.format,.components=png_mapping,.subresourceRange=range});
        if(res!=vk::Result::eSuccess){
            vmaDestroyImage(allocator,e.image,e.alloc);e.image={};vmaDestroyBuffer(allocator,buffer,stage);return {};
        }
        sched.EndRendering();
        sched.Record([image,buf=vk::Buffer(buffer),w=e.w,h=e.h](vk::CommandBuffer cb){
            constexpr vk::ImageSubresourceRange r{vk::ImageAspectFlagBits::eColor,0,1,0,1};
            const vk::ImageMemoryBarrier2 before{
                .srcStageMask=vk::PipelineStageFlagBits2::eNone,.dstStageMask=vk::PipelineStageFlagBits2::eCopy,
                .dstAccessMask=vk::AccessFlagBits2::eTransferWrite,.oldLayout=vk::ImageLayout::eUndefined,
                .newLayout=vk::ImageLayout::eTransferDstOptimal,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=image,.subresourceRange=r};
            cb.pipelineBarrier2(vk::DependencyInfo{.imageMemoryBarrierCount=1,.pImageMemoryBarriers=&before});
            const vk::BufferImageCopy copy{.imageSubresource={vk::ImageAspectFlagBits::eColor,0,0,1},.imageExtent={w,h,1}};
            cb.copyBufferToImage(buf,image,vk::ImageLayout::eTransferDstOptimal,1,&copy);
            const vk::ImageMemoryBarrier2 after{
                .srcStageMask=vk::PipelineStageFlagBits2::eCopy,.srcAccessMask=vk::AccessFlagBits2::eTransferWrite,
                .dstStageMask=vk::PipelineStageFlagBits2::eFragmentShader,.dstAccessMask=vk::AccessFlagBits2::eShaderSampledRead,
                .oldLayout=vk::ImageLayout::eTransferDstOptimal,.newLayout=vk::ImageLayout::eShaderReadOnlyOptimal,
                .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
                .image=image,.subresourceRange=r};
            cb.pipelineBarrier2(vk::DependencyInfo{.imageMemoryBarrierCount=1,.pImageMemoryBarriers=&after});
        });
        sched.DeferOperation([allocator,buffer,stage]{vmaDestroyBuffer(allocator,buffer,stage);});
        e.view=view;e.failed=false;e.format=vi.format;e.mapping=vi.mapping;live_bytes+=bytes;
        std::printf("SO5 Mods: bound %s guest %ux%u -> GPU %ux%u\n",e.name.c_str(),e.nw,e.nh,e.w,e.h);
        return view;
    }
};
std::unique_ptr<So5HudHd> so5_hud_hd;
}
}
