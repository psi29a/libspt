// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_VSG_DRAWTARGET_HPP
#define SPTVIEWER_VSG_DRAWTARGET_HPP

#include "renderer.hpp"

#include <vsg/core/ref_ptr.h>
#include <vsg/state/ImageView.h>
#include <vsg/vk/Device.h>
#include <vsg/vk/Framebuffer.h>
#include <vsg/vk/RenderPass.h>

#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace SptViewer
{
    vsg::ref_ptr<vsg::RenderPass> makeRenderPass(const vsg::ref_ptr<vsg::Device>& device, VkFormat colourFormat);

    vsg::ref_ptr<vsg::Framebuffer> makeFramebuffer(const vsg::ref_ptr<vsg::RenderPass>& renderPass, VkExtent2D size);

    vsg::ref_ptr<vsg::ImageView> getColourImage(vsg::Framebuffer& framebuffer);

    Image readColours(vsg::Framebuffer& framebuffer, std::uint32_t queueFamily);
}

#endif
