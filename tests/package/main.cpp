// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/readtree.hpp>
#include <spt/version.hpp>

int main()
{
    try
    {
        Spt::readTree({});
    }
    catch (const Spt::ReadError&)
    {
        return 0;
    }
    return 1;
}
