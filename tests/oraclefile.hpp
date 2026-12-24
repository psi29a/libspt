// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_ORACLEFILE_HPP
#define LIBSPT_TESTS_ORACLEFILE_HPP

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace SptTest
{
    using OracleCase = std::unordered_map<std::string, std::string>;

    std::vector<OracleCase> readOracle(std::string_view name);

    float number(const OracleCase& oracle, const std::string& column);

    std::string unescape(std::string text);

    float floatFromBits(const std::string& hexBits);
}

#endif
