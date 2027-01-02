// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GROWTH_HPP
#define LIBSPT_GROWTH_HPP

#include "branch.hpp"
#include "curvetable.hpp"
#include "leafmaps.hpp"
#include "levelvalues.hpp"
#include "obstacles.hpp"
#include "randomgenerator.hpp"

#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <utility>
#include <vector>

namespace Spt
{
    template <class Real>
    class Growth
    {
    public:
        Growth(const TreeFile& file, const GrowthSettings& settings);

        void grow();
        Geometry makeBranchGeometry();

        std::int32_t getSeed() const { return mSeed; }
        float getSize() const { return mSize; }
        RandomGenerator& getRandom() { return mRandom; }
        const std::vector<Branch>& getBranches() const { return mBranches; }
        const std::vector<Guide>& getGuides() const { return mGuides; }
        std::vector<GrownLeaf> takeLeaves() { return std::move(mLeaves); }
        const LeafMaps<Real>& getLeafMaps() const { return mLeafMaps; }
        const BranchLevel<Real>& getLevel(const Branch& branch) const { return mLevels[branch.mStart.mLevel]; }

    private:
        Growth(const TreeFile& file, const GrowthSettings& settings, SharedCurves<Real> sharedCurves);

        struct PlaceOnBranch
        {
            Vector3 mPosition;
            Matrix3 mFrame;
            Vector3 mAxis;
            float mRadius;
            float mWindWeight;
        };

        void growBranch(const BranchStart& start);
        void growSections(Branch& branch);
        void growChildBranches(std::size_t branchIndex, std::int32_t count);
        void growLeaves(std::size_t branchIndex, std::int32_t count);
        void growLeaf(std::size_t branchIndex);
        std::int32_t countChildren(const Branch& branch) const;
        void addGuide(std::size_t branchIndex);

        PlaceOnBranch findPlace(const Branch& branch, float position) const;
        bool collides(const Vector3& centre, std::int32_t mapEntry) const;
        void rememberForCollision(const Vector3& centre);
        float shadeOf(const Branch& branch, float x) const;
        float depthAt(const BranchStart& branch, float x) const;
        Vector3 leafNormal(std::size_t branchIndex, const Vector3& centre, const Vector3& place, float variance) const;

        bool isFrondLevel(std::size_t level) const;
        float sectionWindWeight(const Branch& branch, float flexibility, float x) const;

        const TreeFile& mFile;
        const GrowthSettings& mSettings;
        std::int32_t mSeed;
        float mSize = 0;
        std::vector<BranchLevel<Real>> mLevels;
        LeafLevel<Real> mLeafLevel;
        LeafMaps<Real> mLeafMaps;
        RandomGenerator mRandom;
        std::size_t mVertexCount = 0;
        std::size_t mFrondSectionCount = 0;
        std::size_t mTriedLeafCount = 0;
        std::int32_t mNextWindMatrixInput;

        // The default size of its first block differs between platforms
        std::pmr::monotonic_buffer_resource mMemory{ 1024 };
        std::vector<Branch> mBranches;
        std::vector<Guide> mGuides;
        std::vector<GrownLeaf> mLeaves;
        Obstacles<Real> mObstacles;
    };

    extern template class Growth<float>;
    extern template class Growth<double>;
}

#endif
