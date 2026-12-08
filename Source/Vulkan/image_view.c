#include "image_view.h"

#include "stdlib.h"

bool Vulkan_createImageViews(VulkanContext* ctx)
{
    VulkanSwapchain *swapchain = &ctx->swapchain;

    swapchain->imageViews = calloc(
        swapchain->imageCount,
        sizeof(*swapchain->imageViews)
    );

    if (!swapchain->imageViews)
        return VK_ERROR_OUT_OF_HOST_MEMORY;

    for (uint32_t i = 0; i < swapchain->imageCount; i++) {
        VkImageViewCreateInfo createInfo = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = swapchain->images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = swapchain->imageFormat,
            .components = {
                .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .a = VK_COMPONENT_SWIZZLE_IDENTITY
            },
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1
            }
        };

        VkResult result = vkCreateImageView(
            ctx->device,
            &createInfo,
            NULL,
            &swapchain->imageViews[i]
        );

        if (result != VK_SUCCESS)
            return result;
    }

    return VK_SUCCESS;
}

void Vulkan_DestroyImageViews(VulkanContext *ctx)
{
    VulkanSwapchain *swapchain = &ctx->swapchain;

    if (!swapchain->imageViews)
        return;

    for (uint32_t i = 0; i < swapchain->imageCount; i++) {
        if (swapchain->imageViews[i] != VK_NULL_HANDLE)
            vkDestroyImageView(
                ctx->device,
                swapchain->imageViews[i],
                NULL
            );
    }

    free(swapchain->imageViews);
    swapchain->imageViews = NULL;
}