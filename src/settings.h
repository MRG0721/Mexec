// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#pragma once

#include <map>
#include <string>
#include <vector>

struct BindingSettings
{
    std::map<std::string, std::string> actions;
    std::string jumpKeyOne;
    std::string jumpKeyTwo;
    std::vector<std::string> unbindKeys;
};

struct Settings
{
    std::map<std::string, std::string> values;
    BindingSettings bindings;

    const std::string* Find(const std::string& command) const
    {
        const auto item = values.find(command);
        return item == values.end() ? nullptr : &item->second;
    }

    void Set(const std::string& command, const std::string& value)
    {
        values[command] = value;
    }

    void Clear(const std::string& command)
    {
        values.erase(command);
    }
};
