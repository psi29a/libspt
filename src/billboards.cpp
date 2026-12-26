// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/billboards.hpp>

#include "arithmetic.hpp"
#include "lodfade.hpp"
#include "lods.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/lodchoice.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    namespace
    {
        using Corners = std::array<Vector3, 4>;

        template <class Real>
        float degreesOf(double radians)
        {
            return rounded(Real(rounded(radians)) * Real(sDegreesPerRadian));
        }

        double directionInPlane(float x, float y)
        {
            return std::atan2(static_cast<double>(y), static_cast<double>(x));
        }

        template <class Real>
        Corners cornersFacing(const Bounds& bounds, const Vector3& oppositeOfView)
        {
            const float degrees = degreesOf<Real>(directionInPlane(oppositeOfView.mX, oppositeOfView.mY));
            const SineCosine angle = sineCosineOfDegrees(degrees);
            const auto place = [&](float share) {
                return rounded(Real(bounds.mRadius) * (Real(share) / Real(2))) + 0.f; // never -0
            };
            const float top = bounds.mMaximum.mZ;
            const Vector3 right{ .mX = place(-angle.mSine), .mY = place(angle.mCosine), .mZ = top };
            const Vector3 left{ .mX = place(angle.mSine), .mY = place(-angle.mCosine), .mZ = top };
            return { right, left, Vector3{ .mX = left.mX, .mY = left.mY, .mZ = 0 },
                Vector3{ .mX = right.mX, .mY = right.mY, .mZ = 0 } };
        }

        template <class Real>
        Corners flatCorners(const Bounds& bounds)
        {
            const Vector3& low = bounds.mMinimum;
            const Vector3& high = bounds.mMaximum;
            const float middle = rounded((Real(low.mZ) + Real(high.mZ)) * Real(0.5));
            return { Vector3{ .mX = high.mX, .mY = high.mY, .mZ = middle },
                { .mX = low.mX, .mY = high.mY, .mZ = middle }, { .mX = low.mX, .mY = low.mY, .mZ = middle },
                { .mX = high.mX, .mY = low.mY, .mZ = middle } };
        }

        template <class Real>
        float flatAlphaTest(float height)
        {
            constexpr float fadeStart = 30;
            constexpr float fadeLength = 30;
            const float degrees = degreesOf<Real>(std::asin(static_cast<double>(height)));
            const float hidden = rounded(Real(1) - (Real(degrees) - Real(fadeStart)) / Real(fadeLength));
            if (std::isnan(hidden))
                return sNotANumber;
            return interpolated<Real>(sAlphaTest, sHighestAlphaTest, std::clamp(hidden, 0.f, 1.f));
        }

        template <class Real>
        float viewLevel(const Vector3& oppositeOfView, float halfAView)
        {
            constexpr float fullTurn = 360;
            float degrees = degreesOf<Real>(directionInPlane(-oppositeOfView.mX, -oppositeOfView.mY));
            if (degrees < 0)
                degrees = rounded(Real(degrees) + Real(fullTurn));
            const float share = rounded(Real(degrees) / Real(fullTurn));
            const float last = rounded(Real(1) - Real(halfAView));
            return rounded(Real(halfAView) + Real(share) * (Real(last) - Real(halfAView)));
        }

        struct View
        {
            std::size_t mNumber = 0;
            float mAlphaTest = 0;
        };

        template <class Real>
        std::array<View, 2> fadeBetweenViews(LodFade fade, const Vector3& oppositeOfView, std::int32_t count)
        {
            fade.mWidth = rounded(Real(0.5) / static_cast<Real>(count));
            const float level = viewLevel<Real>(oppositeOfView, fade.mWidth);
            std::array<View, 2> views{ View{}, View{ .mNumber = 0, .mAlphaTest = sHighestAlphaTest } };
            const std::vector<DrawnLod> lods = fadeBetweenLods<Real>(fade, level, count);
            for (std::size_t i = 0; i < std::min(lods.size(), views.size()); ++i)
                views.at(i) = { .mNumber = static_cast<std::size_t>(count) - 1 - lods[i].mLod,
                    .mAlphaTest = lods[i].mAlphaTest };
            return views;
        }

        template <class Real>
        BillboardChoice choose(const TreeFile& file, const Bounds& bounds, float lodLevel,
            const Vector3& oppositeOfView, const BillboardViews& views)
        {
            const LodFade fade = makeLodFade(file);
            const std::size_t leafLods = checkedLodCount(file.mLod.mLeafLodCount, 0);
            const std::vector<DrawnLod> lods
                = fadeBetweenLods<Real>(fade, lodLevel, static_cast<std::int32_t>(leafLods) + 1);
            const auto drawn = std::ranges::find(lods, leafLods, &DrawnLod::mLod);
            BillboardChoice choice;
            if (drawn == lods.end())
                return choice;

            const std::size_t quadCount = file.mCompositeMap.mBillboardQuads.size();
            if (file.mCompositeMap.mHasFlatBillboard)
                choice.mFlat = { .mCorners = flatCorners<Real>(bounds),
                    .mQuad = std::max<std::size_t>(quadCount, 1) - 1,
                    .mAlphaTest = flatAlphaTest<Real>(oppositeOfView.mZ) };

            const Corners corners = cornersFacing<Real>(bounds, oppositeOfView);
            if (views.mCount < 1)
            {
                choice.mFacingCamera = { { .mCorners = corners, .mQuad = 0, .mAlphaTest = drawn->mAlphaTest } };
                return choice;
            }
            const Real range = Real(sHighestAlphaTest) - Real(sAlphaTest);
            const float faded = rounded((Real(drawn->mAlphaTest) - Real(sAlphaTest)) / range);
            const std::array<View, 2> shown = fadeBetweenViews<Real>(fade, oppositeOfView, views.mCount);
            if (views.mShowsNearestOnly)
            {
                const View& nearest = shown[0].mAlphaTest < shown[1].mAlphaTest ? shown[0] : shown[1];
                choice.mFacingCamera = { { .mCorners = corners,
                    .mQuad = nearest.mNumber,
                    .mAlphaTest = rounded(range * Real(faded) + Real(sAlphaTest)) } };
                return choice;
            }
            for (const View& view : shown)
                choice.mFacingCamera.push_back({ .mCorners = corners,
                    .mQuad = view.mNumber,
                    .mAlphaTest = interpolated<Real>(view.mAlphaTest, sHighestAlphaTest, faded) });
            return choice;
        }
    }

    BillboardChoice chooseBillboards(const TreeFile& file, const Bounds& bounds, float lodLevel,
        const Vector3& oppositeOfView, const BillboardViews& views, Game game)
    {
        if (!(lodLevel >= 0 && lodLevel <= 1))
            throw GrowthError("a LOD level is from 0 to 1");
        if (std::isnan(oppositeOfView.mX) || std::isnan(oppositeOfView.mY) || std::isnan(oppositeOfView.mZ))
            throw GrowthError("the camera's direction isn't a number");
        return game == Game::Fallout3 ? choose<float>(file, bounds, lodLevel, oppositeOfView, views)
                                      : choose<double>(file, bounds, lodLevel, oppositeOfView, views);
    }
}
