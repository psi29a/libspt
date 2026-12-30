// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "drawtarget.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "windowinput.hpp"

#include <vsg/app/Camera.h>
#include <vsg/app/CommandGraph.h>
#include <vsg/app/CompileManager.h>
#include <vsg/app/ProjectionMatrix.h>
#include <vsg/app/RenderGraph.h>
#include <vsg/app/View.h>
#include <vsg/app/ViewMatrix.h>
#include <vsg/app/Viewer.h>
#include <vsg/app/Window.h>
#include <vsg/app/WindowTraits.h>
#include <vsg/commands/CopyImageViewToWindow.h>
#include <vsg/core/Exception.h>
#include <vsg/core/Inherit.h>
#include <vsg/core/ref_ptr.h>
#include <vsg/maths/common.h>
#include <vsg/maths/mat4.h>
#include <vsg/maths/vec3.h>
#include <vsg/nodes/Group.h>
#include <vsg/state/ViewDependentState.h>
#include <vsg/vk/Device.h>
#include <vsg/vk/Instance.h>
#include <vsg/vk/RenderPass.h>

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace SptViewer
{
    namespace
    {
        class WorldToEye : public vsg::Inherit<vsg::ViewMatrix, WorldToEye>
        {
        public:
            vsg::dmat4 transform(const vsg::dvec3& /*offset*/) const override { return mMatrix; }

            vsg::dmat4 mMatrix;
        };

        vsg::PhysicalDeviceTypes fastestFirst()
        {
            return { VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU,
                VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU };
        }

        vsg::ref_ptr<vsg::Window> openWindow(const Surface& surface)
        {
            const auto traits = vsg::WindowTraits::create();
            traits->width = surface.mWidth;
            traits->height = surface.mHeight;
            traits->windowTitle = surface.mTitle;
            traits->windowClass = "sptviewer";
            traits->dragAndDrop = false;
            traits->deviceTypePreferences = fastestFirst();
            traits->imageAvailableSemaphoreWaitFlag = VK_PIPELINE_STAGE_TRANSFER_BIT;
            traits->swapchainPreferences.surfaceFormat
                = { .format = VK_FORMAT_B8G8R8A8_UNORM, .colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
            traits->swapchainPreferences.imageUsage
                = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

            auto window = vsg::Window::create(traits);
            if (!window)
                throw NoGraphics("can't open a window");
            const VkFormat format = window->surfaceFormat().format;
            if (format != VK_FORMAT_B8G8R8A8_UNORM && format != VK_FORMAT_R8G8B8A8_UNORM)
                throw NoGraphics("windows can't show colours without converting them");
            window->getOrCreateSwapchain();
            return window;
        }

        vsg::ref_ptr<vsg::CommandGraph> makeOffScreenCommands()
        {
            const auto instance = vsg::Instance::create(vsg::Names{}, vsg::Names{});
            const auto [physicalDevice, queueFamily]
                = instance->getPhysicalDeviceAndQueueFamily(VK_QUEUE_GRAPHICS_BIT, fastestFirst());
            if (!physicalDevice)
                throw NoGraphics("there is no Vulkan device that can draw");
            const auto device = vsg::Device::create(physicalDevice,
                vsg::QueueSettings{ { .queueFamilyIndex = queueFamily, .queuePriorities = { 1.F } } }, vsg::Names{});
            return vsg::CommandGraph::create(device, queueFamily);
        }

        // vsg::Exception isn't a std::runtime_error
        template <class Error, class Function>
        decltype(auto) translatingErrors(const Function& function)
        {
            try
            {
                return function();
            }
            catch (const vsg::Exception& error)
            {
                throw Error("Vulkan: " + error.message + " (" + std::to_string(error.result) + ")");
            }
        }

        class VsgRenderer final : public Renderer
        {
        public:
            explicit VsgRenderer(const Surface& surface)
                : mWindow(surface.mIsWindow ? openWindow(surface) : nullptr)
                , mCommands(mWindow ? vsg::CommandGraph::create(mWindow) : makeOffScreenCommands())
                , mRenderPass(makeRenderPass(
                      mCommands->device, mWindow ? mWindow->surfaceFormat().format : VK_FORMAT_R8G8B8A8_UNORM))
                , mProjection(vsg::Perspective::create())
                , mWorldToEye(WorldToEye::create())
                , mView(vsg::View::create(vsg::Camera::create(mProjection, mWorldToEye)))
                , mRenderGraph(vsg::RenderGraph::create())
                , mScene(mSceneState)
                , mViewer(vsg::Viewer::create())
            {
                mView->viewDependentState = vsg::ref_ptr<vsg::ViewDependentState>();
                mView->addChild(mScene.getRoot());
                mRenderGraph->windowResizeHandler = nullptr;
                mRenderGraph->addChild(mView);
                mCommands->addChild(mRenderGraph);
                if (mWindow)
                {
                    mCopyToWindow = vsg::CopyImageViewToWindow::create(nullptr, mWindow);
                    mCommands->addChild(mCopyToWindow);
                }
                resize(
                    mWindow ? mWindow->extent2D() : VkExtent2D{ .width = surface.mWidth, .height = surface.mHeight });
                mViewer->assignRecordAndSubmitTaskAndPresentation({ mCommands });
                check(mViewer->compile());
            }

            VsgRenderer(const VsgRenderer&) = delete;
            VsgRenderer& operator=(const VsgRenderer&) = delete;

            ~VsgRenderer() override { mViewer->deviceWaitIdle(); }

            void setModel(const Model& model) override
            {
                translatingErrors<std::runtime_error>([&] {
                    Scene scene(mSceneState, model);
                    mViewer->deviceWaitIdle();
                    const vsg::CompileResult compiled = mViewer->compileManager->compile(scene.getRoot());
                    check(compiled);
                    vsg::updateViewer(*mViewer, compiled);
                    mView->children = { scene.getRoot() };
                    mScene = std::move(scene);
                    mHasDrawn = false;
                });
            }

            void draw(const Frame& frame) override
            {
                translatingErrors<std::runtime_error>([&] {
                    if (!mViewer->advanceToNextFrame())
                        throw std::runtime_error("the window is gone");
                    mInput.add(mViewer->getEvents());
                    if (mWindow)
                        fitWindow();

                    mScene.update(frame.mParts);
                    mSceneState.setLighting(frame.mLighting, frame.mCamera.mPosition);
                    setCamera(frame.mCamera);
                    mRenderGraph->setClearValues(
                        { .float32 = { frame.mBackground.mX, frame.mBackground.mY, frame.mBackground.mZ, 1.F } });

                    // Viewer::recordAndSubmit() keeps errors to itself
                    for (const auto& task : mViewer->recordAndSubmitTasks)
                        if (const VkResult result = task->submit(vsg::ref_ptr(mViewer->getFrameStamp()));
                            result != VK_SUCCESS)
                            throw vsg::Exception{ "can't draw the frame", result };
                    mViewer->present();
                    mHasDrawn = true;
                });
            }

            Image capture() override
            {
                if (!mHasDrawn)
                    throw std::runtime_error("there is no frame to capture");
                return translatingErrors<std::runtime_error>([&] {
                    mViewer->deviceWaitIdle();
                    return readColours(*mRenderGraph->framebuffer, static_cast<std::uint32_t>(mCommands->queueFamily));
                });
            }

            float getAspectRatio() const override
            {
                const VkExtent2D size = mWindow ? mWindow->extent2D() : mRenderGraph->getExtent();
                return static_cast<float>(std::max(size.width, 1u)) / static_cast<float>(std::max(size.height, 1u));
            }

            Input takeInput() override
            {
                mViewer->pollEvents();
                mInput.add(mViewer->getEvents());
                mViewer->getEvents().clear();
                return mInput.take();
            }

            void setTitle(const std::string& title) override
            {
                if (mWindow)
                    setWindowTitle(*mWindow, title);
            }

        private:
            static void check(const vsg::CompileResult& compiled)
            {
                if (compiled.result != VK_SUCCESS)
                    throw vsg::Exception{ compiled.message, compiled.result };
            }

            void resize(VkExtent2D size)
            {
                mRenderGraph->framebuffer = makeFramebuffer(mRenderPass, size);
                mRenderGraph->renderArea = { .offset = { .x = 0, .y = 0 }, .extent = size };
                if (mCopyToWindow)
                    mCopyToWindow->srcImageView = getColourImage(*mRenderGraph->framebuffer);
            }

            void fitWindow()
            {
                const VkExtent2D wanted = mWindow->extent2D();
                const VkExtent2D current = mRenderGraph->getExtent();
                if (wanted.width == current.width && wanted.height == current.height)
                    return;
                mViewer->deviceWaitIdle();
                resize(wanted);
            }

            void setCamera(const Camera& camera)
            {
                mProjection->fieldOfViewY = vsg::degrees(static_cast<double>(camera.mVerticalFieldOfView));
                mProjection->aspectRatio = static_cast<double>(camera.mAspectRatio);
                mProjection->nearDistance = camera.mNear;
                mProjection->farDistance = camera.mFar;
                std::ranges::copy(camera.mWorldToEye, mWorldToEye->mMatrix.data());
            }

            vsg::ref_ptr<vsg::Window> mWindow;
            vsg::ref_ptr<vsg::CommandGraph> mCommands;
            vsg::ref_ptr<vsg::RenderPass> mRenderPass;
            vsg::ref_ptr<vsg::Perspective> mProjection;
            vsg::ref_ptr<WorldToEye> mWorldToEye;
            vsg::ref_ptr<vsg::View> mView;
            vsg::ref_ptr<vsg::RenderGraph> mRenderGraph;
            vsg::ref_ptr<vsg::CopyImageViewToWindow> mCopyToWindow;
            SceneState mSceneState;
            Scene mScene;
            vsg::ref_ptr<vsg::Viewer> mViewer;
            InputCollector mInput;
            bool mHasDrawn = false;
        };
    }

    std::unique_ptr<Renderer> makeVsgRenderer(const Surface& surface)
    {
        return translatingErrors<NoGraphics>([&] { return std::make_unique<VsgRenderer>(surface); });
    }
}
