// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_NAMES_HPP
#define LIBSPT_GAMES_NAMES_HPP

#include <string_view>

namespace Spt
{
    inline std::string_view withoutFolders(std::string_view path)
    {
        return path.substr(path.find_last_of(R"(\/)") + 1);
    }
}

#endif
