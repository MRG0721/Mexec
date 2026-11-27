// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#pragma once

#include "settings.h"

#include <windows.h>

enum class SettingsDialogResult
{
    Cancelled,
    Accepted
};

SettingsDialogResult ShowSettingsDialog(HWND owner, Settings& settings);
