#include "render/device.hpp"
#include <cstdio>
#include <format>
#include <stdexcept>
#include <string>

namespace render {
namespace {
VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
                                         const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) && (type & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT)) {
        static_cast<std::atomic<uint32_t>*>(user)->fetch_add(1);
        std::fprintf(stderr, "validation: %s\n", data->pMessage);
    }
    return VK_FALSE;
}

constexpr VkDeviceSize kBlockSize = 4 * 1024 * 1024;

void check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string(what) + ": " + std::to_string(result));
}
}  // namespace

void Device::verify(VkResult result, const char* what) const {
    if (result == VK_ERROR_DEVICE_LOST) throw DeviceLost(std::string(what) + ": device lost" + faultReport());
    check(result, what);
}

void Device::beginLabel(VkCommandBuffer cmd, const std::string& name) const {
    if (!m_beginLabel) return;
    VkDebugUtilsLabelEXT label{VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
    label.pLabelName = name.c_str();
    m_beginLabel(cmd, &label);
}

void Device::endLabel(VkCommandBuffer cmd) const {
    if (m_endLabel) m_endLabel(cmd);
}

std::string Device::faultReport() const {
    if (!m_faultInfo) return {};
    VkDeviceFaultCountsEXT counts{VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
    if (m_faultInfo(device(), &counts, nullptr) != VK_SUCCESS) return {};
    std::vector<VkDeviceFaultAddressInfoEXT> addresses(counts.addressInfoCount);
    std::vector<VkDeviceFaultVendorInfoEXT> vendors(counts.vendorInfoCount);
    VkDeviceFaultInfoEXT info{VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT};
    info.pAddressInfos = addresses.data();
    info.pVendorInfos = vendors.data();
    if (m_faultInfo(device(), &counts, &info) < 0) return {};
    std::string report = std::string("\ndevice fault: ") + info.description;
    for (const VkDeviceFaultAddressInfoEXT& a : addresses)
        report += std::format("\n  address type {} at 0x{:x}, precision {}", static_cast<int>(a.addressType), a.reportedAddress, a.addressPrecision);
    for (const VkDeviceFaultVendorInfoEXT& v : vendors)
        report += std::format("\n  vendor {} code 0x{:x} data 0x{:x}", v.description, v.vendorFaultCode, v.vendorFaultData);
    return report;
}

Device::Device(const DeviceOptions& options) {
    vkb::InstanceBuilder instanceBuilder;
    instanceBuilder.set_app_name("ps2-clock-wallpaper").require_api_version(1, 4, 0).set_headless(true);
    const VkBool32 syncOn = VK_TRUE;
    if (options.validation && options.syncValidation)
        instanceBuilder.add_layer_setting({"VK_LAYER_KHRONOS_validation", "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &syncOn});
    if (options.validation) instanceBuilder.request_validation_layers(true).set_debug_callback(onMessage).set_debug_callback_user_data_pointer(&m_errors);
    auto instance = instanceBuilder.build();
    if (!instance) throw std::runtime_error("instance: " + instance.error().message());
    m_instance = instance.value();
    if (m_instance.debug_messenger) {
        m_beginLabel = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(vkGetInstanceProcAddr(m_instance.instance, "vkCmdBeginDebugUtilsLabelEXT"));
        m_endLabel = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(vkGetInstanceProcAddr(m_instance.instance, "vkCmdEndDebugUtilsLabelEXT"));
        if (!m_beginLabel || !m_endLabel) {
            m_beginLabel = nullptr;
            m_endLabel = nullptr;
        }
    }

    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = VK_TRUE;
    features13.synchronization2 = VK_TRUE;
    VkPhysicalDeviceVulkan14Features features14{};
    features14.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES;
    features14.pushDescriptor = VK_TRUE;

    vkb::PhysicalDeviceSelector selector{m_instance};
    if (options.exportImages)
        selector.add_required_extensions({VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME, VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME,
                                           VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME});
    auto physical = selector.set_minimum_version(1, 4).set_required_features_13(features13).set_required_features_14(features14).select();
    if (!physical) throw std::runtime_error("physical device: " + physical.error().message());

    vkb::PhysicalDevice chosen = physical.value();
    const VkPhysicalDeviceLimits& limits = chosen.properties.limits;
    m_sampleCounts = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;

    VkPhysicalDeviceFaultFeaturesEXT faultFeatures{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT};
    faultFeatures.deviceFault = VK_TRUE;
    const bool fault = chosen.is_extension_present(VK_EXT_DEVICE_FAULT_EXTENSION_NAME) && chosen.are_extension_features_present(faultFeatures) &&
                       chosen.enable_extension_if_present(VK_EXT_DEVICE_FAULT_EXTENSION_NAME) && chosen.enable_extension_features_if_present(faultFeatures);

    auto device = vkb::DeviceBuilder{chosen}.build();
    if (!device) throw std::runtime_error("device: " + device.error().message());
    m_device = device.value();
    if (fault) m_faultInfo = reinterpret_cast<PFN_vkGetDeviceFaultInfoEXT>(vkGetDeviceProcAddr(m_device.device, "vkGetDeviceFaultInfoEXT"));

    auto queue = m_device.get_queue(vkb::QueueType::graphics);
    auto family = m_device.get_queue_index(vkb::QueueType::graphics);
    if (!queue || !family) throw std::runtime_error("no graphics queue");
    m_queue = queue.value();
    m_queueFamily = family.value();

    VmaAllocatorCreateInfo allocator{};
    allocator.physicalDevice = m_device.physical_device.physical_device;
    allocator.device = m_device.device;
    allocator.instance = m_instance.instance;
    allocator.vulkanApiVersion = VK_API_VERSION_1_4;
    allocator.preferredLargeHeapBlockSize = kBlockSize;
    check(vmaCreateAllocator(&allocator, &m_allocator), "allocator");
}

Device::~Device() {
    if (m_device.device) vkDeviceWaitIdle(m_device.device);
    if (m_allocator) vmaDestroyAllocator(m_allocator);
    vkb::destroy_device(m_device);
    vkb::destroy_instance(m_instance);
}

}  // namespace render
