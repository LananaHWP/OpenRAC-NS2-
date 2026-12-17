// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Stands in for volk (the loader the renderer is written against) on the Switch 2. The console has no Vulkan loader: OunceVK's libvulkan
// is linked into the program, and its functions are called directly, as the prototypes below. volk itself would define a variable for
// every Vulkan function under the function's own name, which this link (it allows duplicate definitions, for ThorVG) would take over
// the real functions with: a call through the loader's entry point jumped into a variable.
#pragma once

#include <vulkan/vulkan.h>

static inline VkResult volkInitialize(void) {
    return VK_SUCCESS;
}
static inline void volkInitializeCustom(PFN_vkGetInstanceProcAddr handler) {
    (void)handler;
}
#ifdef __cplusplus
extern "C" {
#endif
void openrac_vk_load_instance(VkInstance instance);
void openrac_vk_load_device(VkDevice device);
#ifdef __cplusplus
}
#endif

static inline void volkLoadInstance(VkInstance instance) {
    openrac_vk_load_instance(instance);
}
static inline void volkLoadInstanceOnly(VkInstance instance) {
    openrac_vk_load_instance(instance);
}
static inline void volkLoadDevice(VkDevice device) {
    openrac_vk_load_device(device);
}
