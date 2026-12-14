#include "../check.hpp"
#include "render/device.hpp"

int main() {
    render::Device device({true});
    CHECK(device.device() != VK_NULL_HANDLE);
    CHECK(device.allocator() != VK_NULL_HANDLE);
    CHECK(device.queue() != VK_NULL_HANDLE);
    CHECK(device.validationErrors() == 0);
    return 0;
}
