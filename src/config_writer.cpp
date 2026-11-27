// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#include "config_writer.h"

#include <cstring>
#include <initializer_list>
#include <ostream>

namespace
{
const char* const kBindOrder[] =
{
    "+forward",
    "+back",
    "+moveleft",
    "+moveright",
    "+jump;-attack;-attack2;-jump",
    "+duck",
    "+speed",
    "noclip",
    "+reload",
    "drop",
    "+use",
    "+lookatweapon",
    "+attack",
    "+attack2",
    "player_ping",
    "+spray_menu",
    "buymenu",
    "slot1",
    "slot2",
    "slot3",
    "slot4",
    "slot5",
    "slot6",
    "slot7",
    "slot8",
    "slot9",
    "slot10",
    "slot11",
    "slot12",
    "lastinv",
    "vote 1",
    "vote 2",
    "messagemode",
    "messagemode2",
    "+radialradio",
    "radio2",
    "+voicerecord",
    "teammenu",
    "+showscores"
};

bool HasAnySetting(
    const Settings& settings,
    std::initializer_list<const char*> commands)
{
    for (const char* command : commands)
    {
        if (settings.Find(command) != nullptr)
        {
            return true;
        }
    }
    return false;
}

void WriteCommand(
    std::ostream& output,
    const Settings& settings,
    const char* command)
{
    const std::string* value = settings.Find(command);
    if (value != nullptr)
    {
        output << command << ' ' << *value << '\n';
    }
}

void WriteBlock(
    std::ostream& output,
    const Settings& settings,
    const char* comment,
    std::initializer_list<const char*> commands)
{
    if (!HasAnySetting(settings, commands))
    {
        return;
    }

    output << "// " << comment << "\n\n";
    for (const char* command : commands)
    {
        WriteCommand(output, settings, command);
    }
    output << "\n\n";
}

void WriteBinding(
    std::ostream& output,
    const std::string& key,
    const std::string& action)
{
    if (!key.empty())
    {
        output << "bind \"" << key << "\" \"" << action << "\"\n";
    }
}

bool HasBindAction(const BindingSettings& bindings)
{
    for (const char* action : kBindOrder)
    {
        if (bindings.actions.find(action) != bindings.actions.end())
        {
            return true;
        }
    }
    return false;
}

void WriteBindBlock(std::ostream& output, const BindingSettings& bindings)
{
    if (!HasBindAction(bindings) &&
        bindings.jumpKeyOne.empty() &&
        bindings.jumpKeyTwo.empty())
    {
        return;
    }

    output << "// bind\n\n";
    for (const char* action : kBindOrder)
    {
        const auto key = bindings.actions.find(action);
        if (key != bindings.actions.end())
        {
            output << "bind \"" << key->second
                   << "\" \"" << action << "\"\n";
        }

        // Jump bindings historically follow +moveright, even when that
        // action itself is left unset.
        if (std::strcmp(action, "+moveright") == 0)
        {
            WriteBinding(output, bindings.jumpKeyOne, "+jump");
            WriteBinding(output, bindings.jumpKeyTwo, "+jump");
        }
    }
    output << "\n\n";
}

void WriteUnbindBlock(std::ostream& output, const BindingSettings& bindings)
{
    if (bindings.unbindKeys.empty())
    {
        return;
    }

    output << "// unbind\n\n";
    for (const std::string& key : bindings.unbindKeys)
    {
        if (!key.empty())
        {
            output << "unbind \"" << key << "\"\n";
        }
    }
    output << "\n\n";
}
}

bool WriteConfig(std::ostream& output, const Settings& settings)
{
    output << "con_enable 1\n\n\n";

    WriteBlock(
        output,
        settings,
        "viewmodel",
        {
            "viewmodel_presetpos",
            "viewmodel_fov",
            "viewmodel_offset_x",
            "viewmodel_offset_y",
            "viewmodel_offset_z",
            "cl_righthand"
        });

    WriteBindBlock(output, settings.bindings);
    WriteUnbindBlock(output, settings.bindings);

    WriteBlock(
        output,
        settings,
        "crosshair",
        {
            "crosshair",
            "cl_crosshairstyle",
            "cl_crosshair_dynamic_maxdist_splitratio",
            "cl_crosshair_dynamic_splitalpha_innermod",
            "cl_crosshair_dynamic_splitalpha_outermod",
            "cl_crosshair_dynamic_splitdist",
            "cl_crosshairgap_useweaponvalue",
            "cl_crosshair_drawoutline",
            "cl_crosshair_outlinethickness",
            "cl_crosshair_t",
            "cl_crosshairdot",
            "cl_crosshairgap",
            "cl_crosshairsize",
            "cl_crosshairthickness",
            "cl_crosshairusealpha",
            "cl_crosshairalpha",
            "cl_crosshaircolor",
            "cl_crosshaircolor_r",
            "cl_crosshaircolor_g",
            "cl_crosshaircolor_b",
            "cl_crosshair_sniper_width",
            "cl_crosshair_friendly_warning",
            "cl_show_observer_crosshair",
            "cl_observed_bot_crosshair"
        });

    WriteBlock(
        output,
        settings,
        "radar & HUD",
        {
            "cl_radar_always_centered",
            "cl_radar_icon_scale_min",
            "cl_radar_scale",
            "cl_radar_rotate",
            "cl_radar_square_with_scoreboard",
            "cl_hud_radar_scale",
            "hud_showtargetid",
            "hud_scaling",
            "safezonex",
            "safezoney",
            "cl_color",
            "cl_hud_color",
            "cl_showloadout"
        });

    WriteBlock(
        output,
        settings,
        "sound",
        {
            "volume",
            "snd_menumusic_volume",
            "snd_roundstart_volume",
            "snd_roundend_volume",
            "snd_mvp_volume",
            "snd_mapobjective_volume",
            "snd_tensecondwarning_volume",
            "snd_deathcamera_volume",
            "snd_mute_mvp_music_live_players",
            "voice_modenable",
            "snd_mute_losefocus"
        });

    WriteBlock(
        output,
        settings,
        "others",
        {
            "net_graph",
            "fps_max",
            "fps_max_menu",
            "func_break_max_pieces",
            "cl_use_opens_buy_menu",
            "r_drawtracers_firstperson",
            "cl_dm_buyrandomweapons",
            "cl_teamid_overhead_mode",
            "gameinstructor_enable",
            "cl_autohelp",
            "spec_replay_autostart",
            "viewmodel_recoil"
        });

    return output.good();
}
