// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ENGINEEXAMPLE_REPORT_HPP
#define ENGINEEXAMPLE_REPORT_HPP

#include "enginetree.hpp"

#include <string>

namespace EngineExample
{
    // What a game would do with the tree while its player walks away from it
    std::string describe(const TreeModel& tree, const TreeRecord& record, const TreeReference& reference);
}

#endif
