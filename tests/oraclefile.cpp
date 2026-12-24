// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace SptTest
{
    namespace
    {
        std::vector<std::string> splitAtTabs(std::string_view line)
        {
            std::vector<std::string> values;
            while (true)
            {
                const std::size_t tab = line.find('\t');
                values.emplace_back(line.substr(0, tab));
                if (tab == std::string_view::npos)
                    return values;
                line.remove_prefix(tab + 1);
            }
        }
    }

    std::vector<OracleCase> readOracle(std::string_view name)
    {
        const std::filesystem::path path = std::filesystem::path(LIBSPT_ORACLE_DIR) / std::format("{}.tsv", name);
        std::ifstream file(path);
        if (!file)
            throw std::runtime_error("can't open " + path.string());

        std::vector<std::string> columns;
        std::vector<OracleCase> cases;
        for (std::string line; std::getline(file, line);)
        {
            if (line.starts_with('#'))
                continue;
            const std::vector<std::string> values = splitAtTabs(line);
            if (columns.empty())
            {
                columns = values;
                continue;
            }
            if (values.size() != columns.size())
                throw std::runtime_error("wrong number of columns in " + path.string());
            OracleCase& oracleCase = cases.emplace_back();
            for (std::size_t i = 0; i < columns.size(); ++i)
                oracleCase.emplace(columns[i], values[i]);
        }
        return cases;
    }

    float number(const OracleCase& oracle, const std::string& column)
    {
        return std::stof(oracle.at(column));
    }

    std::string unescape(std::string text)
    {
        for (const auto& [escaped, character] : { std::pair{ "\\t", "\t" }, { "\\n", "\n" }, { "\\r", "\r" } })
        {
            for (std::size_t at = text.find(escaped); at != std::string::npos; at = text.find(escaped, at))
                text.replace(at, 2, character);
        }
        return text;
    }

    float floatFromBits(const std::string& hexBits)
    {
        std::uint32_t bits = 0;
        const char* const end = hexBits.data() + hexBits.size();
        const std::from_chars_result result = std::from_chars(hexBits.data(), end, bits, 16);
        if (result.ec != std::errc() || result.ptr != end)
            throw std::runtime_error("not a float's bits: " + hexBits);
        return std::bit_cast<float>(bits);
    }
}
