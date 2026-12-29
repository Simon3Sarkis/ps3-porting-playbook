// Stands in for vulkan/vulkan.h when the player's PC makes the connector: the few names that NVIDIA's headers use, from the published Vulkan specification
#pragma once
#include <stddef.h>
#include <stdint.h>
#define VK_VERSION_1_0 1
#ifdef _WIN32
#define VKAPI_PTR __stdcall
#define VKAPI_CALL __stdcall
#else
#define VKAPI_PTR
#define VKAPI_CALL
#endif
#define VK_MAX_EXTENSION_NAME_SIZE 256U
#define VK_NULL_HANDLE nullptr
typedef struct VkInstance_T* VkInstance; typedef struct VkPhysicalDevice_T* VkPhysicalDevice; typedef struct VkDevice_T* VkDevice; typedef struct VkCommandBuffer_T* VkCommandBuffer; typedef struct VkBuffer_T* VkBuffer; typedef struct VkImage_T* VkImage; typedef struct VkImageView_T* VkImageView;
typedef enum VkFormat { VK_FORMAT_UNDEFINED = 0, VK_FORMAT_MAX_ENUM = 0x7FFFFFFF } VkFormat; typedef uint32_t VkImageAspectFlags;
typedef struct VkImageSubresourceRange { VkImageAspectFlags aspectMask; uint32_t baseMipLevel, levelCount, baseArrayLayer, layerCount; } VkImageSubresourceRange;
typedef struct VkExtensionProperties { char extensionName[VK_MAX_EXTENSION_NAME_SIZE]; uint32_t specVersion; } VkExtensionProperties;
typedef void (VKAPI_PTR *PFN_vkVoidFunction)(void); typedef PFN_vkVoidFunction (VKAPI_PTR *PFN_vkGetInstanceProcAddr)(VkInstance, const char*); typedef PFN_vkVoidFunction (VKAPI_PTR *PFN_vkGetDeviceProcAddr)(VkDevice, const char*);
