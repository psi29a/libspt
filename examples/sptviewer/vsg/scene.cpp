// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scene.hpp"
#include "renderer.hpp"

#include <spt/games/canopyshadow.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <branch_frag.h>
#include <leaf_frag.h>
#include <tree_vert.h>

#include <vsg/core/Allocator.h>
#include <vsg/core/Array.h>
#include <vsg/core/Array2D.h>
#include <vsg/core/Data.h>
#include <vsg/core/Value.h>
#include <vsg/core/ref_ptr.h>
#include <vsg/maths/vec4.h>
#include <vsg/nodes/Group.h>
#include <vsg/nodes/StateGroup.h>
#include <vsg/nodes/Switch.h>
#include <vsg/nodes/VertexIndexDraw.h>
#include <vsg/state/BindDescriptorSet.h>
#include <vsg/state/ColorBlendState.h>
#include <vsg/state/DepthStencilState.h>
#include <vsg/state/DescriptorBuffer.h>
#include <vsg/state/DescriptorImage.h>
#include <vsg/state/DescriptorSet.h>
#include <vsg/state/DescriptorSetLayout.h>
#include <vsg/state/GraphicsPipeline.h>
#include <vsg/state/ImageInfo.h>
#include <vsg/state/InputAssemblyState.h>
#include <vsg/state/MultisampleState.h>
#include <vsg/state/PipelineLayout.h>
#include <vsg/state/RasterizationState.h>
#include <vsg/state/Sampler.h>
#include <vsg/state/ShaderModule.h>
#include <vsg/state/ShaderStage.h>
#include <vsg/state/VertexInputState.h>

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace SptViewer
{
    namespace
    {
        // As the uniform block of shaders/branch.frag and shaders/leaf.frag, in std140 layout
        struct LightingBlock
        {
            Spt::Vector3 mCameraPosition;
            float mGloss = 0;
            Spt::Vector3 mAmbientColour;
            float mSunHighlightFactor = 0;
            Spt::Vector3 mUnitVectorToSun;
            float mHasFog = 0;
            Spt::Vector3 mSunColour;
            float mFogPower = 1;
            Spt::Vector3 mFogColour{};
            float mFogStart = 0;
            float mFogEnd = 0;
            float mHasCanopyShadow = 0;
            std::array<float, 2> mPadding{};
        };
        static_assert(sizeof(LightingBlock) == 96);
        static_assert(sizeof(Spt::CanopyCoordinates) == 4 * sizeof(float));
        static_assert(std::is_trivially_copyable_v<Vertex> && sizeof(Vertex) % sizeof(float) == 0);

        constexpr std::uint32_t sLightingBinding = 0;
        constexpr std::uint32_t sPartBinding = 1;
        constexpr std::uint32_t sColourBinding = 2;
        constexpr std::uint32_t sNormalBinding = 3;
        constexpr std::uint32_t sCanopyPatternBinding = 4;
        constexpr std::uint32_t sCanopyMaskBinding = 5;

        constexpr std::uint32_t sMatricesSize = 2 * sizeof(Matrix);

        vsg::ref_ptr<vsg::ShaderStage> makeShader(VkShaderStageFlagBits stage, std::span<const std::uint32_t> code)
        {
            return vsg::ShaderStage::create(stage, "main", vsg::ShaderModule::SPIRV(code.begin(), code.end()));
        }

        vsg::ref_ptr<vsg::VertexInputState> makeVertexInput()
        {
            const auto attribute = [](std::uint32_t location, VkFormat format, std::size_t offset) {
                return VkVertexInputAttributeDescription{
                    .location = location, .binding = 0, .format = format, .offset = static_cast<std::uint32_t>(offset)
                };
            };
            return vsg::VertexInputState::create(
                vsg::VertexInputState::Bindings{
                    { .binding = 0, .stride = sizeof(Vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX } },
                vsg::VertexInputState::Attributes{
                    attribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, mPosition)),
                    attribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, mNormal)),
                    attribute(2, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, mTangent)),
                    attribute(3, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, mBinormal)),
                    attribute(4, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, mTextureCoordinates)),
                    attribute(5, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, mLight)),
                    attribute(6, VK_FORMAT_R32_SFLOAT, offsetof(Vertex, mShade)),
                    attribute(7, VK_FORMAT_R32_SFLOAT, offsetof(Vertex, mFogAmount)),
                    attribute(8, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, mCanopy)),
                });
        }

        vsg::ref_ptr<vsg::PipelineLayout> makePipelineLayout()
        {
            const auto binding = [](std::uint32_t place, VkDescriptorType type) {
                return VkDescriptorSetLayoutBinding{ .binding = place,
                    .descriptorType = type,
                    .descriptorCount = 1,
                    .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
                    .pImmutableSamplers = nullptr };
            };
            const auto descriptors = vsg::DescriptorSetLayout::create(vsg::DescriptorSetLayoutBindings{
                binding(sLightingBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER),
                binding(sPartBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER),
                binding(sColourBinding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER),
                binding(sNormalBinding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER),
                binding(sCanopyPatternBinding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER),
                binding(sCanopyMaskBinding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER),
            });
            return vsg::PipelineLayout::create(vsg::DescriptorSetLayouts{ descriptors },
                vsg::PushConstantRanges{
                    { .stageFlags = VK_SHADER_STAGE_VERTEX_BIT, .offset = 0, .size = sMatricesSize } });
        }

        vsg::ref_ptr<vsg::ColorBlendState> makeBlending()
        {
            return vsg::ColorBlendState::create(vsg::ColorBlendState::ColorBlendAttachments{ {
                .blendEnable = VK_TRUE,
                .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
                .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                .colorBlendOp = VK_BLEND_OP_ADD,
                .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                .alphaBlendOp = VK_BLEND_OP_ADD,
                .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT
                    | VK_COLOR_COMPONENT_A_BIT,
            } });
        }

        vsg::ref_ptr<vsg::BindGraphicsPipeline> makePipeline(const vsg::ref_ptr<vsg::PipelineLayout>& layout,
            const vsg::ref_ptr<vsg::ShaderStage>& vertexShader, std::span<const std::uint32_t> fragmentShader,
            const vsg::ref_ptr<vsg::ColorBlendState>& blending)
        {
            const auto rasterization = vsg::RasterizationState::create();
            rasterization->cullMode = VK_CULL_MODE_NONE;
            const auto depth = vsg::DepthStencilState::create();
            depth->depthCompareOp = VK_COMPARE_OP_GREATER; // 1 is the near plane, and the first of two equals wins
            return vsg::BindGraphicsPipeline::create(vsg::GraphicsPipeline::create(layout,
                vsg::ShaderStages{ vertexShader, makeShader(VK_SHADER_STAGE_FRAGMENT_BIT, fragmentShader) },
                vsg::GraphicsPipelineStates{ makeVertexInput(), vsg::InputAssemblyState::create(), rasterization,
                    vsg::MultisampleState::create(), blending, depth }));
        }

        std::uint8_t toByte(float share)
        {
            return static_cast<std::uint8_t>(std::lround(share * std::numeric_limits<std::uint8_t>::max()));
        }

        Texture makeSinglePixel(const Spt::ColourWithAlpha& colour)
        {
            return { { .mWidth = 1,
                .mHeight = 1,
                .mPixels = { toByte(colour.mColour.mX), toByte(colour.mColour.mY), toByte(colour.mColour.mZ),
                    toByte(colour.mAlpha) } } };
        }

        vsg::ref_ptr<vsg::Data> copyLevels(const Texture& texture)
        {
            if (texture.empty())
                throw std::runtime_error("a texture has no picture");
            std::uint32_t width = texture.front().mWidth;
            std::uint32_t height = texture.front().mHeight;
            std::size_t byteCount = 0;
            for (const Image& level : texture)
            {
                if (level.mWidth != width || level.mHeight != height || width == 0 || height == 0
                    || level.mPixels.size() != sizeof(vsg::ubvec4) * width * height)
                    throw std::runtime_error("a texture's level has the wrong size");
                byteCount += level.mPixels.size();
                width = std::max(width / 2, 1U);
                height = std::max(height / 2, 1U);
            }

            auto* const pixels = static_cast<vsg::ubvec4*>(vsg::allocate(byteCount, vsg::ALLOCATOR_AFFINITY_DATA));
            vsg::Data::Properties properties(VK_FORMAT_R8G8B8A8_UNORM);
            properties.mipLevels = static_cast<std::uint8_t>(texture.size());
            properties.dataVariance = vsg::STATIC_DATA;
            const auto data
                = vsg::ubvec4Array2D::create(texture.front().mWidth, texture.front().mHeight, pixels, properties);
            auto* next = static_cast<std::uint8_t*>(data->dataPointer());
            for (const Image& level : texture)
                next = std::ranges::copy(level.mPixels, next).out;
            return data;
        }

        class TextureUploads
        {
        public:
            explicit TextureUploads(vsg::ref_ptr<vsg::Sampler> sampler)
                : mSampler(std::move(sampler))
            {
            }

            vsg::ref_ptr<vsg::ImageInfo> get(
                const std::shared_ptr<const Texture>& texture, const Spt::ColourWithAlpha& otherwise)
            {
                if (texture == nullptr)
                    return make(makeSinglePixel(otherwise));
                vsg::ref_ptr<vsg::ImageInfo>& upload = mUploads[texture.get()];
                if (!upload)
                    upload = make(*texture);
                return upload;
            }

        private:
            vsg::ref_ptr<vsg::ImageInfo> make(const Texture& texture) const
            {
                return vsg::ImageInfo::create(mSampler, copyLevels(texture));
            }

            vsg::ref_ptr<vsg::Sampler> mSampler;
            std::map<const Texture*, vsg::ref_ptr<vsg::ImageInfo>> mUploads;
        };
    }

    SceneState::SceneState()
        : mLayout(makePipelineLayout())
        , mSampler(vsg::Sampler::create())
        , mLighting(vsg::ubyteArray::create(static_cast<std::uint32_t>(sizeof(LightingBlock))))
    {
        const auto vertexShader = makeShader(VK_SHADER_STAGE_VERTEX_BIT, tree_vert);
        mPerPixel = makePipeline(mLayout, vertexShader, branch_frag, vsg::ColorBlendState::create());
        mPerVertex = makePipeline(mLayout, vertexShader, leaf_frag, makeBlending());
        mSampler->maxLod = VK_LOD_CLAMP_NONE;
        mLighting->properties.dataVariance = vsg::DYNAMIC_DATA;
        mLightingDescriptor = vsg::DescriptorBuffer::create(mLighting, sLightingBinding);
    }

    void SceneState::setLighting(const Lighting& lighting, const Spt::Vector3& camera)
    {
        LightingBlock block{ .mCameraPosition = camera,
            .mGloss = lighting.mGloss,
            .mAmbientColour = lighting.mAmbientColour,
            .mSunHighlightFactor = lighting.mHasHighlights ? lighting.mSunHighlightFactor : 0,
            .mUnitVectorToSun = lighting.mUnitVectorToSun,
            .mSunColour = lighting.mSunColour,
            .mHasCanopyShadow = lighting.mHasCanopyShadow ? 1.F : 0.F };
        if (lighting.mFog.has_value())
        {
            block.mHasFog = 1;
            block.mFogPower = lighting.mFog->mPower;
            block.mFogColour = lighting.mFog->mColour;
            block.mFogStart = lighting.mFog->mRange.mStart;
            block.mFogEnd = lighting.mFog->mRange.mEnd;
        }
        std::memcpy(mLighting->dataPointer(), &block, sizeof(block));
        mLighting->dirty();
    }

    Scene::Scene(const SceneState& state, const Model& model)
        : mRoot(vsg::Group::create())
    {
        constexpr Spt::ColourWithAlpha white{ .mColour = { .mX = 1, .mY = 1, .mZ = 1 }, .mAlpha = 1 };
        TextureUploads textures(state.mSampler);
        for (const Part& part : model.mParts)
        {
            PartNodes& nodes = mParts.emplace_back();
            nodes.mVertexCount = part.mVertexCount;
            if (part.mTriangles.empty() || part.mVertexCount == 0)
                continue;
            if (std::ranges::max(part.mTriangles) >= part.mVertexCount)
                throw std::runtime_error("a triangle has a corner that doesn't exist");

            nodes.mPixelValues = vsg::vec4Value::create();
            nodes.mPixelValues->properties.dataVariance = vsg::DYNAMIC_DATA;
            nodes.mVertices = vsg::floatArray::create(
                static_cast<std::uint32_t>(part.mVertexCount * (sizeof(Vertex) / sizeof(float))), 0.F);
            nodes.mVertices->properties.dataVariance = vsg::DYNAMIC_DATA;

            const auto indices = vsg::uintArray::create(static_cast<std::uint32_t>(part.mTriangles.size()));
            std::ranges::copy(part.mTriangles, indices->data());
            const auto draw = vsg::VertexIndexDraw::create();
            draw->assignArrays(vsg::DataList{ nodes.mVertices });
            draw->assignIndices(indices);
            draw->indexCount = static_cast<std::uint32_t>(part.mTriangles.size());
            draw->instanceCount = 1;

            const auto descriptors = vsg::DescriptorSet::create(state.mLayout->setLayouts.front(),
                vsg::Descriptors{
                    state.mLightingDescriptor,
                    vsg::DescriptorBuffer::create(nodes.mPixelValues, sPartBinding),
                    vsg::DescriptorImage::create(textures.get(part.mMaterial.mColour, white), sColourBinding),
                    vsg::DescriptorImage::create(
                        textures.get(part.mMaterial.mNormal, Spt::sFlatNormalMap), sNormalBinding),
                    vsg::DescriptorImage::create(
                        textures.get(part.mMaterial.mCanopyPattern, white), sCanopyPatternBinding),
                    vsg::DescriptorImage::create(textures.get(part.mMaterial.mCanopyMask, white), sCanopyMaskBinding),
                });

            const auto material = vsg::StateGroup::create();
            material->add(part.mMaterial.mShading == Shading::PerPixel ? state.mPerPixel : state.mPerVertex);
            material->add(vsg::BindDescriptorSet::create(VK_PIPELINE_BIND_POINT_GRAPHICS, state.mLayout, descriptors));
            material->addChild(draw);
            nodes.mSwitch = vsg::Switch::create();
            nodes.mSwitch->addChild(true, material);
            mRoot->addChild(nodes.mSwitch);
        }
    }

    void Scene::update(const std::vector<DrawnPart>& parts)
    {
        if (parts.size() != mParts.size())
            throw std::runtime_error("the frame doesn't have the parts of the model");
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            const DrawnPart& part = parts[i];
            PartNodes& nodes = mParts[i];
            if (!nodes.mSwitch)
                continue;
            nodes.mSwitch->setAllChildren(part.mIsVisible);
            if (!part.mIsVisible)
                continue;
            if (part.mVertices.size() != nodes.mVertexCount)
                throw std::runtime_error("a part doesn't have the vertices of the model");
            std::memcpy(nodes.mVertices->dataPointer(), part.mVertices.data(), nodes.mVertices->dataSize());
            nodes.mVertices->dirty();
            nodes.mPixelValues->set({ part.mAlphaTest, part.mOpacity, part.mMipmapBias, 0 });
            nodes.mPixelValues->dirty();
        }
    }
}
