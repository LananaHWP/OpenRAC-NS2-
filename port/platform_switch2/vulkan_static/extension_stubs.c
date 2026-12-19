// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Vulkan extension functions the renderer can call that the console's libvulkan does not export as symbols (it hands them out through
// vkGetInstanceProcAddr / vkGetDeviceProcAddr only): pointer variables (volk.h names them in place of the functions), filled by the
// loads below and empty when the driver does not offer the function. A device's functions come only from that device, which gives none
// of an extension it did not enable, as volk's device load does.
#include <stddef.h>
#include <vulkan/vulkan_core.h>

PFN_vkCmdSetCheckpointNV openrac_vk_ptr_vkCmdSetCheckpointNV;
PFN_vkCmdWriteBufferMarkerAMD openrac_vk_ptr_vkCmdWriteBufferMarkerAMD;
PFN_vkCreateDebugUtilsMessengerEXT openrac_vk_ptr_vkCreateDebugUtilsMessengerEXT;
PFN_vkDestroyDebugUtilsMessengerEXT openrac_vk_ptr_vkDestroyDebugUtilsMessengerEXT;
PFN_vkGetDeviceFaultInfoEXT openrac_vk_ptr_vkGetDeviceFaultInfoEXT;
PFN_vkGetPipelineExecutablePropertiesKHR openrac_vk_ptr_vkGetPipelineExecutablePropertiesKHR;
PFN_vkGetPipelineExecutableStatisticsKHR openrac_vk_ptr_vkGetPipelineExecutableStatisticsKHR;
PFN_vkGetQueueCheckpointDataNV openrac_vk_ptr_vkGetQueueCheckpointDataNV;
PFN_vkSetHdrMetadataEXT openrac_vk_ptr_vkSetHdrMetadataEXT;
PFN_vkWaitForPresentKHR openrac_vk_ptr_vkWaitForPresentKHR;

static VkInstance g_instance;

void openrac_vk_load_instance(VkInstance instance) {
    g_instance = instance;
    openrac_vk_ptr_vkCreateDebugUtilsMessengerEXT = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
    openrac_vk_ptr_vkDestroyDebugUtilsMessengerEXT = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
}

void openrac_vk_load_device(VkDevice device) {
    openrac_vk_ptr_vkCmdSetCheckpointNV = (PFN_vkCmdSetCheckpointNV)vkGetDeviceProcAddr(device, "vkCmdSetCheckpointNV");
    openrac_vk_ptr_vkCmdWriteBufferMarkerAMD = (PFN_vkCmdWriteBufferMarkerAMD)vkGetDeviceProcAddr(device, "vkCmdWriteBufferMarkerAMD");
    openrac_vk_ptr_vkGetDeviceFaultInfoEXT = (PFN_vkGetDeviceFaultInfoEXT)vkGetDeviceProcAddr(device, "vkGetDeviceFaultInfoEXT");
    openrac_vk_ptr_vkGetPipelineExecutablePropertiesKHR = (PFN_vkGetPipelineExecutablePropertiesKHR)vkGetDeviceProcAddr(device, "vkGetPipelineExecutablePropertiesKHR");
    openrac_vk_ptr_vkGetPipelineExecutableStatisticsKHR = (PFN_vkGetPipelineExecutableStatisticsKHR)vkGetDeviceProcAddr(device, "vkGetPipelineExecutableStatisticsKHR");
    openrac_vk_ptr_vkGetQueueCheckpointDataNV = (PFN_vkGetQueueCheckpointDataNV)vkGetDeviceProcAddr(device, "vkGetQueueCheckpointDataNV");
    openrac_vk_ptr_vkSetHdrMetadataEXT = (PFN_vkSetHdrMetadataEXT)vkGetDeviceProcAddr(device, "vkSetHdrMetadataEXT");
    openrac_vk_ptr_vkWaitForPresentKHR = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(device, "vkWaitForPresentKHR");
}
