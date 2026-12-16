// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GROWTHERROR_HPP
#define LIBSPT_GROWTHERROR_HPP

#include <stdexcept>

namespace Spt
{
    class GrowthError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };
}

#endif
