// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#include "config_writer.h"
#include "pages.h"
#include "resource.h"

#include <commctrl.h>
#include <knownfolders.h>
#include <shlobj.h>
#include <windows.h>

#include <fstream>
#include <string>

namespace
{
const wchar_t kMainWindowClass[] = L"MexecMainWindow";
const DWORD kMainWindowStyle =
    WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
int g_exitCode = 0;

HWND CreateChild(
    HWND parent,
    const wchar_t* className,
    const wchar_t* text,
    DWORD style,
    int x,
    int y,
    int width,
    int height,
    int identifier)
{
    HWND control = CreateWindowExW(
        0,
        className,
        text,
        WS_CHILD | WS_VISIBLE | style,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(identifier)),
        GetModuleHandleW(nullptr),
        nullptr);
    if (control != nullptr)
    {
        SendMessageW(
            control,
            WM_SETFONT,
            reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),
            TRUE);
    }
    return control;
}

bool GetConfigPath(std::wstring& path)
{
#ifdef MEXEC_TEST_BUILD
    wchar_t testPath[32768] = {};
    const DWORD length = GetEnvironmentVariableW(
        L"MEXEC_TEST_OUTPUT",
        testPath,
        _countof(testPath));
    if (length == 0 || length >= _countof(testPath))
    {
        return false;
    }
    path.assign(testPath);
    return true;
#else
    PWSTR desktopPath = nullptr;
    const HRESULT result = SHGetKnownFolderPath(
        FOLDERID_Desktop,
        KF_FLAG_DEFAULT,
        nullptr,
        &desktopPath);
    if (FAILED(result) || desktopPath == nullptr)
    {
        return false;
    }

    path.assign(desktopPath);
    CoTaskMemFree(desktopPath);
    if (path.empty())
    {
        return false;
    }
    if (path.back() != L'\\')
    {
        path.push_back(L'\\');
    }
    path += L"autoexec.cfg";
    return true;
#endif
}

bool GenerateAutoexec(HWND owner, const Settings& settings)
{
    std::wstring path;
    if (!GetConfigPath(path))
    {
        MessageBoxW(
            owner,
            L"无法获取当前用户的桌面目录，autoexec.cfg 没有生成。",
            L"创建文件失败",
            MB_OK | MB_ICONERROR);
        return false;
    }

    std::ofstream ofs(path.c_str(), std::ios::out | std::ios::trunc);
    if (!ofs)
    {
        const std::wstring message =
            L"无法在桌面创建 autoexec.cfg：\n" +
            path +
            L"\n\n请检查目录权限。";
        MessageBoxW(
            owner,
            message.c_str(),
            L"创建文件失败",
            MB_OK | MB_ICONERROR);
        return false;
    }

    const bool written = WriteConfig(ofs, settings);
    ofs.flush();
    if (!written || !ofs)
    {
        MessageBoxW(
            owner,
            L"写入 autoexec.cfg 时发生错误，文件可能不完整。",
            L"创建文件失败",
            MB_OK | MB_ICONERROR);
        return false;
    }
    ofs.close();

    MessageBoxW(
        owner,
        L"autoexec.cfg 已生成到桌面。",
        L"Mexec",
        MB_OK | MB_ICONINFORMATION);
    return true;
}

void OpenSettings(HWND owner)
{
    Settings settings;
    if (ShowSettingsDialog(owner, settings) == SettingsDialogResult::Accepted)
    {
        if (!GenerateAutoexec(owner, settings))
        {
            g_exitCode = 1;
            DestroyWindow(owner);
        }
    }
}

LRESULT CALLBACK MainWindowProc(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        CreateChild(
            window,
            L"STATIC",
            L"Mexec",
            SS_LEFT,
            24,
            22,
            330,
            24,
            0);
        CreateChild(
            window,
            L"STATIC",
            L"通过分类设置生成 CS:GO 的 autoexec.cfg。",
            SS_LEFT,
            24,
            55,
            360,
            22,
            0);
        CreateChild(
            window,
            L"STATIC",
            L"生成位置：当前用户的桌面",
            SS_LEFT,
            24,
            80,
            360,
            22,
            0);
        CreateChild(
            window,
            L"BUTTON",
            L"设置…",
            BS_PUSHBUTTON | WS_TABSTOP,
            24,
            118,
            120,
            32,
            IDC_OPEN_SETTINGS);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_OPEN_SETTINGS &&
            HIWORD(wParam) == BN_CLICKED)
        {
            OpenSettings(window);
            return 0;
        }
        break;

    case WM_CLOSE:
        DestroyWindow(window);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(g_exitCode);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

int WINAPI wWinMain(
    HINSTANCE instance,
    HINSTANCE,
    PWSTR,
    int showCommand)
{
    INITCOMMONCONTROLSEX commonControls = {};
    commonControls.dwSize = sizeof(commonControls);
    commonControls.dwICC = ICC_WIN95_CLASSES;
    if (!InitCommonControlsEx(&commonControls))
    {
        MessageBoxW(
            nullptr,
            L"初始化 Windows 公共控件失败。",
            L"Mexec",
            MB_OK | MB_ICONERROR);
        return 1;
    }

    const bool comInitialized = SUCCEEDED(
        CoInitializeEx(
            nullptr,
            COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = MainWindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground =
        reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = kMainWindowClass;
    windowClass.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);

    if (RegisterClassExW(&windowClass) == 0)
    {
        if (comInitialized)
        {
            CoUninitialize();
        }
        MessageBoxW(
            nullptr,
            L"注册主窗口失败。",
            L"Mexec",
            MB_OK | MB_ICONERROR);
        return 1;
    }

    RECT windowRectangle = { 0, 0, 420, 180 };
    AdjustWindowRectEx(
        &windowRectangle,
        kMainWindowStyle,
        FALSE,
        0);

    const int width = windowRectangle.right - windowRectangle.left;
    const int height = windowRectangle.bottom - windowRectangle.top;
    const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    const int x = (screenWidth - width) / 2;
    const int y = (screenHeight - height) / 2;

    HWND window = CreateWindowExW(
        0,
        kMainWindowClass,
        L"Mexec",
        kMainWindowStyle,
        x,
        y,
        width,
        height,
        nullptr,
        nullptr,
        instance,
        nullptr);
    if (window == nullptr)
    {
        if (comInitialized)
        {
            CoUninitialize();
        }
        MessageBoxW(
            nullptr,
            L"创建主窗口失败。",
            L"Mexec",
            MB_OK | MB_ICONERROR);
        return 1;
    }

    ShowWindow(window, showCommand);
    UpdateWindow(window);

    MSG message = {};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (comInitialized)
    {
        CoUninitialize();
    }
    return static_cast<int>(message.wParam);
}
