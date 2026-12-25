// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "drawtarget.hpp"
#include "renderer.hpp"

#include <vsg/commands/CopyImageToBuffer.h>
#include <vsg/commands/PipelineBarrier.h>
#include <vsg/core/Exception.h>
#include <vsg/core/ref_ptr.h>
#include <vsg/state/Buffer.h>
#include <vsg/state/Image.h>
#include <vsg/state/ImageView.h>
#include <vsg/vk/CommandBuffer.h>
#include <vsg/vk/CommandPool.h>
#include <vsg/vk/Device.h>
#include <vsg/vk/DeviceMemory.h>
#include <vsg/vk/Framebuffer.h>
#include <vsg/vk/RenderPass.h>
#include <vsg/vk/SubmitCommands.h>

#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace SptViewer
{
    namespace
    {
        constexpr VkFormat sDepthFormat = VK_FORMAT_D32_SFLOAT;
        constexpr std::size_t sBytesPerPixel = 4;

        // vsg::CopyImageViewToWindow wants this one
        constexpr VkImageLayout sLayoutBetweenFrames = VK_IMAGE_LAYOUT_GENERAL;

        void check(VkResult result, const char* what)
        {
            if (result != VK_SUCCESS)
                throw vsg::Exception{ what, result };
        }

        vsg::ref_ptr<vsg::ImageView> makeAttachment(
            vsg::Device& device, VkFormat format, VkImageUsageFlags usage, VkExtent2D size)
        {
            auto image = vsg::Image::create();
            image->imageType = VK_IMAGE_TYPE_2D;
            image->format = format;
            image->extent = { .width = size.width, .height = size.height, .depth = 1 };
            image->mipLevels = 1;
            image->arrayLayers = 1;
            image->usage = usage;
            image->compile(&device);
            check(image->allocateAndBindMemory(&device), "can't get memory for the picture");
            auto view = vsg::ImageView::create(image);
            view->compile(&device);
            return view;
        }
    }

    vsg::ref_ptr<vsg::RenderPass> makeRenderPass(const vsg::ref_ptr<vsg::Device>& device, VkFormat colourFormat)
    {
        vsg::AttachmentDescription colour = vsg::defaultColorAttachment(colourFormat);
        colour.finalLayout = sLayoutBetweenFrames;

        vsg::SubpassDescription subpass;
        subpass.colorAttachments.push_back(
            { .attachment = 0, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .aspectMask = 0 });
        subpass.depthStencilAttachments.push_back(
            { .attachment = 1, .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, .aspectMask = 0 });

        constexpr VkPipelineStageFlags drawing = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
            | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        constexpr VkAccessFlags writing
            = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        const vsg::SubpassDependency afterThePreviousFrame{ .srcSubpass = VK_SUBPASS_EXTERNAL,
            .dstSubpass = 0,
            .srcStageMask = drawing | VK_PIPELINE_STAGE_TRANSFER_BIT,
            .dstStageMask = drawing,
            .srcAccessMask = writing,
            .dstAccessMask
            = writing | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
            .dependencyFlags = 0 };
        const vsg::SubpassDependency beforeCopying{ .srcSubpass = 0,
            .dstSubpass = VK_SUBPASS_EXTERNAL,
            .srcStageMask = drawing,
            .dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT,
            .srcAccessMask = writing,
            .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
            .dependencyFlags = 0 };

        return vsg::RenderPass::create(device,
            vsg::RenderPass::Attachments{ colour, vsg::defaultDepthAttachment(sDepthFormat) },
            vsg::RenderPass::Subpasses{ subpass },
            vsg::RenderPass::Dependencies{ afterThePreviousFrame, beforeCopying });
    }

    vsg::ref_ptr<vsg::Framebuffer> makeFramebuffer(const vsg::ref_ptr<vsg::RenderPass>& renderPass, VkExtent2D size)
    {
        vsg::Device& device = *renderPass->device;
        const VkPhysicalDeviceLimits& limits = device.getPhysicalDevice()->getProperties().limits;
        if (size.width == 0 || size.height == 0 || size.width > limits.maxFramebufferWidth
            || size.height > limits.maxFramebufferHeight)
            throw std::runtime_error("the graphics card can't draw a picture of this size");

        const vsg::ImageViews attachments{
            makeAttachment(device, renderPass->attachments.front().format,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, size),
            makeAttachment(device, sDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, size),
        };
        return vsg::Framebuffer::create(renderPass, attachments, size.width, size.height, 1);
    }

    vsg::ref_ptr<vsg::ImageView> getColourImage(vsg::Framebuffer& framebuffer)
    {
        return framebuffer.getAttachments().front();
    }

    Image readColours(vsg::Framebuffer& framebuffer, std::uint32_t queueFamily)
    {
        vsg::Device* device = framebuffer.getDevice();
        const VkExtent2D size = framebuffer.extent2D();
        const std::size_t byteCount = sBytesPerPixel * size.width * size.height;
        const auto buffer = vsg::createBufferAndMemory(device, byteCount, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_SHARING_MODE_EXCLUSIVE, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        const auto copy = vsg::CopyImageToBuffer::create();
        copy->srcImage = getColourImage(framebuffer)->image;
        copy->srcImageLayout = sLayoutBetweenFrames;
        copy->dstBuffer = buffer;
        copy->regions.push_back({ .bufferOffset = 0,
            .bufferRowLength = 0,
            .bufferImageHeight = 0,
            .imageSubresource
            = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = 0, .baseArrayLayer = 0, .layerCount = 1 },
            .imageOffset = { .x = 0, .y = 0, .z = 0 },
            .imageExtent = { .width = size.width, .height = size.height, .depth = 1 } });
        const auto beforeReading
            = vsg::PipelineBarrier::create(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                vsg::MemoryBarrier::create(VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT));

        const auto commandPool = vsg::CommandPool::create(device, queueFamily);
        check(vsg::submitCommandsToQueue(commandPool, device->getQueue(queueFamily),
                  [&](vsg::CommandBuffer& commandBuffer) {
                      copy->record(commandBuffer);
                      beforeReading->record(commandBuffer);
                  }),
            "can't copy the picture from the graphics card");

        vsg::DeviceMemory* memory = buffer->getDeviceMemory(device->deviceID);
        void* mapped = nullptr;
        check(memory->map(buffer->getMemoryOffset(device->deviceID), byteCount, 0, &mapped), "can't read the picture");
        const auto* const bytes = static_cast<const std::uint8_t*>(mapped);
        Image picture{ .mWidth = size.width, .mHeight = size.height, .mPixels = { bytes, bytes + byteCount } };
        memory->unmap();

        if (copy->srcImage->format == VK_FORMAT_B8G8R8A8_UNORM)
            for (std::size_t pixel = 0; pixel < byteCount; pixel += sBytesPerPixel)
                std::swap(picture.mPixels[pixel], picture.mPixels[pixel + 2]);
        return picture;
    }
}
