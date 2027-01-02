// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_TREENIF_HPP
#define SPTVIEWER_CORE_TREENIF_HPP

#include "nifwriter.hpp"
#include "options.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "treescene.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace SptViewer
{
    // The branches and leaves that the camera sees, at rest. Throws std::runtime_error when there are none,
    // and for what a NIF can't show
    std::vector<NifObject> makeNifObjects(
        const TreeScene& scene, const OrbitCamera& camera, const FrameSettings& settings, NifLeaves leaves);

    // The same triangles with the same front sides, as strips
    std::vector<std::vector<std::uint16_t>> makeStrips(std::span<const std::uint16_t> triangles);

    // As many parts as it takes to stay within sNifPartLimit, all with the name, texture and alpha test of the first
    std::vector<NifPart> splitIntoParts(
        const NifPart& empty, std::span<const Vertex> vertices, std::span<const std::uint32_t> triangles);
}

#endif
