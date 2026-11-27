// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#pragma once

#include "settings.h"

#include <iosfwd>

bool WriteConfig(std::ostream& output, const Settings& settings);
