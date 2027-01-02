// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_NIFWRITER_HPP
#define SPTVIEWER_CORE_NIFWRITER_HPP

#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace SptViewer
{
    // The file counts a part's vertices, triangles and strips in 16 bits
    inline constexpr std::size_t sNifPartLimit = std::numeric_limits<std::uint16_t>::max();

    struct NifPart
    {
        std::string mName;
        std::string mTexture; // from textures\ on
        std::vector<Spt::Vector3> mPositions;
        std::vector<Spt::Vector3> mNormals;
        std::vector<Spt::Vector3> mDirectionsOfV; // the normal map's green
        std::vector<Spt::Vector3> mDirectionsOfU; // the normal map's red
        std::vector<Spt::Vector2> mTextureCoordinates;
        std::vector<float> mShades; // empty for a part without colours
        std::vector<std::vector<std::uint16_t>> mStrips;
        // For leaves, out of 255. Such a part also shows its back
        std::optional<std::uint8_t> mKeepsAlphaAbove;
    };

    // Turns to the camera and stays upright. The part lies around the origin, its front to +z and its top to +y
    struct NifBillboard
    {
        Spt::Vector3 mCentre;
        NifPart mPart;
    };

    using NifObject = std::variant<NifPart, NifBillboard>;

    // A file that Oblivion draws as a static object, as docs/spec/nif-mesh.md describes it.
    // Throws std::length_error for a part above the limit, and std::invalid_argument for one with lists of
    // different lengths
    std::vector<std::byte> makeNif(std::span<const NifObject> objects);
}

#endif
