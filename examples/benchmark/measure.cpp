// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "measure.hpp"

#include "heapcount.hpp"
#include "instructioncounter.hpp"

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/growtree.hpp>
#include <spt/lodchoice.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace SptBenchmark
{
    namespace
    {
        // Keeps the compiler from leaving out work whose result nobody uses
        volatile std::size_t sUsed = 0;

        void use(std::size_t value)
        {
            sUsed = value;
        }

        Cost bestOfBoth(const Cost& left, const Cost& right)
        {
            Cost best = left;
            best.mNanoseconds = std::min(left.mNanoseconds, right.mNanoseconds);
            if (left.mInstructions.has_value() && right.mInstructions.has_value())
                best.mInstructions = std::min(*left.mInstructions, *right.mInstructions);
            return best;
        }

        void add(Cost& total, const Cost& cost)
        {
            total.mNanoseconds += cost.mNanoseconds;
            if (total.mInstructions.has_value() && cost.mInstructions.has_value())
                *total.mInstructions += *cost.mInstructions;
            else
                total.mInstructions.reset();
            total.mAllocations += cost.mAllocations;
            total.mAllocatedBytes += cost.mAllocatedBytes;
        }

        // Each number on its own, so the tree can differ. The costs of one chosen tree would jump when
        // another one gets chosen
        Cost mostOfBoth(const Cost& left, const Cost& right)
        {
            Cost most{ .mNanoseconds = std::max(left.mNanoseconds, right.mNanoseconds),
                .mInstructions = std::nullopt,
                .mAllocations = std::max(left.mAllocations, right.mAllocations),
                .mAllocatedBytes = std::max(left.mAllocatedBytes, right.mAllocatedBytes) };
            if (left.mInstructions.has_value() && right.mInstructions.has_value())
                most.mInstructions = std::max(*left.mInstructions, *right.mInstructions);
            return most;
        }

        template <class Work>
        Cost measureOnce(const InstructionCounter& counter, const Work& work)
        {
            using Clock = std::chrono::steady_clock;
            const HeapCount heapBefore = getHeapCount();
            const std::optional<std::int64_t> instructionsBefore = counter.read();
            const Clock::time_point start = Clock::now();
            work();
            const Clock::time_point end = Clock::now();
            const std::optional<std::int64_t> instructionsAfter = counter.read();
            const HeapCount heapAfter = getHeapCount();

            Cost cost;
            cost.mNanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
            if (instructionsBefore.has_value() && instructionsAfter.has_value())
                cost.mInstructions = *instructionsAfter - *instructionsBefore;
            cost.mAllocations = heapAfter.mAllocations - heapBefore.mAllocations;
            cost.mAllocatedBytes = heapAfter.mBytes - heapBefore.mBytes;
            return cost;
        }

        template <class Work>
        Cost measureBest(const InstructionCounter& counter, int repetitions, const Work& work)
        {
            Cost best = measureOnce(counter, work);
            for (int i = 1; i < repetitions; ++i)
                best = bestOfBoth(best, measureOnce(counter, work));
            return best;
        }

        void chooseLodsAllTheWay(const Spt::TreeFile& file, Spt::Game game)
        {
            constexpr int cameraCount = 1000;
            constexpr bool countsBillboard = true;
            for (int i = 0; i < cameraCount; ++i)
            {
                const float distance
                    = file.mProperties.mFarLodDistance * static_cast<float>(i) / static_cast<float>(cameraCount);
                const float level = Spt::getLodLevel(file, {}, { .mX = distance, .mY = 0, .mZ = 0 });
                use(Spt::chooseLods(file, level, countsBillboard, game).mLeaves.size());
            }
        }

        void blowForAWhile(Spt::Game game)
        {
            constexpr int frameCount = 10'000;
            constexpr float secondsPerFrame = 1.f / 60;
            Spt::DrivenWind wind;
            for (int frame = 0; frame < frameCount; ++frame)
            {
                Spt::advanceWind(wind, 0.5f, secondsPerFrame, {}, game);
                for (const Spt::SwayAngles& angles : wind.mAngles)
                    use(Spt::makeWindMatrix(angles).front() > 0 ? 1 : 0);
            }
        }

        void collideAtManyScales(const Spt::Trunk& trunk, Spt::Game game)
        {
            constexpr int scaleCount = 1000;
            for (int i = 1; i <= scaleCount; ++i)
                use(Spt::makeTrunkCapsule(trunk, static_cast<float>(i) / 100, game).mRadius > 1 ? 1 : 0);
        }
    }

    std::vector<Step> measure(const std::vector<BenchmarkTree>& trees, int repetitions)
    {
        const InstructionCounter counter;
        const Cost nothing{ .mInstructions = 0 };
        Cost reading = nothing;
        Cost growing = nothing;
        Cost mostForOneTree = nothing;
        Cost leafMeshes = nothing;
        Cost lodChoices = nothing;
        Cost collision = nothing;
        for (const BenchmarkTree& tree : trees)
        {
            add(reading,
                measureBest(counter, repetitions, [&] { use(Spt::readTree(tree.mFile).mProperties.mLevels.size()); }));

            Spt::TreeFile file = Spt::readTree(tree.mFile);
            Spt::GrowthSettings settings;
            settings.mGame = tree.mGame;
            Spt::applyGameSetup({ .mBranchDimming = 0.5f, .mLeafDimming = 0.7f }, file, settings);
            const Cost growth = measureBest(
                counter, repetitions, [&] { use(Spt::growTree(file, settings).mBranches.mPositions.size()); });
            add(growing, growth);
            mostForOneTree = mostOfBoth(mostForOneTree, growth);

            const Spt::Tree grown = Spt::growTree(file, settings);
            const bool turnTextureOver = Spt::turnsLeafTextureOver(file);
            add(leafMeshes, measureBest(counter, repetitions, [&] {
                for (std::size_t lod = 0; lod < grown.mLeafLods.size(); ++lod)
                    use(Spt::makeLeafMesh(grown, lod, turnTextureOver).mPositions.size());
            }));
            add(lodChoices, measureBest(counter, repetitions, [&] { chooseLodsAllTheWay(file, tree.mGame); }));
            add(collision, measureBest(counter, repetitions, [&] { collideAtManyScales(grown.mTrunk, tree.mGame); }));
        }
        Cost wind = nothing;
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
            add(wind, measureBest(counter, repetitions, [&] { blowForAWhile(game); }));

        return {
            { .mName = "read", .mCost = reading },
            { .mName = "grow", .mCost = growing },
            { .mName = "grow-most-for-one-tree", .mCost = mostForOneTree },
            { .mName = "leaf-meshes", .mCost = leafMeshes },
            { .mName = "choose-lods-1000x", .mCost = lodChoices },
            { .mName = "trunk-capsule-1000x", .mCost = collision },
            { .mName = "wind-10000-frames", .mCost = wind },
        };
    }
}
