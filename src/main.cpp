#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <ole2.h>
#include <gdiplus.h>
#include <shellapi.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "uiautomationcore.lib")

#include "resource.h"
#include "Config.hpp"
#include "AppIndexer.hpp"
#include "Hooks.hpp"
#include "MenuRenderer.hpp"
#include "MenuInteraction.hpp"
#include "MenuWindow.hpp"

#define WM_TRAYICON         (WM_USER + 1)
#define ID_TRAY_EXIT        2001
#define ID_TRAY_AUTOSTART   2002
#define ID_TRAY_OPEN_CONFIG 2003

#ifndef MSGFLT_ALLOW
#define MSGFLT_ALLOW 1
#endif

static NOTIFYICONDATAW g_nid = { 0 };

static void AllowCrossIntegrityMessages(HWND hwnd) {
    typedef BOOL(WINAPI* PFN_ChangeWindowMessageFilterEx)(HWND, UINT, DWORD, PVOID);
    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (!hUser32) return;

    auto pFilterEx = (PFN_ChangeWindowMessageFilterEx)GetProcAddress(hUser32, "ChangeWindowMessageFilterEx");
    if (!pFilterEx) return;

    pFilterEx(hwnd, WM_APP_INDEX_READY, MSGFLT_ALLOW, nullptr);
    pFilterEx(hwnd, WM_APP_TOGGLE_MENU, MSGFLT_ALLOW, nullptr);
    pFilterEx(hwnd, WM_PAINT, MSGFLT_ALLOW, nullptr);
}

LRESULT CALLBACK SubclassedTrayProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_TRAYICON) {
        if (lParam == WM_RBUTTONUP) {
            POINT curPoint;
            GetCursorPos(&curPoint);

            MenuInteraction::ApplyMenuTheme();
            HMENU hMenu = CreatePopupMenu();
            bool autostart = Config::IsAutostartEnabled();

            const wchar_t* autostartText = Config::IsRussian() ? L"\x0410\x0432\x0442\x043E\x0437\x0430\x043F\x0443\x0441\x043A \x043F\x0440\x0438 \x0441\x0442\x0430\x0440\x0442\x0435" : L"Run at Startup";
            const wchar_t* configText = Config::IsRussian() ? L"\x041E\x0442\x043A\x0440\x044B\x0442\x044C config.ini" : L"Edit config.ini";
            const wchar_t* langTitle = Config::IsRussian() ? L"\x042F\x0437\x044B\x043A" : L"Language";
            const wchar_t* exitText = Config::IsRussian() ? L"\x0412\x044B\x0445\x043E\x0434" : L"Exit";

            AppendMenuW(hMenu, MF_STRING | (autostart ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_AUTOSTART, autostartText);
            AppendMenuW(hMenu, MF_STRING, ID_TRAY_OPEN_CONFIG, configText);

            HMENU hLangSub = CreatePopupMenu();
            AppendMenuW(hLangSub, MF_STRING | (Config::g_configuredLanguage == AppLanguage::Auto ? MF_CHECKED : 0), ID_LANG_AUTO, Config::IsRussian() ? L"\x0410\x0432\x0442\x043E (\x0441\x0438\x0441\x0442\x0435\x043C\x043D\x044B\x0439)" : L"Auto (System)");
            AppendMenuW(hLangSub, MF_STRING | (Config::g_configuredLanguage == AppLanguage::English ? MF_CHECKED : 0), ID_LANG_EN, L"English");
            AppendMenuW(hLangSub, MF_STRING | (Config::g_configuredLanguage == AppLanguage::Russian ? MF_CHECKED : 0), ID_LANG_RU, L"\x0420\x0443\x0441\x0441\x043A\x0438\x0439");
            AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hLangSub, langTitle);

            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, exitText);

            SetForegroundWindow(hwnd);
            int clicked = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, curPoint.x, curPoint.y, 0, hwnd, nullptr);
            DestroyMenu(hMenu);

            if (clicked == ID_TRAY_AUTOSTART) {
                Config::SetAutostart(!autostart);
            } else if (clicked == ID_TRAY_OPEN_CONFIG) {
                ShellExecuteW(nullptr, L"open", Config::GetConfigPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            } else if (clicked == ID_LANG_AUTO) {
                Config::SetLanguage(AppLanguage::Auto);
                MenuWindow::ReloadPinnedData();
            } else if (clicked == ID_LANG_EN) {
                Config::SetLanguage(AppLanguage::English);
                MenuWindow::ReloadPinnedData();
            } else if (clicked == ID_LANG_RU) {
                Config::SetLanguage(AppLanguage::Russian);
                MenuWindow::ReloadPinnedData();
            } else if (clicked == ID_TRAY_EXIT) {
                DestroyWindow(hwnd);
            }
        } else if (lParam == WM_LBUTTONUP) {
            MenuWindow::Toggle(!MenuWindow::g_isVisible);
        }
    }
    return CallWindowProcW((WNDPROC)GetWindowLongPtrW(hwnd, GWLP_USERDATA), hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    HDESK hDefaultDesk = OpenDesktopW(L"Default", 0, FALSE, GENERIC_ALL);
    if (hDefaultDesk) {
        SetThreadDesktop(hDefaultDesk);
        CloseDesktop(hDefaultDesk);
    }
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool isAutostart = false;
    if (argc >= 2) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"--autostart") == 0 || _wcsicmp(argv[i], L"-autostart") == 0) {
                isAutostart = true;
                break;
            }
        }
    }
    if (argc >= 3 && _wcsicmp(argv[1], L"--pin") == 0) {
        std::wstring targetPath = argv[2];
        LocalFree(argv);

        if (targetPath.length() >= 2 && targetPath.front() == L'"' && targetPath.back() == L'"') {
            targetPath = targetPath.substr(1, targetPath.length() - 2);
        }

        while (targetPath.length() > 3 && (targetPath.back() == L'\\' || targetPath.back() == L'/')) {
            targetPath.pop_back();
        }

        size_t lastSlash = targetPath.find_last_of(L"\\/");
        std::wstring name = (lastSlash != std::wstring::npos) ? targetPath.substr(lastSlash + 1) : targetPath;

        DWORD attr = GetFileAttributesW(targetPath.c_str());
        bool isDirectory = (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));

        if (!isDirectory) {
            size_t dotPos = name.find_last_of(L'.');
            if (dotPos != std::wstring::npos) {
                name = name.substr(0, dotPos);
            }
        }

        if (name.empty()) name = targetPath;

        Config::SaveApp(name, targetPath);

        HWND existingWnd = FindWindowW(L"Perdanga11WindowClass", nullptr);
        if (existingWnd) {
            PostMessageW(existingWnd, WM_APP_INDEX_READY, 0, 0);
            PostMessageW(existingWnd, WM_PAINT, 0, 0);
        }
        return 0;
    }
    if (argv) LocalFree(argv);

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Perdanga11_SingleInstanceMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!isAutostart && GetTickCount64() > 60000) {
            HWND existingWnd = FindWindowW(L"Perdanga11WindowClass", nullptr);
            if (existingWnd) {
                PostMessageW(existingWnd, WM_APP_TOGGLE_MENU, 0, 0);
            }
        }
        return 0;
    }

    FastChar::EnsureInit();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr);

    std::thread regThread([]() {
        ScopedComInit com;
        Config::RegisterShellContextMenu();
    });

    HWND hMainWnd = MenuWindow::Create(hInstance);
    AllowCrossIntegrityMessages(hMainWnd);
    Hooks::Install(hMainWnd, hInstance);

    Config::StartAsyncIndexing(hMainWnd);

    ZeroMemory(&g_nid, sizeof(NOTIFYICONDATAW));
    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.hWnd = hMainWnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    if (!g_nid.hIcon) {
        g_nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }
    wcscpy_s(g_nid.szTip, L"Perdanga11");
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    LONG_PTR prevProc = SetWindowLongPtrW(hMainWnd, GWLP_WNDPROC, (LONG_PTR)SubclassedTrayProc);
    SetWindowLongPtrW(hMainWnd, GWLP_USERDATA, prevProc);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Hooks::Uninstall();
    if (regThread.joinable()) {
        regThread.join();
    }
    MenuInteraction::StopLaunchWorker();
    MenuState::StopSearchWorker();
    Config::StopAsyncIndexing();
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    IconCache::Clear();

    if (hMutex) {
        CloseHandle(hMutex);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    CoUninitialize();

    return 0;
}