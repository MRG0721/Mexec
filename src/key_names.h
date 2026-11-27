// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#pragma once

#include <string>

std::string KeyNameFromVirtualKey(unsigned int virtualKey);
std::string MouseNameFromMessage(
    unsigned int mouseMessage,
    unsigned int mouseData);
