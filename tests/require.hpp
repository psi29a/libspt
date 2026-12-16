// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_REQUIRE_HPP
#define LIBSPT_TESTS_REQUIRE_HPP

#include <optional>
#include <stdexcept>

namespace SptTest
{
    template <class T>
    T require(const std::optional<T>& value)
    {
        if (!value.has_value())
            throw std::logic_error("missing a value");
        return *value;
    }

    template <class T>
    T& edit(std::optional<T>& value)
    {
        if (!value.has_value())
            throw std::logic_error("missing a value");
        return *value;
    }
}

#endif
