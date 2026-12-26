// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_VSG_SCENE_HPP
#define SPTVIEWER_VSG_SCENE_HPP

#include "renderer.hpp"

#include <vsg/core/Array.h>
#include <vsg/core/Value.h>
#include <vsg/core/ref_ptr.h>
#include <vsg/nodes/Group.h>
#include <vsg/nodes/Switch.h>
#include <vsg/state/Descriptor.h>
#include <vsg/state/GraphicsPipeline.h>
#include <vsg/state/PipelineLayout.h>
#include <vsg/state/Sampler.h>

#include <cstddef>
#include <vector>

namespace SptViewer
{
    // What every model shares, so that a new one needs no new pipelines
    class SceneState
    {
    public:
        SceneState();

        void setLighting(const Lighting& lighting, const Spt::Vector3& camera);

    private:
        friend class Scene;

        vsg::ref_ptr<vsg::PipelineLayout> mLayout;
        vsg::ref_ptr<vsg::BindGraphicsPipeline> mPerPixel;
        vsg::ref_ptr<vsg::BindGraphicsPipeline> mPerVertex;
        vsg::ref_ptr<vsg::Sampler> mSampler;
        vsg::ref_ptr<vsg::ubyteArray> mLighting;
        vsg::ref_ptr<vsg::Descriptor> mLightingDescriptor;
    };

    class Scene
    {
    public:
        explicit Scene(const SceneState& state, const Model& model = {});

        const vsg::ref_ptr<vsg::Group>& getRoot() const { return mRoot; }
        void update(const std::vector<DrawnPart>& parts);

    private:
        struct PartNodes
        {
            std::size_t mVertexCount = 0;
            vsg::ref_ptr<vsg::Switch> mSwitch;
            vsg::ref_ptr<vsg::vec4Value> mPixelValues;
            vsg::ref_ptr<vsg::floatArray> mVertices;
        };

        vsg::ref_ptr<vsg::Group> mRoot;
        std::vector<PartNodes> mParts;
    };
}

#endif
