#pragma once
#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>
#include <VkBootstrap.h>
#include <atomic>
#include <stdexcept>
#include <string>

namespace render {

struct DeviceOptions {
    bool validation;
    bool syncValidation = false;
    bool exportImages = false;
};

class DeviceLost : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Device {
public:
    explicit Device(const DeviceOptions& options);
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    VkInstance instance() const { return m_instance.instance; }
    VkDevice device() const { return m_device.device; }
    VkPhysicalDevice physicalDevice() const { return m_device.physical_device.physical_device; }
    VmaAllocator allocator() const { return m_allocator; }
    VkQueue queue() const { return m_queue; }
    uint32_t queueFamily() const { return m_queueFamily; }
    VkSampleCountFlags sampleCounts() const { return m_sampleCounts; }

    uint32_t validationErrors() const { return m_errors.load(); }
    bool labels() const { return m_beginLabel != nullptr; }
    void beginLabel(VkCommandBuffer cmd, const std::string& name) const;
    void endLabel(VkCommandBuffer cmd) const;
    std::string faultReport() const;
    void verify(VkResult result, const char* what) const;

private:
    vkb::Instance m_instance;
    vkb::Device m_device;
    VmaAllocator m_allocator{VK_NULL_HANDLE};
    VkQueue m_queue{VK_NULL_HANDLE};
    uint32_t m_queueFamily{0};
    VkSampleCountFlags m_sampleCounts{VK_SAMPLE_COUNT_1_BIT};
    std::atomic<uint32_t> m_errors{0};
    PFN_vkCmdBeginDebugUtilsLabelEXT m_beginLabel{nullptr};
    PFN_vkCmdEndDebugUtilsLabelEXT m_endLabel{nullptr};
    PFN_vkGetDeviceFaultInfoEXT m_faultInfo{nullptr};
};

}  // namespace render
