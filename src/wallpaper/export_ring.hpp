#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <vulkan/vulkan.h>

#include "render/device.hpp"
#include "render/native_renderer.hpp"
#include "scene/frame.hpp"
#include "wallpaper/protocol.hpp"

namespace wallpaper {


class ExportRing {
public:
    static constexpr size_t kImages = 3;

    static std::vector<uint64_t> supportedModifiers(render::Device& device);

    ExportRing(render::Device& device, uint32_t width, uint32_t height, std::span<const uint64_t> acceptedModifiers);
    ~ExportRing();
    ExportRing(const ExportRing&) = delete;
    ExportRing& operator=(const ExportRing&) = delete;

    const std::array<ExportedImage, kImages>& images() const { return m_images; }
    std::optional<uint32_t> acquire();
    void present(render::NativeRenderer& renderer, uint32_t index, const scene::Frame& frame);
    void copy(render::NativeRenderer& renderer, uint32_t index);
    void clear(uint32_t index, const std::array<float, 4>& rgba);
    void release(uint32_t index);

private:
    void submit(uint32_t index, const std::function<void(VkCommandBuffer, VkImage, VkImageLayout)>& record);
    void destroy();

    struct Slot {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        bool busy = false;
        bool used = false;
    };

    render::Device& m_device;
    std::array<Slot, kImages> m_slots{};
    std::array<ExportedImage, kImages> m_images{};
    VkCommandPool m_pool = VK_NULL_HANDLE;
    VkCommandBuffer m_cmd = VK_NULL_HANDLE;
    VkFence m_fence = VK_NULL_HANDLE;
};

}
