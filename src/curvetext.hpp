// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_CURVETEXT_HPP
#define LIBSPT_CURVETEXT_HPP

#include "bytereader.hpp"

#include <spt/treefile.hpp>

namespace Spt
{
    Curve readCurve(ByteReader& reader);
}

#endif
