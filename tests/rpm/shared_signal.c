/* SPDX-License-Identifier: GPL-2.0-or-later
 * N-927o: a "picture is finished" signal made on one Vulkan device, handed on as an opaque fd and waited for on another, as Wine does it for DXVK. Exit 0 when it works. */
#include <stdio.h>
#include <stdlib.h>
#include <vulkan/vulkan.h>

#define CHECK(what) do { VkResult r_ = (what); if (r_) { printf("line %d: result %d\n", __LINE__, r_); exit(1); } } while (0)

static VkInstance instance;
static VkPhysicalDevice card;
static VkDevice device[2];
static VkSemaphore signal[2];

static void make(int i)
{
    static const char *extensions[] = {"VK_KHR_external_semaphore_fd"};
    static const float priority = 1;
    VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &priority};
    VkPhysicalDeviceTimelineSemaphoreFeatures timeline = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES, .timelineSemaphore = 1};
    VkDeviceCreateInfo create = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &timeline, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
                                 .enabledExtensionCount = 1, .ppEnabledExtensionNames = extensions};
    VkExportSemaphoreCreateInfo shared = {VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO, .handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT};
    VkSemaphoreTypeCreateInfo type = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, &shared, VK_SEMAPHORE_TYPE_TIMELINE, 3 + i};
    VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};

    CHECK(vkCreateDevice(card, &create, NULL, &device[i]));
    CHECK(vkCreateSemaphore(device[i], &semaphore, NULL, &signal[i]));
}

static uint64_t value(int i)
{
    uint64_t v = 0;
    CHECK(vkGetSemaphoreCounterValue(device[i], signal[i], &v));
    return v;
}

int main(void)
{
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo create = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkExternalSemaphoreProperties can = {VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
    VkSemaphoreTypeCreateInfo type = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, NULL, VK_SEMAPHORE_TYPE_TIMELINE};
    VkPhysicalDeviceExternalSemaphoreInfo ask = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO, &type, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT};
    VkPhysicalDeviceProperties about;
    uint32_t count = 1;
    uint64_t seven = 7, never = 99;
    VkQueue queue;
    int fd = -1;

    CHECK(vkCreateInstance(&create, NULL, &instance));
    if (vkEnumeratePhysicalDevices(instance, &count, &card) < 0 || !count) { printf("no device\n"); return 1; }
    vkGetPhysicalDeviceProperties(card, &about);
    printf("%s\n", about.deviceName);
    vkGetPhysicalDeviceExternalSemaphoreProperties(card, &ask, &can);
    if (can.externalSemaphoreFeatures != 3) { printf("a signal cannot be handed on: %x\n", can.externalSemaphoreFeatures); return 1; }
    make(0);
    make(1);

    {
        VkSemaphoreGetFdInfoKHR get = {VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR, NULL, signal[0], VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT};
        VkImportSemaphoreFdInfoKHR take = {VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR, NULL, signal[1], 0, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT};
        CHECK(((PFN_vkGetSemaphoreFdKHR)vkGetDeviceProcAddr(device[0], "vkGetSemaphoreFdKHR"))(device[0], &get, &fd));
        take.fd = fd;
        CHECK(((PFN_vkImportSemaphoreFdKHR)vkGetDeviceProcAddr(device[1], "vkImportSemaphoreFdKHR"))(device[1], &take));
    }
    if (value(1) != 3) { printf("the second device has %d and not the value of the first\n", (int)value(1)); return 1; }

    {
        VkTimelineSemaphoreSubmitInfo to = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .signalSemaphoreValueCount = 1, .pSignalSemaphoreValues = &seven};
        VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO, &to, .signalSemaphoreCount = 1, .pSignalSemaphores = &signal[0]};
        VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, .semaphoreCount = 1, .pSemaphores = &signal[1], .pValues = &seven};
        vkGetDeviceQueue(device[0], 0, 0, &queue);
        CHECK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
        CHECK(vkWaitSemaphores(device[1], &wait, 5000000000ull));
        wait.pValues = &never;
        if (vkWaitSemaphores(device[1], &wait, 100000000ull) != VK_TIMEOUT) { printf("a signal that never comes did not time out\n"); return 1; }
    }
    if (value(1) != 7) { printf("value %d\n", (int)value(1)); return 1; }
    printf("the signal of the first device reaches the second\n");
    return 0;
}
