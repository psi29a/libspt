// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "madeupfile.hpp"

#include "oraclefile.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace SptTest
{
    std::vector<std::byte> bytesFromHex(const std::string& hex)
    {
        std::vector<std::byte> bytes;
        for (std::size_t i = 0; i < hex.size(); i += 2)
            bytes.push_back(static_cast<std::byte>(std::stoi(hex.substr(i, 2), nullptr, 16)));
        return bytes;
    }

    std::vector<std::byte> madeUpFileWith(const std::string& edits)
    {
        static const std::vector<std::byte> unchanged
            = bytesFromHex(readOracle("spt-made-up-file").at(0).at("file"));

        std::vector<std::byte> bytes;
        std::size_t copied = 0;
        const auto copyUntil = [&](std::size_t end) {
            if (end < copied || end > unchanged.size())
                throw std::runtime_error("edits out of order: " + edits);
            std::copy(unchanged.begin() + static_cast<std::ptrdiff_t>(copied),
                unchanged.begin() + static_cast<std::ptrdiff_t>(end), std::back_inserter(bytes));
            copied = end;
        };
        std::istringstream stream(edits);
        for (std::string edit; stream >> edit;)
        {
            const std::size_t removed = edit.find(':') + 1;
            const std::size_t inserted = edit.find(':', removed) + 1;
            const std::size_t position = std::stoul(edit);
            copyUntil(position);
            copied = position + std::stoul(edit.substr(removed));
            std::ranges::copy(bytesFromHex(edit.substr(inserted)), std::back_inserter(bytes));
        }
        copyUntil(unchanged.size());
        return bytes;
    }
}
