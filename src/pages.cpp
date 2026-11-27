// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#include "pages.h"

#include "key_names.h"
#include "resource.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
const int kUnsetChoiceData = INT_MIN;

// The tables below pair Win32 control IDs with the cfg fields they edit.
// Adding a setting means updating the table, the resource, and the writer.
struct NumericDefinition
{
    int controlId;
    const char* command;
    const wchar_t* description;
    bool isInteger;
    bool hasMinimum;
    bool hasMaximum;
    double minimum;
    double maximum;
};

struct ChoiceOption
{
    const wchar_t* label;
    int value;
};

struct ChoiceDefinition
{
    int controlId;
    const char* command;
    const ChoiceOption* options;
    int count;
};

struct BindingDefinition
{
    int controlId;
    const char* action;
};

struct PageContext
{
    Settings settings;
    std::map<int, std::string> pendingBindingKeys;
    std::vector<std::string> pendingUnbindKeys;
    std::map<HWND, int> pageContentHeights;
    std::map<HWND, int> pageScrollOffsets;
    HWND captureButton;
    int captureControlId;
    HFONT sectionFont;
    HWND propertySheetWindow;
    HHOOK inputHook;
    int pageViewportLeft;
    int pageViewportTop;
    int pageViewportWidth;
    int pageViewportHeight;
};

const UINT_PTR kPropertySheetSubclassId = 1;
const UINT_PTR kPageScrollSubclassId = 2;
const UINT_PTR kPropertySheetFitTimer = 3;
const UINT kCapturedKeyMessage = WM_APP + 37;
const UINT kFitPropertySheetMessage = WM_APP + 38;
const UINT kCapturedMouseMessage = WM_APP + 39;
const wchar_t kCopyrightText[] = L"Copyright (C) 2019 M.R.G.";
const wchar_t* const kPageTitles[] =
{
    L"持枪视角",
    L"按键绑定",
    L"准星设定",
    L"雷达与 HUD",
    L"音频设置",
    L"杂项"
};

// PropertySheet and hook callbacks do not receive our page state directly.
// The dialog is modal, so exactly one context is active at a time.
PageContext* g_activePropertySheetContext = nullptr;

NumericDefinition IntegerField(
    int controlId,
    const char* command,
    const wchar_t* description,
    double minimum,
    double maximum)
{
    NumericDefinition definition =
    {
        controlId,
        command,
        description,
        true,
        true,
        true,
        minimum,
        maximum
    };
    return definition;
}

NumericDefinition UnboundedIntegerField(
    int controlId,
    const char* command,
    const wchar_t* description)
{
    NumericDefinition definition =
    {
        controlId,
        command,
        description,
        true,
        false,
        false,
        0.0,
        0.0
    };
    return definition;
}

NumericDefinition FloatField(
    int controlId,
    const char* command,
    const wchar_t* description,
    double minimum,
    double maximum)
{
    NumericDefinition definition =
    {
        controlId,
        command,
        description,
        false,
        true,
        true,
        minimum,
        maximum
    };
    return definition;
}

NumericDefinition MinimumFloatField(
    int controlId,
    const char* command,
    const wchar_t* description,
    double minimum)
{
    NumericDefinition definition =
    {
        controlId,
        command,
        description,
        false,
        true,
        false,
        minimum,
        0.0
    };
    return definition;
}

NumericDefinition UnboundedFloatField(
    int controlId,
    const char* command,
    const wchar_t* description)
{
    NumericDefinition definition =
    {
        controlId,
        command,
        description,
        false,
        false,
        false,
        0.0,
        0.0
    };
    return definition;
}

const NumericDefinition kViewmodelNumbers[] =
{
    IntegerField(IDC_VIEWMODEL_FOV, "viewmodel_fov", L"fov 设定", 54.0, 68.0),
    FloatField(IDC_VIEWMODEL_OFFSET_X, "viewmodel_offset_x", L"模型 x 轴偏移", -2.0, 2.5),
    FloatField(IDC_VIEWMODEL_OFFSET_Y, "viewmodel_offset_y", L"模型 y 轴偏移", -2.0, 2.0),
    FloatField(IDC_VIEWMODEL_OFFSET_Z, "viewmodel_offset_z", L"模型 z 轴偏移", -2.0, 2.0)
};

const NumericDefinition kCrosshairNumbers[] =
{
    IntegerField(
        IDC_CROSSHAIR_SPLIT_RATIO,
        "cl_crosshair_dynamic_maxdist_splitratio",
        L"动态准星最大分离距离的比例",
        0.0,
        1.0),
    IntegerField(
        IDC_CROSSHAIR_INNER_ALPHA,
        "cl_crosshair_dynamic_splitalpha_innermod",
        L"动态准星内部分离部分的透明度",
        0.0,
        1.0),
    IntegerField(
        IDC_CROSSHAIR_OUTER_ALPHA,
        "cl_crosshair_dynamic_splitalpha_outermod",
        L"动态准星外部分离部分的透明度",
        0.0,
        1.0),
    UnboundedFloatField(
        IDC_CROSSHAIR_SPLIT_DISTANCE,
        "cl_crosshair_dynamic_splitdist",
        L"动态准星分离距离"),
    MinimumFloatField(
        IDC_CROSSHAIR_SIZE,
        "cl_crosshairsize",
        L"设置准星长短",
        0.0),
    MinimumFloatField(
        IDC_CROSSHAIR_THICKNESS,
        "cl_crosshairthickness",
        L"设置准星粗细",
        0.0),
    UnboundedFloatField(
        IDC_CROSSHAIR_GAP,
        "cl_crosshairgap",
        L"准星间距"),
    IntegerField(
        IDC_CROSSHAIR_ALPHA,
        "cl_crosshairalpha",
        L"设置准星透明度数值",
        0.0,
        255.0),
    MinimumFloatField(
        IDC_CROSSHAIR_SNIPER_WIDTH,
        "cl_crosshair_sniper_width",
        L"AWP准星粗细",
        0.0)
};

const NumericDefinition kCrosshairOutlineNumbers[] =
{
    UnboundedFloatField(
        IDC_CROSSHAIR_OUTLINE_THICKNESS,
        "cl_crosshair_outlinethickness",
        L"准星轮廓粗细")
};

const NumericDefinition kCrosshairColorNumbers[] =
{
    IntegerField(
        IDC_CROSSHAIR_COLOR_R,
        "cl_crosshaircolor_r",
        L"设置红色值",
        0.0,
        255.0),
    IntegerField(
        IDC_CROSSHAIR_COLOR_G,
        "cl_crosshaircolor_g",
        L"设置绿色值",
        0.0,
        255.0),
    IntegerField(
        IDC_CROSSHAIR_COLOR_B,
        "cl_crosshaircolor_b",
        L"设置蓝色值",
        0.0,
        255.0)
};

const NumericDefinition kRadarNumbers[] =
{
    FloatField(IDC_RADAR_ICON_SCALE, "cl_radar_icon_scale_min", L"雷达图标的最小缩放比例", 0.0, 1.0),
    FloatField(IDC_RADAR_SCALE, "cl_radar_scale", L"雷达的缩放比例", 0.0, 1.0),
    FloatField(IDC_HUD_RADAR_SCALE, "cl_hud_radar_scale", L"HUD雷达的缩放比例", 0.0, 1.0),
    FloatField(IDC_HUD_SCALING, "hud_scaling", L"设置HUD缩放比例", 0.5, 0.95),
    UnboundedFloatField(IDC_SAFEZONE_X, "safezonex", L"HUD水平偏移"),
    UnboundedFloatField(IDC_SAFEZONE_Y, "safezoney", L"HUD垂直偏移")
};

const NumericDefinition kSoundNumbers[] =
{
    FloatField(IDC_SOUND_VOLUME, "volume", L"主音量", 0.0, 1.0),
    FloatField(IDC_MENU_MUSIC_VOLUME, "snd_menumusic_volume", L"主菜单音乐音量", 0.0, 1.0),
    FloatField(IDC_ROUND_START_VOLUME, "snd_roundstart_volume", L"回合开始音量", 0.0, 1.0),
    FloatField(IDC_ROUND_END_VOLUME, "snd_roundend_volume", L"回合结束音量", 0.0, 1.0),
    FloatField(IDC_MVP_VOLUME, "snd_mvp_volume", L"MVP音量", 0.0, 1.0),
    FloatField(IDC_MAP_OBJECTIVE_VOLUME, "snd_mapobjective_volume", L"炸弹、人质音量", 0.0, 1.0),
    FloatField(IDC_TEN_SECOND_VOLUME, "snd_tensecondwarning_volume", L"十秒警告", 0.0, 1.0),
    FloatField(IDC_DEATHCAM_VOLUME, "snd_deathcamera_volume", L"死亡视角", 0.0, 1.0)
};

const NumericDefinition kOthersNumbers[] =
{
    IntegerField(IDC_FPS_MAX, "fps_max", L"对局帧率限制", 0.0, 1000.0),
    IntegerField(IDC_FPS_MAX_MENU, "fps_max_menu", L"菜单帧率限制", 0.0, 1000.0),
    UnboundedIntegerField(
        IDC_BREAK_PIECES,
        "func_break_max_pieces",
        L"可破坏物体破碎时最大碎片数"),
    IntegerField(IDC_TEAM_ID_OVERHEAD, "cl_teamid_overhead_mode", L"隔墙显示队友位置", 0.0, 3.0)
};

const ChoiceOption kYesNoOptions[] =
{
    { L"是", 1 },
    { L"否", 0 }
};

const ChoiceOption kYesNoZeroOneOptions[] =
{
    { L"是", 0 },
    { L"否", 1 }
};

const ChoiceOption kPresetOptions[] =
{
    { L"自定义", 0 },
    { L"默认", 1 },
    { L"写实", 2 },
    { L"经典", 3 }
};

const ChoiceOption kCrosshairStyleOptions[] =
{
    { L"默认", 0 },
    { L"默认静态", 1 },
    { L"经典", 2 },
    { L"经典动态", 3 },
    { L"经典静态", 4 }
};

const ChoiceOption kCrosshairColorOptions[] =
{
    { L"红", 0 },
    { L"绿", 1 },
    { L"黄", 2 },
    { L"蓝", 3 },
    { L"青", 4 },
    { L"自定义", 5 }
};

const ChoiceOption kObserverOptions[] =
{
    { L"关闭", 0 },
    { L"好友及队友", 1 },
    { L"所有人", 2 }
};

const ChoiceOption kObservedBotOptions[] =
{
    { L"总是", 0 },
    { L"当我可接管时", 1 },
    { L"从不", 2 }
};

const ChoiceOption kPlayerColorOptions[] =
{
    { L"黄色", 0 },
    { L"紫色", 1 },
    { L"绿色", 2 },
    { L"蓝色", 3 },
    { L"橙色", 4 }
};

const ChoiceOption kHudColorOptions[] =
{
    { L"队伍颜色", 0 },
    { L"白色", 1 },
    { L"亮白色", 2 },
    { L"淡蓝色", 3 },
    { L"蓝色", 4 },
    { L"紫色", 5 },
    { L"红色", 6 },
    { L"橙色", 7 },
    { L"黄色", 8 },
    { L"绿色", 9 },
    { L"浅绿色", 10 },
    { L"粉红色", 11 },
    { L"队友颜色", 12 }
};

const ChoiceDefinition kViewmodelChoices[] =
{
    {
        IDC_VIEWMODEL_PRESET,
        "viewmodel_presetpos",
        kPresetOptions,
        _countof(kPresetOptions)
    },
    {
        IDC_VIEWMODEL_RIGHT_HAND,
        "cl_righthand",
        kYesNoOptions,
        _countof(kYesNoOptions)
    }
};

const ChoiceDefinition kCrosshairChoices[] =
{
    {
        IDC_CROSSHAIR_ENABLED,
        "crosshair",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_STYLE,
        "cl_crosshairstyle",
        kCrosshairStyleOptions,
        _countof(kCrosshairStyleOptions)
    },
    {
        IDC_CROSSHAIR_WEAPON_GAP,
        "cl_crosshairgap_useweaponvalue",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_DRAW_OUTLINE,
        "cl_crosshair_drawoutline",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_T_SHAPE,
        "cl_crosshair_t",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_DOT,
        "cl_crosshairdot",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_USE_ALPHA,
        "cl_crosshairusealpha",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_COLOR,
        "cl_crosshaircolor",
        kCrosshairColorOptions,
        _countof(kCrosshairColorOptions)
    },
    {
        IDC_CROSSHAIR_FRIENDLY_WARNING,
        "cl_crosshair_friendly_warning",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_CROSSHAIR_OBSERVER,
        "cl_show_observer_crosshair",
        kObserverOptions,
        _countof(kObserverOptions)
    },
    {
        IDC_CROSSHAIR_BOT,
        "cl_observed_bot_crosshair",
        kObservedBotOptions,
        _countof(kObservedBotOptions)
    }
};

const ChoiceDefinition kRadarChoices[] =
{
    {
        IDC_RADAR_CENTERED,
        "cl_radar_always_centered",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_RADAR_ROTATE,
        "cl_radar_rotate",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_RADAR_SQUARE,
        "cl_radar_square_with_scoreboard",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_HUD_SHOW_TARGET_ID,
        "hud_showtargetid",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_PLAYER_COLOR,
        "cl_color",
        kPlayerColorOptions,
        _countof(kPlayerColorOptions)
    },
    {
        IDC_HUD_COLOR,
        "cl_hud_color",
        kHudColorOptions,
        _countof(kHudColorOptions)
    },
    {
        IDC_SHOW_LOADOUT,
        "cl_showloadout",
        kYesNoOptions,
        _countof(kYesNoOptions)
    }
};

const ChoiceDefinition kSoundChoices[] =
{
    {
        IDC_MUTE_MVP_LIVE,
        "snd_mute_mvp_music_live_players",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_VOICE_ENABLE,
        "voice_modenable",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_MUTE_WHEN_FOCUS_LOST,
        "snd_mute_losefocus",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
};

const ChoiceDefinition kOthersChoices[] =
{
    {
        IDC_NET_GRAPH,
        "net_graph",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_OPEN_BUY_MENU,
        "cl_use_opens_buy_menu",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_FIRST_PERSON_TRACERS,
        "r_drawtracers_firstperson",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_RANDOM_DEATHMATCH_WEAPONS,
        "cl_dm_buyrandomweapons",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_GAME_INSTRUCTOR,
        "gameinstructor_enable",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_AUTOHELP,
        "cl_autohelp",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_REPLAY_AUTOSTART,
        "spec_replay_autostart",
        kYesNoOptions,
        _countof(kYesNoOptions)
    },
    {
        IDC_VIEWMODEL_RECOIL,
        "viewmodel_recoil",
        kYesNoZeroOneOptions,
        _countof(kYesNoZeroOneOptions)
    }
};

const BindingDefinition kBindingDefinitions[] =
{
    { IDC_BIND_FORWARD, "+forward" },
    { IDC_BIND_BACK, "+back" },
    { IDC_BIND_LEFT, "+moveleft" },
    { IDC_BIND_RIGHT, "+moveright" },
    { IDC_BIND_JUMPTHROW, "+jump;-attack;-attack2;-jump" },
    { IDC_BIND_DUCK, "+duck" },
    { IDC_BIND_SPEED, "+speed" },
    { IDC_BIND_NOCLIP, "noclip" },
    { IDC_BIND_RELOAD, "+reload" },
    { IDC_BIND_DROP, "drop" },
    { IDC_BIND_USE, "+use" },
    { IDC_BIND_LOOKATWEAPON, "+lookatweapon" },
    { IDC_BIND_ATTACK, "+attack" },
    { IDC_BIND_ATTACK2, "+attack2" },
    { IDC_BIND_PLAYER_PING, "player_ping" },
    { IDC_BIND_SPRAY_MENU, "+spray_menu" },
    { IDC_BIND_BUYMENU, "buymenu" },
    { IDC_BIND_SLOT1, "slot1" },
    { IDC_BIND_SLOT2, "slot2" },
    { IDC_BIND_SLOT3, "slot3" },
    { IDC_BIND_SLOT4, "slot4" },
    { IDC_BIND_SLOT5, "slot5" },
    { IDC_BIND_SLOT6, "slot6" },
    { IDC_BIND_SLOT7, "slot7" },
    { IDC_BIND_SLOT8, "slot8" },
    { IDC_BIND_SLOT9, "slot9" },
    { IDC_BIND_SLOT10, "slot10" },
    { IDC_BIND_SLOT11, "slot11" },
    { IDC_BIND_SLOT12, "slot12" },
    { IDC_BIND_LASTINV, "lastinv" },
    { IDC_BIND_VOTE_YES, "vote 1" },
    { IDC_BIND_VOTE_NO, "vote 2" },
    { IDC_BIND_MESSAGEMODE, "messagemode" },
    { IDC_BIND_TEAM_MESSAGEMODE, "messagemode2" },
    { IDC_BIND_RADIAL_RADIO, "+radialradio" },
    { IDC_BIND_RADIO2, "radio2" },
    { IDC_BIND_VOICE, "+voicerecord" },
    { IDC_BIND_TEAMMENU, "teammenu" },
    { IDC_BIND_SHOWSCORES, "+showscores" }
};

const int kBindingSectionHeaderIds[] =
{
    IDC_SECTION_MOVEMENT,
    IDC_SECTION_ACTIONS,
    IDC_SECTION_WEAPONS,
    IDC_SECTION_TEAM,
    IDC_SECTION_UNBIND
};

const int kOthersSectionHeaderIds[] =
{
    IDC_SECTION_PERFORMANCE,
    IDC_SECTION_PREFERENCES
};

std::wstring WidenAscii(const std::string& text)
{
    return std::wstring(text.begin(), text.end());
}

std::wstring GetControlText(HWND dialog, int controlId)
{
    wchar_t text[128] = {};
    GetDlgItemTextW(dialog, controlId, text, _countof(text));
    return text;
}

std::wstring Trim(const std::wstring& text)
{
    std::size_t first = 0;
    while (first < text.size() &&
           std::iswspace(static_cast<wint_t>(text[first])) != 0)
    {
        ++first;
    }

    std::size_t last = text.size();
    while (last > first &&
           std::iswspace(static_cast<wint_t>(text[last - 1])) != 0)
    {
        --last;
    }
    return text.substr(first, last - first);
}

void SetEditLimits(HWND dialog)
{
    const int edits[] =
    {
        IDC_VIEWMODEL_FOV,
        IDC_VIEWMODEL_OFFSET_X,
        IDC_VIEWMODEL_OFFSET_Y,
        IDC_VIEWMODEL_OFFSET_Z,
        IDC_CROSSHAIR_SPLIT_RATIO,
        IDC_CROSSHAIR_INNER_ALPHA,
        IDC_CROSSHAIR_OUTER_ALPHA,
        IDC_CROSSHAIR_SPLIT_DISTANCE,
        IDC_CROSSHAIR_OUTLINE_THICKNESS,
        IDC_CROSSHAIR_GAP,
        IDC_CROSSHAIR_SIZE,
        IDC_CROSSHAIR_THICKNESS,
        IDC_CROSSHAIR_ALPHA,
        IDC_CROSSHAIR_COLOR_R,
        IDC_CROSSHAIR_COLOR_G,
        IDC_CROSSHAIR_COLOR_B,
        IDC_CROSSHAIR_SNIPER_WIDTH,
        IDC_RADAR_ICON_SCALE,
        IDC_RADAR_SCALE,
        IDC_HUD_RADAR_SCALE,
        IDC_HUD_SCALING,
        IDC_SAFEZONE_X,
        IDC_SAFEZONE_Y,
        IDC_SOUND_VOLUME,
        IDC_MENU_MUSIC_VOLUME,
        IDC_ROUND_START_VOLUME,
        IDC_ROUND_END_VOLUME,
        IDC_MVP_VOLUME,
        IDC_MAP_OBJECTIVE_VOLUME,
        IDC_TEN_SECOND_VOLUME,
        IDC_DEATHCAM_VOLUME,
        IDC_FPS_MAX,
        IDC_FPS_MAX_MENU,
        IDC_BREAK_PIECES,
        IDC_TEAM_ID_OVERHEAD
    };

    for (int controlId : edits)
    {
        HWND control = GetDlgItem(dialog, controlId);
        if (control != nullptr)
        {
            SendMessageW(control, EM_SETLIMITTEXT, 63, 0);
        }
    }
}

HFONT EnsureSectionFont(HWND dialog, PageContext* context)
{
    if (context->sectionFont != nullptr)
    {
        return context->sectionFont;
    }

    LOGFONTW logFont = {};
    HFONT baseFont = reinterpret_cast<HFONT>(
        SendMessageW(dialog, WM_GETFONT, 0, 0));
    if (baseFont == nullptr ||
        GetObjectW(baseFont, sizeof(logFont), &logFont) == 0)
    {
        HDC screen = GetDC(dialog);
        const int dpi = screen != nullptr
            ? GetDeviceCaps(screen, LOGPIXELSY)
            : 96;
        if (screen != nullptr)
        {
            ReleaseDC(dialog, screen);
        }
        ZeroMemory(&logFont, sizeof(logFont));
        logFont.lfHeight = -MulDiv(11, dpi, 72);
        logFont.lfWeight = FW_SEMIBOLD;
        logFont.lfCharSet = DEFAULT_CHARSET;
        logFont.lfQuality = CLEARTYPE_QUALITY;
        lstrcpynW(
            logFont.lfFaceName,
            L"Microsoft YaHei UI",
            LF_FACESIZE);
    }
    else
    {
        logFont.lfHeight = MulDiv(logFont.lfHeight, 11, 9);
        logFont.lfWeight = FW_SEMIBOLD;
        logFont.lfQuality = CLEARTYPE_QUALITY;
    }

    context->sectionFont = CreateFontIndirectW(&logFont);
    return context->sectionFont;
}

void ApplySectionFonts(
    HWND dialog,
    PageContext* context,
    const int* headerIds,
    int count)
{
    HFONT font = EnsureSectionFont(dialog, context);
    if (font == nullptr)
    {
        return;
    }

    for (int index = 0; index < count; ++index)
    {
        HWND header = GetDlgItem(dialog, headerIds[index]);
        if (header != nullptr)
        {
            SendMessageW(
                header,
                WM_SETFONT,
                reinterpret_cast<WPARAM>(font),
                TRUE);
        }
    }
}

int MeasurePageContentHeight(HWND dialog)
{
    RECT client = {};
    GetClientRect(dialog, &client);
    int contentHeight = client.bottom;
    int childBottom = 0;

    for (HWND child = GetWindow(dialog, GW_CHILD);
         child != nullptr;
         child = GetWindow(child, GW_HWNDNEXT))
    {
        RECT childRectangle = {};
        if (!GetWindowRect(child, &childRectangle))
        {
            continue;
        }
        MapWindowPoints(
            HWND_DESKTOP,
            dialog,
            reinterpret_cast<POINT*>(&childRectangle),
            2);
        if (childRectangle.bottom > childBottom)
        {
            childBottom = childRectangle.bottom;
        }
    }

    if (childBottom + 8 > contentHeight)
    {
        contentHeight = childBottom + 8;
    }
    return contentHeight;
}

int PageScrollMaximum(HWND dialog, PageContext* context)
{
    const auto content = context->pageContentHeights.find(dialog);
    if (content == context->pageContentHeights.end())
    {
        return 0;
    }

    RECT client = {};
    GetClientRect(dialog, &client);
    return content->second > client.bottom
        ? content->second - client.bottom
        : 0;
}

void SetPageScrollPosition(
    HWND dialog,
    PageContext* context,
    int requestedPosition)
{
    const int maximum = PageScrollMaximum(dialog, context);
    if (requestedPosition < 0)
    {
        requestedPosition = 0;
    }
    if (requestedPosition > maximum)
    {
        requestedPosition = maximum;
    }

    const int previousPosition = context->pageScrollOffsets[dialog];
    if (previousPosition != requestedPosition)
    {
        ScrollWindowEx(
            dialog,
            0,
            previousPosition - requestedPosition,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            SW_INVALIDATE | SW_ERASE | SW_SCROLLCHILDREN);
        context->pageScrollOffsets[dialog] = requestedPosition;
        UpdateWindow(dialog);
    }

    SCROLLINFO scroll = {};
    scroll.cbSize = sizeof(scroll);
    scroll.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    scroll.nMin = 0;
    scroll.nMax =
        context->pageContentHeights[dialog] > 0
            ? context->pageContentHeights[dialog] - 1
            : 0;
    RECT client = {};
    GetClientRect(dialog, &client);
    scroll.nPage = static_cast<UINT>(client.bottom);
    scroll.nPos = requestedPosition;
    SetScrollInfo(dialog, SB_VERT, &scroll, TRUE);
}

void FitPageViewport(HWND dialog, PageContext* context)
{
    if (context->pageViewportWidth <= 0 ||
        context->pageViewportHeight <= 0)
    {
        return;
    }

    if (context->pageContentHeights.find(dialog) ==
        context->pageContentHeights.end())
    {
        context->pageContentHeights[dialog] =
            MeasurePageContentHeight(dialog);
        context->pageScrollOffsets[dialog] = 0;
    }

    const int previousPosition = context->pageScrollOffsets[dialog];
    if (previousPosition != 0)
    {
        ScrollWindowEx(
            dialog,
            0,
            previousPosition,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            SW_INVALIDATE | SW_ERASE | SW_SCROLLCHILDREN);
        context->pageScrollOffsets[dialog] = 0;
    }

    LONG_PTR style = GetWindowLongPtrW(dialog, GWL_STYLE);
    if ((style & WS_VSCROLL) == 0)
    {
        SetWindowLongPtrW(dialog, GWL_STYLE, style | WS_VSCROLL);
    }

    SetWindowPos(
        dialog,
        nullptr,
        context->pageViewportLeft,
        context->pageViewportTop,
        context->pageViewportWidth,
        context->pageViewportHeight,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    SetPageScrollPosition(dialog, context, 0);
}

void ConfigurePropertySheetTabs(
    HWND tabControl,
    HWND sheet,
    HWND currentPage)
{
    HFONT font = nullptr;
    if (currentPage != nullptr)
    {
        font = reinterpret_cast<HFONT>(
            SendMessageW(currentPage, WM_GETFONT, 0, 0));
    }
    if (font == nullptr)
    {
        font = reinterpret_cast<HFONT>(
            SendMessageW(sheet, WM_GETFONT, 0, 0));
    }
    if (font == nullptr)
    {
        font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    }
    SendMessageW(tabControl, WM_SETFONT,
                 reinterpret_cast<WPARAM>(font), TRUE);

    const int tabCount = TabCtrl_GetItemCount(tabControl);
    for (int index = 0;
         index < tabCount && index < _countof(kPageTitles);
         ++index)
    {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<LPWSTR>(kPageTitles[index]);
        SendMessageW(
            tabControl,
            TCM_SETITEMW,
            index,
            reinterpret_cast<LPARAM>(&item));
    }

    RECT client = {};
    GetClientRect(tabControl, &client);
    if (client.right > 0 && tabCount > 0)
    {
        const int itemWidth = client.right / (tabCount + 1);
        SendMessageW(
            tabControl,
            TCM_SETMINTABWIDTH,
            0,
            itemWidth);
        InvalidateRect(tabControl, nullptr, TRUE);
    }
}

HWND EnsureCopyrightLabel(HWND sheet)
{
    HWND label = GetDlgItem(sheet, IDC_COPYRIGHT);
    if (label != nullptr)
    {
        return label;
    }

    return CreateWindowExW(
        0,
        L"STATIC",
        kCopyrightText,
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0,
        0,
        10,
        10,
        sheet,
        reinterpret_cast<HMENU>(
            static_cast<INT_PTR>(IDC_COPYRIGHT)),
        GetModuleHandleW(nullptr),
        nullptr);
}

// Win32 property sheets do not reflow their tab, page, or button children
// after the dialog is resized, so resize each part explicitly.
void FitPropertySheetWindow(HWND sheet, PageContext* context)
{
    context->propertySheetWindow = sheet;

    RECT workArea = {};
    if (!SystemParametersInfoW(
            SPI_GETWORKAREA,
            0,
            &workArea,
            0))
    {
        workArea.right = GetSystemMetrics(SM_CXSCREEN);
        workArea.bottom = GetSystemMetrics(SM_CYSCREEN);
    }

    // Capture the standard layout before resizing the property sheet.
    RECT sheetWindow = {};
    GetWindowRect(sheet, &sheetWindow);
    RECT originalClient = {};
    GetClientRect(sheet, &originalClient);
    const int sheetWidth = sheetWindow.right - sheetWindow.left;
    const int sheetHeight = sheetWindow.bottom - sheetWindow.top;
    const int maximumHeight =
        workArea.bottom - workArea.top - 24;
    HWND tabControl = reinterpret_cast<HWND>(
        SendMessageW(sheet, PSM_GETTABCONTROL, 0, 0));
    HWND okButton = GetDlgItem(sheet, IDOK);
    HWND cancelButton = GetDlgItem(sheet, IDCANCEL);
    if (tabControl == nullptr ||
        okButton == nullptr ||
        cancelButton == nullptr)
    {
        return;
    }

    HWND currentPage = reinterpret_cast<HWND>(
        SendMessageW(sheet, PSM_GETCURRENTPAGEHWND, 0, 0));
    ConfigurePropertySheetTabs(tabControl, sheet, currentPage);

    RECT tabRectangle = {};
    RECT okRectangle = {};
    RECT cancelRectangle = {};
    GetWindowRect(tabControl, &tabRectangle);
    GetWindowRect(okButton, &okRectangle);
    GetWindowRect(cancelButton, &cancelRectangle);
    MapWindowPoints(
        HWND_DESKTOP,
        sheet,
        reinterpret_cast<POINT*>(&tabRectangle),
        2);
    MapWindowPoints(
        HWND_DESKTOP,
        sheet,
        reinterpret_cast<POINT*>(&okRectangle),
        2);
    MapWindowPoints(
        HWND_DESKTOP,
        sheet,
        reinterpret_cast<POINT*>(&cancelRectangle),
        2);

    const int tabTop = tabRectangle.top;
    const int buttonHeight = okRectangle.bottom - okRectangle.top;
    const int originalBottomMargin =
        originalClient.bottom - okRectangle.bottom;
    const int pageLeft = tabRectangle.left + 3;
    const int pageWidth = tabRectangle.right - tabRectangle.left - 8;

    // Keep the whole dialog inside the desktop work area.
    if (sheetHeight > maximumHeight && maximumHeight > 200)
    {
        const int left = workArea.left +
            (workArea.right - workArea.left - sheetWidth) / 2;
        const int top = workArea.top + 12;
        SetWindowPos(
            sheet,
            nullptr,
            left,
            top,
            sheetWidth,
            maximumHeight,
            SWP_NOZORDER | SWP_NOACTIVATE);
    }

    RECT client = {};
    GetClientRect(sheet, &client);
    const int buttonTop =
        client.bottom - originalBottomMargin - buttonHeight;
    const int pageTop = tabTop + 24;
    const int viewportHeight = buttonTop - pageTop - 10;
    const int tabHeight = buttonTop - tabTop - 10;
    if (viewportHeight <= 0 || tabHeight <= 0)
    {
        return;
    }

    // Place the custom copyright label in the otherwise empty button row.
    HWND copyright = EnsureCopyrightLabel(sheet);
    if (copyright != nullptr)
    {
        HFONT sheetFont = reinterpret_cast<HFONT>(
            SendMessageW(sheet, WM_GETFONT, 0, 0));
        if (sheetFont != nullptr)
        {
            SendMessageW(
                copyright,
                WM_SETFONT,
                reinterpret_cast<WPARAM>(sheetFont),
                TRUE);
        }
        const int copyrightLeft = 14;
        const int copyrightWidth =
            okRectangle.left - copyrightLeft - 12;
        if (copyrightWidth > 0)
        {
            SetWindowPos(
                copyright,
                nullptr,
                copyrightLeft,
                buttonTop,
                copyrightWidth,
                buttonHeight,
                SWP_NOZORDER |
                    SWP_NOACTIVATE |
                    SWP_SHOWWINDOW);
        }
    }

    // The standard property-sheet procedure will not move these children.
    SetWindowPos(
        tabControl,
        nullptr,
        tabRectangle.left,
        tabTop,
        tabRectangle.right - tabRectangle.left,
        tabHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(
        okButton,
        nullptr,
        okRectangle.left,
        buttonTop,
        okRectangle.right - okRectangle.left,
        buttonHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(
        cancelButton,
        nullptr,
        cancelRectangle.left,
        buttonTop,
        cancelRectangle.right - cancelRectangle.left,
        buttonHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);

    context->pageViewportLeft = pageLeft;
    context->pageViewportTop = pageTop;
    context->pageViewportWidth = pageWidth;
    context->pageViewportHeight = viewportHeight;
    if (currentPage != nullptr)
    {
        FitPageViewport(currentPage, context);
    }
}

// The page template stays compact; taller pages scroll their child controls.
LRESULT CALLBACK PageScrollProc(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR subclassId,
    DWORD_PTR referenceData)
{
    PageContext* context = reinterpret_cast<PageContext*>(referenceData);
    if (message == WM_SIZE)
    {
        SetPageScrollPosition(
            window,
            context,
            context->pageScrollOffsets[window]);
        return DefSubclassProc(window, message, wParam, lParam);
    }

    if (message == WM_VSCROLL)
    {
        const int current = context->pageScrollOffsets[window];
        const int maximum = PageScrollMaximum(window, context);
        RECT client = {};
        GetClientRect(window, &client);
        int requested = current;

        switch (LOWORD(wParam))
        {
        case SB_TOP:
            requested = 0;
            break;
        case SB_BOTTOM:
            requested = maximum;
            break;
        case SB_LINEUP:
            requested -= 20;
            break;
        case SB_LINEDOWN:
            requested += 20;
            break;
        case SB_PAGEUP:
            requested -= client.bottom;
            break;
        case SB_PAGEDOWN:
            requested += client.bottom;
            break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK:
        {
            SCROLLINFO scroll = {};
            scroll.cbSize = sizeof(scroll);
            scroll.fMask = SIF_TRACKPOS;
            if (GetScrollInfo(window, SB_VERT, &scroll))
            {
                requested = scroll.nTrackPos;
            }
            break;
        }
        default:
            break;
        }

        SetPageScrollPosition(window, context, requested);
        return 0;
    }

    if (message == WM_MOUSEWHEEL)
    {
        const int delta = static_cast<short>(HIWORD(wParam));
        const int current = context->pageScrollOffsets[window];
        SetPageScrollPosition(
            window,
            context,
            current - (delta / WHEEL_DELTA) * 60);
        return 0;
    }

    if (message == WM_NCDESTROY)
    {
        RemoveWindowSubclass(window, PageScrollProc, subclassId);
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

void PrepareScrollablePage(HWND dialog, PageContext* context)
{
    if (context->pageContentHeights.find(dialog) ==
        context->pageContentHeights.end())
    {
        context->pageContentHeights[dialog] =
            MeasurePageContentHeight(dialog);
        context->pageScrollOffsets[dialog] = 0;
    }

    SetWindowSubclass(
        dialog,
        PageScrollProc,
        kPageScrollSubclassId,
        reinterpret_cast<DWORD_PTR>(context));

    if (context->propertySheetWindow == GetParent(dialog))
    {
        FitPageViewport(dialog, context);
    }
}

void PopulateChoice(HWND dialog, const ChoiceDefinition& definition)
{
    HWND combo = GetDlgItem(dialog, definition.controlId);
    if (combo == nullptr || ComboBox_GetCount(combo) != 0)
    {
        return;
    }

    const int unsetItem = ComboBox_AddString(combo, L"未设置");
    ComboBox_SetItemData(combo, unsetItem, kUnsetChoiceData);

    for (int index = 0; index < definition.count; ++index)
    {
        const ChoiceOption& option = definition.options[index];
        const int item = ComboBox_AddString(combo, option.label);
        ComboBox_SetItemData(combo, item, option.value);
    }
    ComboBox_SetCurSel(combo, 0);
}

void PopulateChoices(
    HWND dialog,
    const ChoiceDefinition* definitions,
    int count)
{
    for (int index = 0; index < count; ++index)
    {
        PopulateChoice(dialog, definitions[index]);
    }
}

void LoadNumericFields(
    HWND dialog,
    const Settings& settings,
    const NumericDefinition* fields,
    int count)
{
    for (int index = 0; index < count; ++index)
    {
        const NumericDefinition& field = fields[index];
        const std::string* value = settings.Find(field.command);
        SetDlgItemTextW(
            dialog,
            field.controlId,
            value == nullptr ? L"" : WidenAscii(*value).c_str());
    }
}

bool FindChoiceItem(HWND combo, int value, int& itemIndex)
{
    const int count = ComboBox_GetCount(combo);
    for (int index = 1; index < count; ++index)
    {
        if (ComboBox_GetItemData(combo, index) == value)
        {
            itemIndex = index;
            return true;
        }
    }
    return false;
}

void LoadChoices(
    HWND dialog,
    const Settings& settings,
    const ChoiceDefinition* definitions,
    int count)
{
    for (int index = 0; index < count; ++index)
    {
        const ChoiceDefinition& definition = definitions[index];
        HWND combo = GetDlgItem(dialog, definition.controlId);
        ComboBox_SetCurSel(combo, 0);

        const std::string* storedValue = settings.Find(definition.command);
        if (storedValue == nullptr)
        {
            continue;
        }

        char* end = nullptr;
        const long value = std::strtol(storedValue->c_str(), &end, 10);
        if (end == storedValue->c_str() || *end != '\0')
        {
            continue;
        }

        int itemIndex = 0;
        if (FindChoiceItem(combo, static_cast<int>(value), itemIndex))
        {
            ComboBox_SetCurSel(combo, itemIndex);
        }
    }
}

void SaveChoices(
    HWND dialog,
    Settings& settings,
    const ChoiceDefinition* definitions,
    int count)
{
    for (int index = 0; index < count; ++index)
    {
        const ChoiceDefinition& definition = definitions[index];
        HWND combo = GetDlgItem(dialog, definition.controlId);
        const int selection = ComboBox_GetCurSel(combo);
        if (selection <= 0)
        {
            settings.Clear(definition.command);
            continue;
        }

        const int value =
            static_cast<int>(ComboBox_GetItemData(combo, selection));
        if (value == kUnsetChoiceData)
        {
            settings.Clear(definition.command);
        }
        else
        {
            settings.Set(definition.command, std::to_string(value));
        }
    }
}

std::wstring NumericError(
    const NumericDefinition& definition,
    const std::wstring& input)
{
    std::wostringstream message;
    message.imbue(std::locale::classic());
    message << L"“" << definition.description << L"”的输入无效：";
    message << (input.empty() ? L"（空）" : input) << L"\n\n请输入";

    if (definition.isInteger)
    {
        message << L"整数";
    }
    else
    {
        message << L"浮点数";
    }

    if (definition.hasMinimum && definition.hasMaximum)
    {
        message << L"，范围 " << definition.minimum
                << L" 到 " << definition.maximum;
    }
    else if (definition.hasMinimum)
    {
        message << L"，最小值为 " << definition.minimum;
    }

    message << L"，或留空跳过此项。";
    return message.str();
}

bool SaveNumericField(
    HWND dialog,
    const NumericDefinition& definition,
    Settings& settings)
{
    const std::wstring input = Trim(GetControlText(dialog, definition.controlId));
    if (input.empty())
    {
        settings.Clear(definition.command);
        return true;
    }

    errno = 0;
    wchar_t* end = nullptr;
    double number = 0.0;
    long long integerValue = 0;

    if (definition.isInteger)
    {
        integerValue = std::wcstoll(input.c_str(), &end, 10);
        number = static_cast<double>(integerValue);
    }
    else
    {
        number = std::wcstod(input.c_str(), &end);
    }

    const bool invalid =
        end == input.c_str() ||
        *end != L'\0' ||
        errno == ERANGE ||
        !std::isfinite(number) ||
        (definition.hasMinimum && number < definition.minimum) ||
        (definition.hasMaximum && number > definition.maximum);

    if (invalid)
    {
        MessageBoxW(
            dialog,
            NumericError(definition, input).c_str(),
            L"输入无效",
            MB_OK | MB_ICONWARNING);
        return false;
    }

    if (definition.isInteger)
    {
        settings.Set(definition.command, std::to_string(integerValue));
    }
    else
    {
        if (number == 0.0)
        {
            number = 0.0;
        }
        std::ostringstream value;
        value.imbue(std::locale::classic());
        value << std::setprecision(15) << number;
        settings.Set(definition.command, value.str());
    }
    return true;
}

bool SaveNumericFields(
    HWND dialog,
    Settings& settings,
    const NumericDefinition* fields,
    int count)
{
    for (int index = 0; index < count; ++index)
    {
        if (!SaveNumericField(dialog, fields[index], settings))
        {
            return false;
        }
    }
    return true;
}

int GetChoiceValue(HWND dialog, int controlId)
{
    HWND combo = GetDlgItem(dialog, controlId);
    const int selection = ComboBox_GetCurSel(combo);
    if (selection <= 0)
    {
        return kUnsetChoiceData;
    }
    return static_cast<int>(ComboBox_GetItemData(combo, selection));
}

void LoadViewmodel(HWND dialog, PageContext* context)
{
    LoadNumericFields(
        dialog,
        context->settings,
        kViewmodelNumbers,
        _countof(kViewmodelNumbers));
    LoadChoices(
        dialog,
        context->settings,
        kViewmodelChoices,
        _countof(kViewmodelChoices));
}

bool SaveViewmodel(HWND dialog, PageContext* context)
{
    Settings candidate = context->settings;
    if (!SaveNumericFields(
            dialog,
            candidate,
            kViewmodelNumbers,
            _countof(kViewmodelNumbers)))
    {
        return false;
    }
    SaveChoices(
        dialog,
        candidate,
        kViewmodelChoices,
        _countof(kViewmodelChoices));
    context->settings = candidate;
    return true;
}

void UpdateCrosshairDependencies(HWND dialog)
{
    const bool outlineEnabled =
        GetChoiceValue(dialog, IDC_CROSSHAIR_DRAW_OUTLINE) == 1;
    EnableWindow(GetDlgItem(dialog, IDC_CROSSHAIR_OUTLINE_THICKNESS), outlineEnabled);

    const bool customColor =
        GetChoiceValue(dialog, IDC_CROSSHAIR_COLOR) == 5;
    EnableWindow(GetDlgItem(dialog, IDC_CROSSHAIR_COLOR_R), customColor);
    EnableWindow(GetDlgItem(dialog, IDC_CROSSHAIR_COLOR_G), customColor);
    EnableWindow(GetDlgItem(dialog, IDC_CROSSHAIR_COLOR_B), customColor);
}

void LoadCrosshair(HWND dialog, PageContext* context)
{
    LoadNumericFields(
        dialog,
        context->settings,
        kCrosshairNumbers,
        _countof(kCrosshairNumbers));
    LoadNumericFields(
        dialog,
        context->settings,
        kCrosshairOutlineNumbers,
        _countof(kCrosshairOutlineNumbers));
    LoadNumericFields(
        dialog,
        context->settings,
        kCrosshairColorNumbers,
        _countof(kCrosshairColorNumbers));
    LoadChoices(
        dialog,
        context->settings,
        kCrosshairChoices,
        _countof(kCrosshairChoices));
    UpdateCrosshairDependencies(dialog);
}

bool SaveCrosshair(HWND dialog, PageContext* context)
{
    Settings candidate = context->settings;
    if (!SaveNumericFields(
            dialog,
            candidate,
            kCrosshairNumbers,
            _countof(kCrosshairNumbers)))
    {
        return false;
    }

    SaveChoices(
        dialog,
        candidate,
        kCrosshairChoices,
        _countof(kCrosshairChoices));

    if (GetChoiceValue(dialog, IDC_CROSSHAIR_DRAW_OUTLINE) == 1)
    {
        if (!SaveNumericFields(
                dialog,
                candidate,
                kCrosshairOutlineNumbers,
                _countof(kCrosshairOutlineNumbers)))
        {
            return false;
        }
    }
    else
    {
        candidate.Clear("cl_crosshair_outlinethickness");
    }

    if (GetChoiceValue(dialog, IDC_CROSSHAIR_COLOR) == 5)
    {
        if (!SaveNumericFields(
                dialog,
                candidate,
                kCrosshairColorNumbers,
                _countof(kCrosshairColorNumbers)))
        {
            return false;
        }
    }
    else
    {
        candidate.Clear("cl_crosshaircolor_r");
        candidate.Clear("cl_crosshaircolor_g");
        candidate.Clear("cl_crosshaircolor_b");
    }

    context->settings = candidate;
    return true;
}

void LoadRadar(HWND dialog, PageContext* context)
{
    LoadNumericFields(
        dialog,
        context->settings,
        kRadarNumbers,
        _countof(kRadarNumbers));
    LoadChoices(
        dialog,
        context->settings,
        kRadarChoices,
        _countof(kRadarChoices));
}

bool SaveRadar(HWND dialog, PageContext* context)
{
    Settings candidate = context->settings;
    if (!SaveNumericFields(
            dialog,
            candidate,
            kRadarNumbers,
            _countof(kRadarNumbers)))
    {
        return false;
    }
    SaveChoices(
        dialog,
        candidate,
        kRadarChoices,
        _countof(kRadarChoices));
    context->settings = candidate;
    return true;
}

void LoadSound(HWND dialog, PageContext* context)
{
    LoadNumericFields(
        dialog,
        context->settings,
        kSoundNumbers,
        _countof(kSoundNumbers));
    LoadChoices(
        dialog,
        context->settings,
        kSoundChoices,
        _countof(kSoundChoices));
}

bool SaveSound(HWND dialog, PageContext* context)
{
    Settings candidate = context->settings;
    if (!SaveNumericFields(
            dialog,
            candidate,
            kSoundNumbers,
            _countof(kSoundNumbers)))
    {
        return false;
    }
    SaveChoices(
        dialog,
        candidate,
        kSoundChoices,
        _countof(kSoundChoices));
    context->settings = candidate;
    return true;
}

void LoadOthers(HWND dialog, PageContext* context)
{
    LoadNumericFields(
        dialog,
        context->settings,
        kOthersNumbers,
        _countof(kOthersNumbers));
    LoadChoices(
        dialog,
        context->settings,
        kOthersChoices,
        _countof(kOthersChoices));
}

bool SaveOthers(HWND dialog, PageContext* context)
{
    Settings candidate = context->settings;
    if (!SaveNumericFields(
            dialog,
            candidate,
            kOthersNumbers,
            _countof(kOthersNumbers)))
    {
        return false;
    }
    SaveChoices(
        dialog,
        candidate,
        kOthersChoices,
        _countof(kOthersChoices));
    context->settings = candidate;
    return true;
}

std::string GetPendingKey(PageContext* context, int controlId)
{
    const auto item = context->pendingBindingKeys.find(controlId);
    return item == context->pendingBindingKeys.end() ? std::string() : item->second;
}

void UpdateUnbindStatus(HWND dialog, PageContext* context)
{
    std::wstring status = L"已累计：";
    status += std::to_wstring(context->pendingUnbindKeys.size());
    SetDlgItemTextW(dialog, IDC_UNBIND_STATUS, status.c_str());
}

void RefreshUnbindList(HWND dialog, PageContext* context)
{
    HWND list = GetDlgItem(dialog, IDC_UNBIND_LIST);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (const std::string& key : context->pendingUnbindKeys)
    {
        const std::wstring entry = L"禁用：" + WidenAscii(key);
        SendMessageW(
            list,
            LB_ADDSTRING,
            0,
            reinterpret_cast<LPARAM>(entry.c_str()));
    }
    UpdateUnbindStatus(dialog, context);
}

void RefreshBindingButton(HWND dialog, PageContext* context, int controlId)
{
    if (context->captureControlId == controlId)
    {
        SetDlgItemTextW(dialog, controlId, L"按键");
        return;
    }

    if (controlId == IDC_BIND_UNBIND)
    {
        SetDlgItemTextW(dialog, IDC_BIND_UNBIND, L"添加");
        return;
    }

    const std::string key = GetPendingKey(context, controlId);
    SetDlgItemTextW(
        dialog,
        controlId,
        key.empty() ? L"待设定" : WidenAscii(key).c_str());
}

void CancelBindingCapture(PageContext* context)
{
    if (context->captureButton == nullptr)
    {
        return;
    }

    HWND dialog = GetParent(context->captureButton);
    const int controlId = context->captureControlId;
    context->captureButton = nullptr;
    context->captureControlId = 0;
    RefreshBindingButton(dialog, context, controlId);
    UpdateUnbindStatus(dialog, context);
}

void RefreshBindingPage(HWND dialog, PageContext* context)
{
    for (const BindingDefinition& definition : kBindingDefinitions)
    {
        RefreshBindingButton(dialog, context, definition.controlId);
    }
    RefreshBindingButton(dialog, context, IDC_BIND_JUMP_ONE);
    RefreshBindingButton(dialog, context, IDC_BIND_JUMP_TWO);
    RefreshBindingButton(dialog, context, IDC_BIND_UNBIND);
    RefreshUnbindList(dialog, context);
}

void CompleteBindingCapture(
    PageContext* context,
    int controlId,
    const std::string& key)
{
    if (controlId == IDC_BIND_UNBIND)
    {
        if (std::find(
                context->pendingUnbindKeys.begin(),
                context->pendingUnbindKeys.end(),
                key) != context->pendingUnbindKeys.end())
        {
            HWND dialog = GetParent(context->captureButton);
            context->captureButton = nullptr;
            context->captureControlId = 0;
            SetDlgItemTextW(dialog, IDC_BIND_UNBIND, L"添加");
            UpdateUnbindStatus(dialog, context);
            MessageBoxW(
                dialog,
                L"该输入已经存在于禁用列表中，请使用其他按键或鼠标输入。",
                L"重复输入",
                MB_OK | MB_ICONWARNING);
            return;
        }

        HWND dialog = GetParent(context->captureButton);
        context->pendingUnbindKeys.push_back(key);
        context->captureButton = nullptr;
        context->captureControlId = 0;
        SetDlgItemTextW(dialog, IDC_BIND_UNBIND, L"添加");
        RefreshUnbindList(dialog, context);
        return;
    }

    if ((controlId == IDC_BIND_JUMP_ONE &&
         GetPendingKey(context, IDC_BIND_JUMP_TWO) == key) ||
        (controlId == IDC_BIND_JUMP_TWO &&
         GetPendingKey(context, IDC_BIND_JUMP_ONE) == key))
    {
        MessageBoxW(
            GetParent(context->captureButton),
            L"跳跃的两个输入必须不同。本次输入没有保存，请使用另一个按键或鼠标输入。",
            L"按键重复",
            MB_OK | MB_ICONWARNING);
        return;
    }

    context->pendingBindingKeys[controlId] = key;
    HWND dialog = GetParent(context->captureButton);
    context->captureButton = nullptr;
    context->captureControlId = 0;
    RefreshBindingButton(dialog, context, controlId);
    UpdateUnbindStatus(dialog, context);
}

LRESULT CALLBACK BindingButtonProc(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR subclassId,
    DWORD_PTR referenceData)
{
    PageContext* context = reinterpret_cast<PageContext*>(referenceData);

    if ((message == WM_KEYDOWN ||
         message == WM_SYSKEYDOWN ||
         message == kCapturedKeyMessage) &&
        context->captureButton == window)
    {
        if (wParam == VK_ESCAPE || wParam == VK_LWIN || wParam == VK_RWIN)
        {
            MessageBoxW(
                GetParent(window),
                L"Esc 和 Win 键不能用于绑定。本次输入没有保存，请按其他键。",
                L"非法按键",
                MB_OK | MB_ICONWARNING);
            return 0;
        }

        const std::string key =
            KeyNameFromVirtualKey(static_cast<UINT>(wParam));
        if (key.empty())
        {
            MessageBoxW(
                GetParent(window),
                L"无法识别此输入。请使用标准美式键盘按键、鼠标1-5或滚轮。",
                L"非法按键",
                MB_OK | MB_ICONWARNING);
            return 0;
        }

        CompleteBindingCapture(
            context,
            static_cast<int>(subclassId),
            key);
        return 0;
    }

    if (message == kCapturedMouseMessage &&
        context->captureButton == window)
    {
        const std::string mouse = MouseNameFromMessage(
            static_cast<unsigned int>(wParam),
            static_cast<unsigned int>(lParam));
        if (mouse.empty())
        {
            MessageBoxW(
                GetParent(window),
                L"无法识别此鼠标输入。请使用鼠标1-5或滚轮。",
                L"非法按键",
                MB_OK | MB_ICONWARNING);
            return 0;
        }

        CompleteBindingCapture(
            context,
            static_cast<int>(subclassId),
            mouse);
        return 0;
    }

    if ((message == WM_CHAR || message == WM_SYSCHAR) &&
        context->captureButton == window)
    {
        return 0;
    }

    if (message == WM_NCDESTROY)
    {
        RemoveWindowSubclass(window, BindingButtonProc, subclassId);
    }

    return DefSubclassProc(window, message, wParam, lParam);
}

LRESULT CALLBACK CapturedInputMessageHook(
    int code,
    WPARAM wParam,
    LPARAM lParam)
{
    // The dialog manager consumes Esc before it reaches a child button.
    // Intercept captured input in the message hook so it can be validated
    // and posted back to the owning binding button.
    PageContext* context = g_activePropertySheetContext;
    if (code >= 0 &&
        context != nullptr &&
        context->captureButton != nullptr &&
        wParam == PM_REMOVE)
    {
        MSG* message = reinterpret_cast<MSG*>(lParam);
        if (message == nullptr)
        {
            return CallNextHookEx(
                context->inputHook,
                code,
                wParam,
                lParam);
        }

        if (message->hwnd == context->captureButton &&
            (message->message == WM_KEYDOWN ||
             message->message == WM_SYSKEYDOWN))
        {
            const WPARAM virtualKey = message->wParam;
            message->message = WM_NULL;
            message->wParam = 0;
            message->lParam = 0;
            PostMessageW(
                context->captureButton,
                kCapturedKeyMessage,
                virtualKey,
                0);
        }
        else
        {
            const std::string mouse = MouseNameFromMessage(
                message->message,
                static_cast<unsigned int>(message->wParam));
            if (!mouse.empty())
            {
                const WPARAM mouseMessage = message->message;
                const LPARAM mouseData = message->wParam;
                message->message = WM_NULL;
                message->wParam = 0;
                message->lParam = 0;
                PostMessageW(
                    context->captureButton,
                    kCapturedMouseMessage,
                    mouseMessage,
                    mouseData);
            }
        }
    }
    return CallNextHookEx(
        context != nullptr ? context->inputHook : nullptr,
        code,
        wParam,
        lParam);
}

LRESULT CALLBACK PropertySheetCaptureProc(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR subclassId,
    DWORD_PTR referenceData)
{
    PageContext* context = reinterpret_cast<PageContext*>(referenceData);
    if (message == WM_TIMER &&
        wParam == kPropertySheetFitTimer)
    {
        KillTimer(window, kPropertySheetFitTimer);
        FitPropertySheetWindow(window, context);
        return 0;
    }

    if (message == kFitPropertySheetMessage)
    {
        FitPropertySheetWindow(window, context);
        return 0;
    }

    if (message == WM_COMMAND &&
        LOWORD(wParam) == IDCANCEL &&
        context->captureButton != nullptr)
    {
        if (lParam == 0)
        {
            MessageBoxW(
                window,
                L"Esc 和 Win 键不能用于绑定。本次输入没有保存，请按其他键。",
                L"非法按键",
                MB_OK | MB_ICONWARNING);
        }
        else
        {
            CancelBindingCapture(context);
        }
        return 0;
    }

    if (message == WM_NCDESTROY)
    {
        RemoveWindowSubclass(window, PropertySheetCaptureProc, subclassId);
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

void BeginBindingCapture(
    HWND dialog,
    PageContext* context,
    int controlId)
{
    CancelBindingCapture(context);
    context->captureButton = GetDlgItem(dialog, controlId);
    context->captureControlId = controlId;
    SetDlgItemTextW(dialog, controlId, L"按键");
    SetFocus(context->captureButton);
    UpdateUnbindStatus(dialog, context);
}

void InitializeBindingKeys(PageContext* context)
{
    context->pendingBindingKeys.clear();
    for (const BindingDefinition& definition : kBindingDefinitions)
    {
        const auto key = context->settings.bindings.actions.find(definition.action);
        if (key != context->settings.bindings.actions.end())
        {
            context->pendingBindingKeys[definition.controlId] = key->second;
        }
    }
    context->pendingBindingKeys[IDC_BIND_JUMP_ONE] =
        context->settings.bindings.jumpKeyOne;
    context->pendingBindingKeys[IDC_BIND_JUMP_TWO] =
        context->settings.bindings.jumpKeyTwo;
    context->pendingUnbindKeys =
        context->settings.bindings.unbindKeys;
}

void InitializeBindingControls(HWND dialog, PageContext* context)
{
    for (const BindingDefinition& definition : kBindingDefinitions)
    {
        SetWindowSubclass(
            GetDlgItem(dialog, definition.controlId),
            BindingButtonProc,
            definition.controlId,
            reinterpret_cast<DWORD_PTR>(context));
    }

    SetWindowSubclass(
        GetDlgItem(dialog, IDC_BIND_JUMP_ONE),
        BindingButtonProc,
        IDC_BIND_JUMP_ONE,
        reinterpret_cast<DWORD_PTR>(context));
    SetWindowSubclass(
        GetDlgItem(dialog, IDC_BIND_JUMP_TWO),
        BindingButtonProc,
        IDC_BIND_JUMP_TWO,
        reinterpret_cast<DWORD_PTR>(context));
    SetWindowSubclass(
        GetDlgItem(dialog, IDC_BIND_UNBIND),
        BindingButtonProc,
        IDC_BIND_UNBIND,
        reinterpret_cast<DWORD_PTR>(context));
}

bool SaveBindingPage(HWND dialog, PageContext* context)
{
    CancelBindingCapture(context);

    const std::string jumpOne = GetPendingKey(context, IDC_BIND_JUMP_ONE);
    const std::string jumpTwo = GetPendingKey(context, IDC_BIND_JUMP_TWO);
    if (!jumpOne.empty() && jumpOne == jumpTwo)
    {
        MessageBoxW(
            dialog,
            L"跳跃的两个输入必须不同。请修改后再继续。",
            L"按键重复",
            MB_OK | MB_ICONWARNING);
        return false;
    }

    BindingSettings candidate;
    for (const BindingDefinition& definition : kBindingDefinitions)
    {
        const std::string key = GetPendingKey(context, definition.controlId);
        if (!key.empty())
        {
            candidate.actions[definition.action] = key;
        }
    }
    candidate.jumpKeyOne = jumpOne;
    candidate.jumpKeyTwo = jumpTwo;
    candidate.unbindKeys = context->pendingUnbindKeys;

    context->settings.bindings = candidate;
    return true;
}

void RemoveSelectedUnbindKey(HWND dialog, PageContext* context)
{
    HWND list = GetDlgItem(dialog, IDC_UNBIND_LIST);
    const int selection = static_cast<int>(
        SendMessageW(list, LB_GETCURSEL, 0, 0));
    if (selection == LB_ERR ||
        static_cast<std::size_t>(selection) >=
            context->pendingUnbindKeys.size())
    {
        return;
    }

    context->pendingUnbindKeys.erase(
        context->pendingUnbindKeys.begin() + selection);
    RefreshUnbindList(dialog, context);
    const int remaining = static_cast<int>(
        context->pendingUnbindKeys.size());
    if (remaining > 0)
    {
        SendMessageW(
            list,
            LB_SETCURSEL,
            selection < remaining ? selection : remaining - 1,
            0);
    }
    SetFocus(list);
}

void LoadBindingPage(HWND dialog, PageContext* context)
{
    context->captureButton = nullptr;
    context->captureControlId = 0;
    RefreshBindingPage(dialog, context);
}

// Each page saves a validated copy before PropertySheet destroys its controls.
BOOL HandlePageNotification(
    HWND dialog,
    LPARAM parameter,
    void (*loader)(HWND, PageContext*),
    bool (*saver)(HWND, PageContext*))
{
    NMHDR* header = reinterpret_cast<NMHDR*>(parameter);
    PageContext* context = reinterpret_cast<PageContext*>(
        GetWindowLongPtrW(dialog, DWLP_USER));

    if (header->code == PSN_SETACTIVE)
    {
        FitPropertySheetWindow(GetParent(dialog), context);
        FitPageViewport(dialog, context);
        loader(dialog, context);
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, FALSE);
        return TRUE;
    }

    if (header->code == PSN_KILLACTIVE)
    {
        const bool saved = saver(dialog, context);
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, saved ? FALSE : TRUE);
        return TRUE;
    }
    return FALSE;
}

// The page procedures below only wire Win32 notifications to the shared
// load, save, and dependency-update helpers.
INT_PTR CALLBACK ViewmodelPageProc(
    HWND dialog,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        PROPSHEETPAGE* page = reinterpret_cast<PROPSHEETPAGE*>(lParam);
        PageContext* context =
            reinterpret_cast<PageContext*>(page->lParam);
        SetWindowLongPtrW(
            dialog,
            DWLP_USER,
            reinterpret_cast<LONG_PTR>(context));
        PrepareScrollablePage(dialog, context);
        SetEditLimits(dialog);
        PopulateChoices(
            dialog,
            kViewmodelChoices,
            _countof(kViewmodelChoices));
        LoadViewmodel(dialog, context);
        return TRUE;
    }
    if (message == WM_NOTIFY)
    {
        return HandlePageNotification(
            dialog,
            lParam,
            LoadViewmodel,
            SaveViewmodel);
    }
    (void)wParam;
    return FALSE;
}

INT_PTR CALLBACK BindingPageProc(
    HWND dialog,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        PROPSHEETPAGE* page = reinterpret_cast<PROPSHEETPAGE*>(lParam);
        PageContext* context =
            reinterpret_cast<PageContext*>(page->lParam);
        SetWindowLongPtrW(
            dialog,
            DWLP_USER,
            reinterpret_cast<LONG_PTR>(context));
        ApplySectionFonts(
            dialog,
            context,
            kBindingSectionHeaderIds,
            _countof(kBindingSectionHeaderIds));
        PrepareScrollablePage(dialog, context);
        InitializeBindingControls(dialog, context);
        LoadBindingPage(dialog, context);
        return TRUE;
    }

    if (message == WM_NOTIFY)
    {
        return HandlePageNotification(
            dialog,
            lParam,
            LoadBindingPage,
            SaveBindingPage);
    }

    if (message == WM_COMMAND && HIWORD(wParam) == BN_CLICKED)
    {
        PageContext* context = reinterpret_cast<PageContext*>(
            GetWindowLongPtrW(dialog, DWLP_USER));
        const int controlId = LOWORD(wParam);

        if (controlId == IDC_UNBIND_REMOVE)
        {
            RemoveSelectedUnbindKey(dialog, context);
            return TRUE;
        }

        bool isBindingButton = controlId == IDC_BIND_JUMP_ONE ||
                               controlId == IDC_BIND_JUMP_TWO ||
                               controlId == IDC_BIND_UNBIND;
        for (const BindingDefinition& definition : kBindingDefinitions)
        {
            if (controlId == definition.controlId)
            {
                isBindingButton = true;
                break;
            }
        }

        if (isBindingButton)
        {
            BeginBindingCapture(dialog, context, controlId);
            return TRUE;
        }
    }
    return FALSE;
}

INT_PTR CALLBACK CrosshairPageProc(
    HWND dialog,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        PROPSHEETPAGE* page = reinterpret_cast<PROPSHEETPAGE*>(lParam);
        PageContext* context =
            reinterpret_cast<PageContext*>(page->lParam);
        SetWindowLongPtrW(
            dialog,
            DWLP_USER,
            reinterpret_cast<LONG_PTR>(context));
        PrepareScrollablePage(dialog, context);
        SetEditLimits(dialog);
        PopulateChoices(
            dialog,
            kCrosshairChoices,
            _countof(kCrosshairChoices));
        LoadCrosshair(dialog, context);
        return TRUE;
    }

    if (message == WM_NOTIFY)
    {
        return HandlePageNotification(
            dialog,
            lParam,
            LoadCrosshair,
            SaveCrosshair);
    }

    if (message == WM_COMMAND && HIWORD(wParam) == CBN_SELCHANGE)
    {
        const int controlId = LOWORD(wParam);
        if (controlId == IDC_CROSSHAIR_DRAW_OUTLINE ||
            controlId == IDC_CROSSHAIR_COLOR)
        {
            UpdateCrosshairDependencies(dialog);
            return TRUE;
        }
    }
    return FALSE;
}

INT_PTR CALLBACK RadarPageProc(
    HWND dialog,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        PROPSHEETPAGE* page = reinterpret_cast<PROPSHEETPAGE*>(lParam);
        PageContext* context =
            reinterpret_cast<PageContext*>(page->lParam);
        SetWindowLongPtrW(
            dialog,
            DWLP_USER,
            reinterpret_cast<LONG_PTR>(context));
        PrepareScrollablePage(dialog, context);
        SetEditLimits(dialog);
        PopulateChoices(dialog, kRadarChoices, _countof(kRadarChoices));
        LoadRadar(dialog, context);
        return TRUE;
    }

    if (message == WM_NOTIFY)
    {
        return HandlePageNotification(
            dialog,
            lParam,
            LoadRadar,
            SaveRadar);
    }
    (void)wParam;
    return FALSE;
}

INT_PTR CALLBACK SoundPageProc(
    HWND dialog,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        PROPSHEETPAGE* page = reinterpret_cast<PROPSHEETPAGE*>(lParam);
        PageContext* context =
            reinterpret_cast<PageContext*>(page->lParam);
        SetWindowLongPtrW(
            dialog,
            DWLP_USER,
            reinterpret_cast<LONG_PTR>(context));
        PrepareScrollablePage(dialog, context);
        SetEditLimits(dialog);
        PopulateChoices(dialog, kSoundChoices, _countof(kSoundChoices));
        LoadSound(dialog, context);
        return TRUE;
    }

    if (message == WM_NOTIFY)
    {
        return HandlePageNotification(
            dialog,
            lParam,
            LoadSound,
            SaveSound);
    }
    (void)wParam;
    return FALSE;
}

INT_PTR CALLBACK OthersPageProc(
    HWND dialog,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    if (message == WM_INITDIALOG)
    {
        PROPSHEETPAGE* page = reinterpret_cast<PROPSHEETPAGE*>(lParam);
        PageContext* context =
            reinterpret_cast<PageContext*>(page->lParam);
        SetWindowLongPtrW(
            dialog,
            DWLP_USER,
            reinterpret_cast<LONG_PTR>(context));
        ApplySectionFonts(
            dialog,
            context,
            kOthersSectionHeaderIds,
            _countof(kOthersSectionHeaderIds));
        PrepareScrollablePage(dialog, context);
        SetEditLimits(dialog);
        PopulateChoices(dialog, kOthersChoices, _countof(kOthersChoices));
        LoadOthers(dialog, context);
        return TRUE;
    }

    if (message == WM_NOTIFY)
    {
        return HandlePageNotification(
            dialog,
            lParam,
            LoadOthers,
            SaveOthers);
    }
    (void)wParam;
    return FALSE;
}

int CALLBACK PropertySheetCallback(
    HWND sheet,
    UINT message,
    LPARAM parameter)
{
    if (message == PSCB_INITIALIZED)
    {
        HWND sheetWindow = reinterpret_cast<HWND>(parameter);
        if (sheetWindow == nullptr)
        {
            sheetWindow = sheet;
        }
        if (sheetWindow != nullptr)
        {
            PageContext* context = g_activePropertySheetContext;
            if (context != nullptr)
            {
                SetWindowSubclass(
                    sheetWindow,
                    PropertySheetCaptureProc,
                    kPropertySheetSubclassId,
                    reinterpret_cast<DWORD_PTR>(context));
                context->inputHook = SetWindowsHookExW(
                    WH_GETMESSAGE,
                    CapturedInputMessageHook,
                    nullptr,
                    GetCurrentThreadId());
                SetTimer(
                    sheetWindow,
                    kPropertySheetFitTimer,
                    100,
                    nullptr);
            }
            SetDlgItemTextW(sheetWindow, IDOK, L"生成autoexec");
            if (context != nullptr)
            {
                PostMessageW(
                    sheetWindow,
                    kFitPropertySheetMessage,
                    0,
                    0);
            }
        }
    }
    return 0;
}

void InitializePageDescriptor(
    PROPSHEETPAGE& page,
    int dialogId,
    DLGPROC dialogProcedure,
    const wchar_t* title,
    PageContext* context)
{
    page.dwSize = sizeof(page);
    page.dwFlags = PSP_DEFAULT;
    page.hInstance = GetModuleHandleW(nullptr);
    page.pszTemplate = MAKEINTRESOURCEW(dialogId);
    page.pfnDlgProc = dialogProcedure;
    page.lParam = reinterpret_cast<LPARAM>(context);
    page.pszTitle = title;
}
}

SettingsDialogResult ShowSettingsDialog(HWND owner, Settings& settings)
{
    PageContext context;
    context.settings = settings;
    context.captureButton = nullptr;
    context.captureControlId = 0;
    context.sectionFont = nullptr;
    context.propertySheetWindow = nullptr;
    context.inputHook = nullptr;
    context.pageViewportLeft = 0;
    context.pageViewportTop = 0;
    context.pageViewportWidth = 0;
    context.pageViewportHeight = 0;
    InitializeBindingKeys(&context);

    PROPSHEETPAGE pages[6] = {};
    InitializePageDescriptor(
        pages[0],
        IDD_VIEWMODEL,
        ViewmodelPageProc,
        kPageTitles[0],
        &context);
    InitializePageDescriptor(
        pages[1],
        IDD_BINDINGS,
        BindingPageProc,
        kPageTitles[1],
        &context);
    InitializePageDescriptor(
        pages[2],
        IDD_CROSSHAIR,
        CrosshairPageProc,
        kPageTitles[2],
        &context);
    InitializePageDescriptor(
        pages[3],
        IDD_RADAR,
        RadarPageProc,
        kPageTitles[3],
        &context);
    InitializePageDescriptor(
        pages[4],
        IDD_SOUND,
        SoundPageProc,
        kPageTitles[4],
        &context);
    InitializePageDescriptor(
        pages[5],
        IDD_OTHERS,
        OthersPageProc,
        kPageTitles[5],
        &context);

    PROPSHEETHEADER header = {};
    header.dwSize = sizeof(header);
    header.dwFlags =
        PSH_PROPSHEETPAGE |
        PSH_NOAPPLYNOW |
        PSH_USECALLBACK;
    header.hwndParent = owner;
    header.hInstance = GetModuleHandleW(nullptr);
    header.pszCaption = L"Mexec";
    header.nPages = _countof(pages);
    header.nStartPage = 0;
    header.ppsp = pages;
    header.pfnCallback = PropertySheetCallback;

    g_activePropertySheetContext = &context;
    const INT_PTR result = PropertySheetW(&header);
    g_activePropertySheetContext = nullptr;
    context.propertySheetWindow = nullptr;
    if (context.inputHook != nullptr)
    {
        UnhookWindowsHookEx(context.inputHook);
        context.inputHook = nullptr;
    }
    if (context.sectionFont != nullptr)
    {
        DeleteObject(context.sectionFont);
        context.sectionFont = nullptr;
    }
    if (result == IDOK)
    {
        settings = context.settings;
        return SettingsDialogResult::Accepted;
    }
    return SettingsDialogResult::Cancelled;
}
