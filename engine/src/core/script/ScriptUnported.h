// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <set>
#include <string>

namespace ie {
// logs the first call of a script function that is not ported yet
void ReportUnported(const char* name);
const std::set<std::string>& UnportedCalled();
}
