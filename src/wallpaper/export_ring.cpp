#include "wallpaper/export_ring.hpp"
#include "wallpaper/framing.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace wallpaper {

namespace {

constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr uint32_t kFourccXbgr8888 = 0x34324258;
constexpr uint64_t kLinear = 0;
constexpr VkFormatFeatureFlags2 kNeeded = VK_FORMAT_FEATURE_2_TRANSFER_DST_BIT | VK_FORMAT_FEATURE_2_BLIT_DST_BIT;

void check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string("export: ") + what + " failed (" + std::to_string(result) + ")");
}

bool exportable(VkPhysicalDevice physical, uint64_t modifier) {
    VkPhysicalDeviceImageDrmFormatModifierInfoEXT modifierInfo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT};
    modifierInfo.drmFormatModifier = modifier;
    modifierInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkPhysicalDeviceExternalImageFormatInfo external{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO, &modifierInfo, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2, &external};
    info.format = kFormat;
    info.type = VK_IMAGE_TYPE_2D;
    info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkExternalImageFormatProperties externalProps{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
    VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, &externalProps};
    if (vkGetPhysicalDeviceImageFormatProperties2(physical, &info, &props) != VK_SUCCESS) return false;
    return (externalProps.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) != 0;
}

uint32_t deviceLocalType(VkPhysicalDevice physical, uint32_t bits) {
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(physical, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (props.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return i;
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i)
        if (bits & (1u << i)) return i;
    throw std::runtime_error("export: no memory type for the image");
}

void ownership(VkCommandBuffer cmd, VkImage image, VkImageLayout from, uint32_t srcFamily, uint32_t dstFamily, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
               VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = srcFamily;
    b.dstQueueFamilyIndex = dstFamily;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dependency);
}

}

std::vector<uint64_t> ExportRing::supportedModifiers(render::Device& device) {
    VkDrmFormatModifierPropertiesList2EXT list{VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_2_EXT};
    VkFormatProperties2 props{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &list};
    vkGetPhysicalDeviceFormatProperties2(device.physicalDevice(), kFormat, &props);
    std::vector<VkDrmFormatModifierProperties2EXT> entries(list.drmFormatModifierCount);
    list.pDrmFormatModifierProperties = entries.data();
    vkGetPhysicalDeviceFormatProperties2(device.physicalDevice(), kFormat, &props);
    std::vector<uint64_t> out;
    for (const auto& e : entries)
        if (e.drmFormatModifierPlaneCount == 1 && (e.drmFormatModifierTilingFeatures & kNeeded) == kNeeded && exportable(device.physicalDevice(), e.drmFormatModifier))
            out.push_back(e.drmFormatModifier);
    return out;
}

ExportRing::ExportRing(render::Device& device, uint32_t width, uint32_t height, std::span<const uint64_t> acceptedModifiers) : m_device(device) {
    const VkDevice dev = device.device();
    std::vector<uint64_t> candidates;
    for (uint64_t modifier : supportedModifiers(device))
        if (std::ranges::find(acceptedModifiers, modifier) != acceptedModifiers.end()) candidates.push_back(modifier);
    if (candidates.empty()) throw std::runtime_error("export: no modifier both sides accept");

    const auto getFd = reinterpret_cast<PFN_vkGetMemoryFdKHR>(vkGetDeviceProcAddr(dev, "vkGetMemoryFdKHR"));
    const auto getModifier = reinterpret_cast<PFN_vkGetImageDrmFormatModifierPropertiesEXT>(vkGetDeviceProcAddr(dev, "vkGetImageDrmFormatModifierPropertiesEXT"));
    if (!getFd || !getModifier) throw std::runtime_error("export: the device lacks the export functions");

    try {
        for (size_t i = 0; i < kImages; ++i) {
            Slot& slot = m_slots[i];
            VkImageDrmFormatModifierListCreateInfoEXT modifierList{VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT};
            modifierList.drmFormatModifierCount = static_cast<uint32_t>(candidates.size());
            modifierList.pDrmFormatModifiers = candidates.data();
            VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, &modifierList, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
            VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &external};
            info.imageType = VK_IMAGE_TYPE_2D;
            info.format = kFormat;
            info.extent = {width, height, 1};
            info.mipLevels = 1;
            info.arrayLayers = 1;
            info.samples = VK_SAMPLE_COUNT_1_BIT;
            info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
            info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            check(vkCreateImage(dev, &info, nullptr, &slot.image), "image");

            VkMemoryRequirements req;
            vkGetImageMemoryRequirements(dev, slot.image, &req);
            VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, slot.image, VK_NULL_HANDLE};
            VkExportMemoryAllocateInfo exportInfo{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &dedicated, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
            VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &exportInfo, req.size, deviceLocalType(device.physicalDevice(), req.memoryTypeBits)};
            check(vkAllocateMemory(dev, &alloc, nullptr, &slot.memory), "memory");
            check(vkBindImageMemory(dev, slot.image, slot.memory, 0), "bind");

            VkMemoryGetFdInfoKHR fdInfo{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, nullptr, slot.memory, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
            ExportedImage& out = m_images[i];
            check(getFd(dev, &fdInfo, &out.fd), "fd");
            VkImageDrmFormatModifierPropertiesEXT chosen{VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_PROPERTIES_EXT};
            check(getModifier(dev, slot.image, &chosen), "modifier");
            const VkImageSubresource plane{VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, 0, 0};
            VkSubresourceLayout layout{};
            vkGetImageSubresourceLayout(dev, slot.image, &plane, &layout);
            out.fourcc = kFourccXbgr8888;
            out.modifier = chosen.drmFormatModifier;
            out.stride = static_cast<uint32_t>(layout.rowPitch);
            out.offset = static_cast<uint32_t>(layout.offset);
            out.width = width;
            out.height = height;
        }

        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, device.queueFamily()};
        check(vkCreateCommandPool(dev, &poolInfo, nullptr, &m_pool), "command pool");
        VkCommandBufferAllocateInfo cmdInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, m_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        check(vkAllocateCommandBuffers(dev, &cmdInfo, &m_cmd), "command buffer");
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        check(vkCreateFence(dev, &fenceInfo, nullptr, &m_fence), "fence");
    } catch (...) {
        destroy();
        throw;
    }
}

ExportRing::~ExportRing() { destroy(); }

void ExportRing::destroy() {
    const VkDevice dev = m_device.device();
    vkDeviceWaitIdle(dev);
    if (m_fence) vkDestroyFence(dev, m_fence, nullptr);
    if (m_pool) vkDestroyCommandPool(dev, m_pool, nullptr);
    for (size_t i = 0; i < kImages; ++i) {
        if (m_images[i].fd >= 0) close(m_images[i].fd);
        if (m_slots[i].image) vkDestroyImage(dev, m_slots[i].image, nullptr);
        if (m_slots[i].memory) vkFreeMemory(dev, m_slots[i].memory, nullptr);
    }
}

std::optional<uint32_t> ExportRing::acquire() {
    for (uint32_t i = 0; i < kImages; ++i)
        if (!m_slots[i].busy) {
            m_slots[i].busy = true;
            return i;
        }
    return std::nullopt;
}

void ExportRing::release(uint32_t index) {
    if (index < kImages) m_slots[index].busy = false;
}

void ExportRing::present(render::NativeRenderer& renderer, uint32_t index, const scene::Frame& frame) {
    renderer.draw(frame);
    copy(renderer, index);
}

void ExportRing::copy(render::NativeRenderer& renderer, uint32_t index) {
    submit(index, [&](VkCommandBuffer cmd, VkImage image, VkImageLayout from) {
        renderer.copyTo(cmd, image, from, VK_IMAGE_LAYOUT_GENERAL, {m_images[index].width, m_images[index].height}, scene::TargetName::Display, kCrop);
    });
}

void ExportRing::clear(uint32_t index, const std::array<float, 4>& rgba) {
    submit(index, [&](VkCommandBuffer cmd, VkImage image, VkImageLayout from) {
        ownership(cmd, image, from, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkImageMemoryBarrier2 toDst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        toDst.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        toDst.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        toDst.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toDst.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toDst.srcQueueFamilyIndex = toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.image = image;
        toDst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &toDst;
        vkCmdPipelineBarrier2(cmd, &dependency);
        const VkClearColorValue colour{{rgba[0], rgba[1], rgba[2], rgba[3]}};
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &range);
        ownership(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT);
    });
}

void ExportRing::submit(uint32_t index, const std::function<void(VkCommandBuffer, VkImage, VkImageLayout)>& record) {
    Slot& slot = m_slots.at(index);
    const uint32_t family = m_device.queueFamily();
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vkResetCommandBuffer(m_cmd, 0), "reset");
    check(vkBeginCommandBuffer(m_cmd, &begin), "begin");
    if (slot.used)
        ownership(m_cmd, slot.image, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_FOREIGN_EXT, family, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                  VK_ACCESS_2_MEMORY_WRITE_BIT);
    record(m_cmd, slot.image, slot.used ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED);
    ownership(m_cmd, slot.image, VK_IMAGE_LAYOUT_GENERAL, family, VK_QUEUE_FAMILY_FOREIGN_EXT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
              VK_PIPELINE_STAGE_2_NONE, 0);
    check(vkEndCommandBuffer(m_cmd), "end");
    VkCommandBufferSubmitInfo cmdSubmit{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, m_cmd, 0};
    VkSubmitInfo2 submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submitInfo.commandBufferInfoCount = 1;
    submitInfo.pCommandBufferInfos = &cmdSubmit;
    m_device.verify(vkQueueSubmit2(m_device.queue(), 1, &submitInfo, m_fence), "submit");
    m_device.verify(vkWaitForFences(m_device.device(), 1, &m_fence, VK_TRUE, UINT64_MAX), "wait");
    check(vkResetFences(m_device.device(), 1, &m_fence), "reset fence");
    slot.used = true;
}

}
