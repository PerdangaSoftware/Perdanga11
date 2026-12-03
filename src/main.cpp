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
#include "Log.hpp"

#define WM_TRAYICON         (WM_USER + 1)
#define ID_TRAY_EXIT        2001
#define ID_TRAY_AUTOSTART   2002
#define ID_TRAY_OPEN_CONFIG 2003
#define ID_TRAY_WINKEY      2004
#define ID_HOTKEY_TOGGLE    2101

#ifndef MSGFLT_ALLOW
#define MSGFLT_ALLOW 1
#endif

static NOTIFYICONDATAW g_nid = { 0 };

static bool IsWindowOwnedByCurrentProcess(HWND hwnd) {
    if (!hwnd) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) return pid == GetCurrentProcessId();

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;
    wchar_t path[MAX_PATH] = { 0 };
    DWORD size = MAX_PATH;
    bool sameExe = false;
    if (QueryFullProcessImageNameW(hProc, 0, path, &size)) {
        wchar_t selfPath[MAX_PATH] = { 0 };
        DWORD selfSize = MAX_PATH;
        if (QueryFullProcessImageNameW(GetCurrentProcess(), 0, selfPath, &selfSize)) {
            sameExe = (_wcsicmp(path, selfPath) == 0);
        }
    }
    CloseHandle(hProc);
    return sameExe;
}

static HWND FindOwnedPerdangaWindow() {
    HWND hwnd = FindWindowW(L"Perdanga11WindowClass", nullptr);
    return IsWindowOwnedByCurrentProcess(hwnd) ? hwnd : nullptr;
}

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
            bool interceptWin = Config::IsInterceptWinKeyEnabled();

            const wchar_t* autostartText = Config::IsRussian() ? L"\x0410\x0432\x0442\x043E\x0437\x0430\x043F\x0443\x0441\x043A \x043F\x0440\x0438 \x0441\x0442\x0430\x0440\x0442\x0435" : L"Run at Startup";
            const wchar_t* winkeyText = Config::IsRussian()
                ? L"\x041F\x0435\x0440\x0435\x0445\x0432\x0430\x0442\x044B\x0432\x0430\x0442\x044C Win (\x044D\x043A\x0441\x043F\x0435\x0440\x0438\x043C\x0435\x043D\x0442\x0430\x043B\x044C\x043D\x043E)"
                : L"Intercept Win key (experimental)";
            const wchar_t* configText = Config::IsRussian() ? L"\x041E\x0442\x043A\x0440\x044B\x0442\x044C config.ini" : L"Edit config.ini";
            const wchar_t* langTitle = Config::IsRussian() ? L"\x042F\x0437\x044B\x043A" : L"Language";
            const wchar_t* exitText = Config::IsRussian() ? L"\x0412\x044B\x0445\x043E\x0434" : L"Exit";

            AppendMenuW(hMenu, MF_STRING | (autostart ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_AUTOSTART, autostartText);
            AppendMenuW(hMenu, MF_STRING | (interceptWin ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_WINKEY, winkeyText);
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
            } else if (clicked == ID_TRAY_WINKEY) {
                bool newVal = !Config::IsInterceptWinKeyEnabled();
                if (newVal) {
                    const wchar_t* warn = Config::IsRussian()
                        ? L"\x041F\x0435\x0440\x0435\x0445\x0432\x0430\x0442 Win-\x043A\x043B\x0430\x0432\x0438\x0448\x0438 \x0438\x0441\x043F\x043E\x043B\x044C\x0437\x0443\x0435\x0442 \x0433\x043B\x043E\x0431\x0430\x043B\x044C\x043D\x044B\x0439 \x043A\x043B\x0430\x0432\x0438\x0430\x0442\x0443\x0440\x043D\x044B\x0439 hook \x0438 \x043C\x043E\x0436\x0435\x0442 \x0432\x043B\x0438\x044F\x0442\x044C \x043D\x0430 \x0441\x043E\x0447\x0435\x0442\x0430\x043D\x0438\x044F \x043A\x043B\x0430\x0432\x0438\x0448, IME, \x0438\x0433\x0440\x044B \x0438\x043B\x0438 \x043F\x0440\x043E\x0433\x0440\x0430\x043C\x043C\x044B \x0434\x043E\x0441\x0442\x0443\x043F\x0430. \x0412\x043A\x043B\x044E\x0447\x0438\x0442\x044C?"
                        : L"Intercepting the Win key uses a global keyboard hook and may affect shortcuts, IME, games, or accessibility software. Enable it?";
                    if (MessageBoxW(hwnd, warn, L"Perdanga11", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
                        // user declined
                    } else {
                        Config::SetInterceptWinKey(true);
                        Hooks::SetWinKeyInterceptionEnabled(true);
                    }
                } else {
                    Config::SetInterceptWinKey(false);
                    Hooks::SetWinKeyInterceptionEnabled(false);
                }
            } else if (clicked == ID_TRAY_OPEN_CONFIG) {
                if ((INT_PTR)ShellExecuteW(nullptr, L"open", Config::GetConfigPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) {
                    Log::Win32Error(L"ShellExecuteW(config open)");
                }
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
                PostQuitMessage(0);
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

        DeleteFileW((targetPath + L":Zone.Identifier").c_str());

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

        HWND existingWnd = FindOwnedPerdangaWindow();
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
            HWND existingWnd = FindOwnedPerdangaWindow();
            if (existingWnd) {
                PostMessageW(existingWnd, WM_APP_TOGGLE_MENU, 0, 0);
            }
        }
        return 0;
    }

    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hrCo)) {
        Log::HresultError(L"CoInitializeEx", hrCo);
        MessageBoxW(nullptr, L"Failed to initialize COM.", L"Perdanga11", MB_OK | MB_ICONERROR);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::Status gdipStatus = Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr);
    if (gdipStatus != Gdiplus::Ok) {
        Log::Debugf(L"Perdanga11: GdiplusStartup failed (status=%d)\n", (int)gdipStatus);
        MessageBoxW(nullptr, L"Failed to initialize GDI+.", L"Perdanga11", MB_OK | MB_ICONERROR);
        CoUninitialize();
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    Config::RegisterShellContextMenu();

    HWND hMainWnd = MenuWindow::Create(hInstance);
    if (!hMainWnd) {
        MessageBoxW(nullptr, L"Failed to create main window.", L"Perdanga11", MB_OK | MB_ICONERROR);
        Gdiplus::GdiplusShutdown(gdiplusToken);
        CoUninitialize();
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }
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
    if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        Log::Win32Error(L"Shell_NotifyIconW(NIM_ADD)");
    }

    LONG_PTR prevProc = SetWindowLongPtrW(hMainWnd, GWLP_WNDPROC, (LONG_PTR)SubclassedTrayProc);
    SetWindowLongPtrW(hMainWnd, GWLP_USERDATA, prevProc);

    // Fallback hotkey: always available, even when Win key interception is disabled.
    if (!RegisterHotKey(hMainWnd, ID_HOTKEY_TOGGLE, MOD_CONTROL | MOD_ALT, VK_SPACE)) {
        Log::Win32Error(L"RegisterHotKey(Ctrl+Alt+Space)");
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_HOTKEY && msg.wParam == ID_HOTKEY_TOGGLE) {
            MenuWindow::Toggle(!MenuWindow::g_isVisible);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnregisterHotKey(hMainWnd, ID_HOTKEY_TOGGLE);

    Hooks::Uninstall();
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    IconCache::Clear();

    if (hMutex) {
        CloseHandle(hMutex);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    CoUninitialize();

    return 0;
}