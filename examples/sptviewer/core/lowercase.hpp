// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_LOWERCASE_HPP
#define SPTVIEWER_CORE_LOWERCASE_HPP

#include <algorithm>
#include <string>

namespace SptViewer
{
    inline std::string toLowerCase(std::string text)
    {
        std::ranges::transform(text, text.begin(), [](char letter) {
            return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
        });
        return text;
    }
}

#endif
