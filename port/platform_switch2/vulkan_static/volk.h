// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Stands in for volk (the loader the renderer is written against) on the Switch 2. The console has no Vulkan loader: OunceVK's libvulkan
// is linked into the program, and the functions it exports are called directly, as the prototypes below. volk itself would define a
// variable for every Vulkan function under the function's own name, which this link (it allows duplicate definitions, for ThorVG) would
// take over the real functions with: a call through the loader's entry point jumped into a variable.
//
// The extension functions libvulkan does not export (it hands them out only through vkGet*ProcAddr) are pointer variables, as volk makes
// them: empty until the driver provides the function, because the renderer tests the pointer to know whether a feature exists.
#pragma once

#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif
void openrac_vk_load_instance(VkInstance instance);
void openrac_vk_load_device(VkDevice device);
extern PFN_vkCmdSetCheckpointNV openrac_vk_ptr_vkCmdSetCheckpointNV;
extern PFN_vkCmdWriteBufferMarkerAMD openrac_vk_ptr_vkCmdWriteBufferMarkerAMD;
extern PFN_vkCreateDebugUtilsMessengerEXT openrac_vk_ptr_vkCreateDebugUtilsMessengerEXT;
extern PFN_vkDestroyDebugUtilsMessengerEXT openrac_vk_ptr_vkDestroyDebugUtilsMessengerEXT;
extern PFN_vkGetDeviceFaultInfoEXT openrac_vk_ptr_vkGetDeviceFaultInfoEXT;
extern PFN_vkGetPipelineExecutablePropertiesKHR openrac_vk_ptr_vkGetPipelineExecutablePropertiesKHR;
extern PFN_vkGetPipelineExecutableStatisticsKHR openrac_vk_ptr_vkGetPipelineExecutableStatisticsKHR;
extern PFN_vkGetQueueCheckpointDataNV openrac_vk_ptr_vkGetQueueCheckpointDataNV;
extern PFN_vkSetHdrMetadataEXT openrac_vk_ptr_vkSetHdrMetadataEXT;
extern PFN_vkWaitForPresentKHR openrac_vk_ptr_vkWaitForPresentKHR;
#ifdef __cplusplus
}
#endif

#define vkCmdSetCheckpointNV openrac_vk_ptr_vkCmdSetCheckpointNV
#define vkCmdWriteBufferMarkerAMD openrac_vk_ptr_vkCmdWriteBufferMarkerAMD
#define vkCreateDebugUtilsMessengerEXT openrac_vk_ptr_vkCreateDebugUtilsMessengerEXT
#define vkDestroyDebugUtilsMessengerEXT openrac_vk_ptr_vkDestroyDebugUtilsMessengerEXT
#define vkGetDeviceFaultInfoEXT openrac_vk_ptr_vkGetDeviceFaultInfoEXT
#define vkGetPipelineExecutablePropertiesKHR openrac_vk_ptr_vkGetPipelineExecutablePropertiesKHR
#define vkGetPipelineExecutableStatisticsKHR openrac_vk_ptr_vkGetPipelineExecutableStatisticsKHR
#define vkGetQueueCheckpointDataNV openrac_vk_ptr_vkGetQueueCheckpointDataNV
#define vkSetHdrMetadataEXT openrac_vk_ptr_vkSetHdrMetadataEXT
#define vkWaitForPresentKHR openrac_vk_ptr_vkWaitForPresentKHR

static inline VkResult volkInitialize(void) {
    return VK_SUCCESS;
}
static inline void volkInitializeCustom(PFN_vkGetInstanceProcAddr handler) {
    (void)handler;
}
static inline void volkLoadInstance(VkInstance instance) {
    openrac_vk_load_instance(instance);
}
static inline void volkLoadInstanceOnly(VkInstance instance) {
    openrac_vk_load_instance(instance);
}
static inline void volkLoadDevice(VkDevice device) {
    openrac_vk_load_device(device);
}
