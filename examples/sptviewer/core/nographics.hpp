// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_NOGRAPHICS_HPP
#define SPTVIEWER_CORE_NOGRAPHICS_HPP

#include <stdexcept>

namespace SptViewer
{
    class NoGraphics : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };
}

#endif
