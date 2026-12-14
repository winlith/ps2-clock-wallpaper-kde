#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <unistd.h>
#include <vector>

#include "../check.hpp"
#include "app/clock_assets.hpp"
#include "render/device.hpp"
#include "render/native_renderer.hpp"
#include "wallpaper/export_ring.hpp"
#include "wallpaper/wallpaper_clock.hpp"

namespace {

std::optional<std::filesystem::path> dump(const std::filesystem::path& folder, const std::string& model) {
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().filename().string().find(model) != std::string::npos && entry.path().extension() == ".bin") return entry.path();
    return std::nullopt;
}

uint32_t memoryType(VkPhysicalDevice physical, uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(physical, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (props.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

std::vector<uint8_t> readImported(render::Device& device, const wallpaper::ExportedImage& image) {
    VkDevice dev = device.device();
    VkSubresourceLayout plane{};
    plane.offset = image.offset;
    plane.rowPitch = image.stride;
    VkImageDrmFormatModifierExplicitCreateInfoEXT explicitModifier{VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT};
    explicitModifier.drmFormatModifier = image.modifier;
    explicitModifier.drmFormatModifierPlaneCount = 1;
    explicitModifier.pPlaneLayouts = &plane;
    VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, &explicitModifier, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &external};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent = {image.width, image.height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VkImage imported = VK_NULL_HANDLE;
    if (vkCreateImage(dev, &info, nullptr, &imported) != VK_SUCCESS) return {};

    const auto getFdProperties = reinterpret_cast<PFN_vkGetMemoryFdPropertiesKHR>(vkGetDeviceProcAddr(dev, "vkGetMemoryFdPropertiesKHR"));
    const int fd = dup(image.fd);
    VkMemoryFdPropertiesKHR fdProps{VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
    getFdProperties(dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd, &fdProps);
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(dev, imported, &req);
    VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, imported, VK_NULL_HANDLE};
    VkImportMemoryFdInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, &dedicated, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd};
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &import, req.size, memoryType(device.physicalDevice(), req.memoryTypeBits & fdProps.memoryTypeBits, 0)};
    VkDeviceMemory memory = VK_NULL_HANDLE;
    vkAllocateMemory(dev, &alloc, nullptr, &memory);
    vkBindImageMemory(dev, imported, memory, 0);

    const VkDeviceSize bytes = VkDeviceSize(image.width) * image.height * 4;
    VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufferInfo.size = bytes;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buffer = VK_NULL_HANDLE;
    vkCreateBuffer(dev, &bufferInfo, nullptr, &buffer);
    VkMemoryRequirements bufferReq;
    vkGetBufferMemoryRequirements(dev, buffer, &bufferReq);
    VkMemoryAllocateInfo bufferAlloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, bufferReq.size,
                                     memoryType(device.physicalDevice(), bufferReq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
    vkAllocateMemory(dev, &bufferAlloc, nullptr, &bufferMemory);
    vkBindBufferMemory(dev, buffer, bufferMemory, 0);

    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, device.queueFamily()};
    VkCommandPool pool = VK_NULL_HANDLE;
    vkCreateCommandPool(dev, &poolInfo, nullptr, &pool);
    VkCommandBufferAllocateInfo cmdInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(dev, &cmdInfo, &cmd);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(cmd, &begin);
    VkImageMemoryBarrier2 toSource{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    toSource.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
    toSource.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    toSource.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    toSource.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    toSource.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toSource.srcQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
    toSource.dstQueueFamilyIndex = device.queueFamily();
    toSource.image = imported;
    toSource.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &toSource;
    vkCmdPipelineBarrier2(cmd, &dependency);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {image.width, image.height, 1};
    vkCmdCopyImageToBuffer(cmd, imported, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit(device.queue(), 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(device.queue());

    std::vector<uint8_t> out(bytes);
    void* mapped = nullptr;
    vkMapMemory(dev, bufferMemory, 0, bytes, 0, &mapped);
    std::memcpy(out.data(), mapped, bytes);
    vkUnmapMemory(dev, bufferMemory);
    vkDestroyCommandPool(dev, pool, nullptr);
    vkDestroyBuffer(dev, buffer, nullptr);
    vkFreeMemory(dev, bufferMemory, nullptr);
    vkDestroyImage(dev, imported, nullptr);
    vkFreeMemory(dev, memory, nullptr);
    return out;
}

}

int main(int argc, char** argv) {
    if (argc < 4 || argv[1][0] == 0) {
        std::printf("SKIPPED: ExportRingTest <bios folder> <shaders> <scratch> (set PS2CLOCK_BIOS_DIR)\n");
        return 77;
    }
    if (!std::filesystem::is_directory(argv[1])) {
        std::printf("error: the BIOS folder %s does not exist\n", argv[1]);
        return 1;
    }
    const auto rom = dump(argv[1], "SCPH50003");
    if (!rom) {
        std::printf("error: no SCPH50003 dump in %s (a .bin whose name contains SCPH50003)\n", argv[1]);
        return 1;
    }
    const wallpaper::BiosData bios = wallpaper::loadBios(*rom, std::filesystem::path(argv[3]) / "cache");
    render::Device device(nullptr, {true, true, true});
    render::NativeRenderer renderer(device, argv[2]);
    renderer.configure({640 + 2 * wallpaper::kCrop, 480 + 2 * wallpaper::kCrop, 1});
    app::uploadClockTextures(renderer, bios.textures);

    const auto* utc = std::chrono::locate_zone("UTC");
    const auto start = std::chrono::sys_days{std::chrono::year{2026} / 6 / 15} + std::chrono::hours{12};
    wallpaper::WallpaperClock clock(bios, start, [&]() -> const std::chrono::time_zone& { return *utc; });
    scene::Frame frame;
    for (int n = 0; n < 300; ++n) frame = clock.step(start + std::chrono::milliseconds(n * 1000 / 60));

    const std::vector<uint64_t> modifiers = wallpaper::ExportRing::supportedModifiers(device);
    CHECK(!modifiers.empty());
    wallpaper::ExportRing ring(device, 640, 480, modifiers);
    for (const wallpaper::ExportedImage& image : ring.images()) {
        CHECK(image.fd >= 0);
        CHECK(image.fourcc == 0x34324258u);
        CHECK(image.width == 640 && image.height == 480 && image.stride >= 640 * 4);
    }
    CHECK(ring.acquire() == 0u);
    ring.present(renderer, 0, frame);
    const std::vector<uint8_t> exported = readImported(device, ring.images()[0]);
    CHECK(exported.size() == size_t(640) * 480 * 4);
    const std::vector<uint8_t> direct = renderer.readTarget(scene::TargetName::Display);
    size_t differing = 0;
    constexpr size_t kTargetWidth = 640 + 2 * wallpaper::kCrop;
    for (size_t i = 0; i < exported.size(); i += 4) {
        const size_t pixel = i / 4, j = ((pixel / 640 + wallpaper::kCrop) * kTargetWidth + pixel % 640 + wallpaper::kCrop) * 4;
        const uint8_t alpha = static_cast<uint8_t>(std::lround(exported[i + 3] * 128.0 / 255.0));
        if (exported[i] != direct[j] || exported[i + 1] != direct[j + 1] || exported[i + 2] != direct[j + 2] || alpha != direct[j + 3]) ++differing;
    }
    if (differing) {
        std::fprintf(stderr, "%zu of %zu exported pixels differ from the renderer's\n", differing, exported.size() / 4);
        return 1;
    }

    CHECK(ring.acquire() == 1u);
    CHECK(ring.acquire() == 2u);
    CHECK(!ring.acquire());
    ring.release(0);
    CHECK(ring.acquire() == 0u);
    CHECK(device.validationErrors() == 0);
    std::printf("ExportRingTest passed: modifier 0x%llx, stride %u, %zu modifiers supported\n", static_cast<unsigned long long>(ring.images()[0].modifier), ring.images()[0].stride, modifiers.size());
    return 0;
}
