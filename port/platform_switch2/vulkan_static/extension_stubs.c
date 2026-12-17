// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Vulkan extension functions the renderer can call that the console's libvulkan does not export as symbols (it hands them out through
// vkGetInstanceProcAddr / vkGetDeviceProcAddr only). Each is a jump through a slot that volk.h's load calls fill in; until then (or when the
// driver lacks the extension) the slot is a function that answers VK_ERROR_EXTENSION_NOT_PRESENT. The jump leaves the arguments as the
// caller put them, so no signature is needed here.
#include <stddef.h>
#include <vulkan/vulkan_core.h>

static VkResult openrac_vk_not_present(void) {
    return VK_ERROR_EXTENSION_NOT_PRESENT;
}

#define OPENRAC_VK_STUBS(X)                  \
    X(vkCmdSetCheckpointNV)                  \
    X(vkCmdWriteBufferMarkerAMD)             \
    X(vkCreateDebugUtilsMessengerEXT)        \
    X(vkDestroyDebugUtilsMessengerEXT)       \
    X(vkGetDeviceFaultInfoEXT)               \
    X(vkGetPipelineExecutablePropertiesKHR)  \
    X(vkGetPipelineExecutableStatisticsKHR)  \
    X(vkGetQueueCheckpointDataNV)            \
    X(vkSetHdrMetadataEXT)                   \
    X(vkWaitForPresentKHR)

#define OPENRAC_VK_STUB(name)                                                                               \
    void* openrac_vk_slot_##name = (void*)openrac_vk_not_present;                                          \
    __asm__(".text\n.balign 4\n.globl " #name "\n.type " #name ",%function\n" #name ":\n"                  \
            "adrp x16, openrac_vk_slot_" #name "\n"                                                        \
            "ldr x16, [x16, :lo12:openrac_vk_slot_" #name "]\n"                                            \
            "br x16\n");
OPENRAC_VK_STUBS(OPENRAC_VK_STUB)

static VkInstance g_instance;

static void openrac_vk_resolve(VkDevice device) {
#define OPENRAC_VK_RESOLVE(name)                                                                           \
    {                                                                                                      \
        PFN_vkVoidFunction f = device != NULL ? vkGetDeviceProcAddr(device, #name) : NULL;                \
        if (f == NULL && g_instance != NULL) {                                                             \
            f = vkGetInstanceProcAddr(g_instance, #name);                                                  \
        }                                                                                                  \
        if (f != NULL) {                                                                                   \
            openrac_vk_slot_##name = (void*)f;                                                             \
        }                                                                                                  \
    }
    OPENRAC_VK_STUBS(OPENRAC_VK_RESOLVE)
}

void openrac_vk_load_instance(VkInstance instance) {
    g_instance = instance;
    openrac_vk_resolve(NULL);
}

void openrac_vk_load_device(VkDevice device) {
    openrac_vk_resolve(device);
}
