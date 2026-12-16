#pragma once
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <shlobj.h>
#include <powrprof.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <vector>
#include <string>
#include <atomic>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <deque>
#include "Config.hpp"
#include "AppIndexer.hpp"
#include "Hooks.hpp"
#include "resource.h"

#define ID_MENU_PIN_ACTION 3000
#define ID_MENU_RUN_ADMIN 3001
#define ID_MENU_OPEN_LOCATION 3002
#define ID_MENU_COPY_PATH 3003
#define ID_MENU_PIN_CUSTOM_FILE 3004
#define ID_MENU_PIN_CUSTOM_DIR 3005

#define ID_PIN_TO_TAB_BASE 3100
#define ID_SETTINGS_ADD_TAB 6500
#define ID_SETTINGS_RENAME_CURRENT 6501
#define ID_SETTINGS_DELETE_CURRENT 6502

#define ID_LANG_AUTO 6601
#define ID_LANG_EN   6602
#define ID_LANG_RU   6603

#define ID_FOOTER_ADD          6700
#define ID_FOOTER_REMOVE       6701
#define ID_ABOUT_PSS           6702
#define ID_FOOTER_TOGGLE_BASE  6710

class MenuInteraction {
public:
    static inline bool g_isPowerMenuOpen = false;
    static inline int g_powerMenuHoverIndex = -1;
    static inline bool g_isModalDialogOpen = false;

    static void ApplyMenuTheme() {
        typedef enum PreferredAppMode {
            Default,
            AllowDark,
            ForceDark,
            ForceLight,
            Max
        } PreferredAppMode;

        using fnSetPreferredAppMode = PreferredAppMode(WINAPI*)(PreferredAppMode);
        HMODULE hUxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (hUxtheme) {
            auto SetPreferredAppMode = (fnSetPreferredAppMode)GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135));
            if (SetPreferredAppMode) {
                SetPreferredAppMode(Config::IsDarkMode() ? ForceDark : ForceLight);
            }
            FreeLibrary(hUxtheme);
        }
    }

    static bool EnableShutdownPrivilege() {
        HANDLE hToken;
        TOKEN_PRIVILEGES tkp;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tkp.Privileges[0].Luid);
            tkp.PrivilegeCount = 1;
            tkp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(hToken, FALSE, &tkp, 0, nullptr, 0);
            CloseHandle(hToken);
            return true;
        }
        return false;
    }

    static void DoLock() {
        LockWorkStation();
    }

    static void DoSleep() {
        if (!SetSuspendState(FALSE, TRUE, FALSE)) {
            ShellExecuteW(nullptr, L"open", L"rundll32.exe", L"powrprof.dll,SetSuspendState 0,1,0", nullptr, SW_HIDE);
        }
    }

    static void DoShutdown() {
        EnableShutdownPrivilege();
        if (!ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF | EWX_FORCEIFHUNG, SHTDN_REASON_MAJOR_OPERATINGSYSTEM | SHTDN_REASON_MINOR_UPGRADE)) {
            ShellExecuteW(nullptr, L"open", L"shutdown.exe", L"/s /t 0", nullptr, SW_HIDE);
        }
    }

    static void DoRestart() {
        EnableShutdownPrivilege();
        if (!ExitWindowsEx(EWX_REBOOT | EWX_FORCEIFHUNG, SHTDN_REASON_MAJOR_OPERATINGSYSTEM | SHTDN_REASON_MINOR_UPGRADE)) {
            ShellExecuteW(nullptr, L"open", L"shutdown.exe", L"/r /t 0", nullptr, SW_HIDE);
        }
    }

    struct LaunchJob {
        std::wstring target;
        std::wstring arguments;
        bool asAdmin = false;
        bool isDirectory = false;
    };

    static inline std::mutex g_launchMutex;
    static inline std::condition_variable g_launchCv;
    static inline std::thread g_launchThread;
    static inline std::deque<LaunchJob> g_launchQueue;
    static inline bool g_launchWorkerStarted = false;
    static inline bool g_launchWorkerStop = false;

    static bool EndsWithExe(const std::wstring& path) {
        if (path.length() < 4) return false;
        return _wcsicmp(path.c_str() + path.length() - 4, L".exe") == 0;
    }

    static std::wstring GetParentDirectory(const std::wstring& path) {
        size_t pos = path.find_last_of(L"\\/");
        if (pos == std::wstring::npos) return L"";
        if (pos == 2 && path.length() >= 3 && path[1] == L':') {
            return path.substr(0, 3);
        }
        return path.substr(0, pos);
    }

    static bool TryCreateProcessExe(const LaunchJob& job) {
        if (job.asAdmin || job.isDirectory) return false;
        if (job.target.rfind(L"shell:", 0) == 0 ||
            job.target.rfind(L"ms-", 0) == 0 ||
            job.target.rfind(L"http://", 0) == 0 ||
            job.target.rfind(L"https://", 0) == 0) {
            return false;
        }
        if (!EndsWithExe(job.target)) return false;

        wchar_t expanded[MAX_PATH] = { 0 };
        std::wstring exePath = job.target;
        if (ExpandEnvironmentStringsW(job.target.c_str(), expanded, MAX_PATH)) {
            exePath = expanded;
        }

        std::wstring cmdLine = L"\"" + exePath + L"\"";
        if (!job.arguments.empty()) {
            cmdLine += L" ";
            cmdLine += job.arguments;
        }
        std::wstring workDir = GetParentDirectory(exePath);

        STARTUPINFOW si = { sizeof(si) };
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_SHOWNORMAL;
        PROCESS_INFORMATION pi = {};

        std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
        cmdBuf.push_back(L'\0');

        if (CreateProcessW(
                exePath.c_str(),
                cmdBuf.data(),
                nullptr,
                nullptr,
                FALSE,
                0,
                nullptr,
                workDir.empty() ? nullptr : workDir.c_str(),
                &si,
                &pi)) {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            return true;
        }
        return false;
    }

    static void ExecuteLaunchJob(const LaunchJob& job) {
        if (TryCreateProcessExe(job)) {
            return;
        }

        std::wstring workDir;
        if (!job.isDirectory &&
            job.target.rfind(L"shell:", 0) != 0 &&
            job.target.rfind(L"ms-", 0) != 0 &&
            job.target.rfind(L"http://", 0) != 0 &&
            job.target.rfind(L"https://", 0) != 0) {
            workDir = GetParentDirectory(job.target);
        }

        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOASYNC | (job.asAdmin ? 0 : SEE_MASK_FLAG_NO_UI);
        sei.lpVerb = job.asAdmin ? L"runas" : L"open";
        sei.lpFile = job.target.c_str();
        sei.lpParameters = job.arguments.empty() ? nullptr : job.arguments.c_str();
        sei.lpDirectory = workDir.empty() ? nullptr : workDir.c_str();
        sei.nShow = SW_SHOWNORMAL;

        if (!ShellExecuteExW(&sei)) {
            OutputDebugStringW(L"Perdanga11: ShellExecuteExW failed for target\n");
        }
    }

    static void EnsureLaunchWorker() {
        std::lock_guard<std::mutex> lock(g_launchMutex);
        if (g_launchWorkerStarted) return;
        g_launchWorkerStop = false;
        g_launchWorkerStarted = true;
        g_launchThread = std::thread([]() {
            HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            bool needUninit = SUCCEEDED(hrCo);
            for (;;) {
                LaunchJob job;
                {
                    std::unique_lock<std::mutex> lock(g_launchMutex);
                    g_launchCv.wait(lock, []() { return g_launchWorkerStop || !g_launchQueue.empty(); });
                    if (g_launchWorkerStop && g_launchQueue.empty()) break;
                    job = std::move(g_launchQueue.front());
                    g_launchQueue.pop_front();
                }
                ExecuteLaunchJob(job);
            }
            if (needUninit) CoUninitialize();
        });
    }

    static void StopLaunchWorker() {
        {
            std::lock_guard<std::mutex> lock(g_launchMutex);
            if (!g_launchWorkerStarted) return;
            g_launchWorkerStop = true;
        }
        g_launchCv.notify_all();
        if (g_launchThread.joinable()) {
            g_launchThread.join();
        }
        std::lock_guard<std::mutex> lock(g_launchMutex);
        g_launchWorkerStarted = false;
        g_launchWorkerStop = false;
        g_launchQueue.clear();
    }

    static void EnqueueLaunch(LaunchJob job) {
        EnsureLaunchWorker();
        {
            std::lock_guard<std::mutex> lock(g_launchMutex);
            if (g_launchWorkerStop) return;
            g_launchQueue.push_back(std::move(job));
        }
        g_launchCv.notify_one();
    }

    static void LaunchShellTarget(const std::wstring& target, const std::wstring& arguments = L"") {
        if (target.empty()) return;
        LaunchJob job;
        job.target = target;
        job.arguments = arguments;
        EnqueueLaunch(std::move(job));
    }

    static void ExecuteApp(const AppItem& item, bool asAdmin) {
        if (item.isDirectory) {
            if (!Config::DoesFolderExist(item.target)) {
                const wchar_t* msg = Config::IsRussian()
                    ? L"\x0412\x044B\x0431\x0440\x0430\x043D\x043D\x0430\x044F \x043F\x0430\x043F\x043A\x0430 \x043D\x0435 \x0441\x0443\x0449\x0435\x0441\x0442\x0432\x0443\x0435\x0442 \x0438\x043B\x0438 \x043D\x0435\x0434\x043E\x0441\x0442\x0443\x043F\x043D\x0430."
                    : L"The selected folder does not exist or is unavailable.";
                MessageBoxW(nullptr, msg, L"Perdanga11", MB_OK | MB_ICONWARNING);
                return;
            }
        }
        Hooks::DismissNativeShellOverlays();
        LaunchJob job;
        job.target = item.target;
        job.arguments = item.arguments;
        job.asAdmin = asAdmin;
        job.isDirectory = item.isDirectory;
        EnqueueLaunch(std::move(job));
    }

    static void ExecuteFooterButton(const Config::FooterButton& button) {
        if (button.command.empty()) return;

        std::wstring cmd = button.command;
        size_t first = cmd.find_first_not_of(L" \t");
        if (first == std::wstring::npos) return;
        cmd = cmd.substr(first);

        std::wstring file;
        std::wstring args;
        if (cmd[0] == L'"') {
            size_t endQuote = cmd.find(L'"', 1);
            if (endQuote != std::wstring::npos) {
                file = cmd.substr(1, endQuote - 1);
                args = cmd.substr(endQuote + 1);
            } else {
                file = cmd.substr(1);
            }
        } else {
            size_t space = cmd.find_first_of(L" \t");
            if (space == std::wstring::npos) {
                file = cmd;
            } else {
                file = cmd.substr(0, space);
                args = cmd.substr(space + 1);
            }
        }

        size_t argStart = args.find_first_not_of(L" \t");
        args = (argStart == std::wstring::npos) ? L"" : args.substr(argStart);

        Hooks::DismissNativeShellOverlays();
        LaunchJob job;
        job.target = file;
        job.arguments = args;
        job.asAdmin = button.isAdmin;
        EnqueueLaunch(std::move(job));
    }

    static void CopyToClipboard(HWND hWnd, const std::wstring& text) {
        if (!OpenClipboard(hWnd)) return;
        EmptyClipboard();
        size_t bytes = (text.length() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem) {
            void* pLock = GlobalLock(hMem);
            if (pLock) {
                memcpy(pLock, text.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            }
        }
        CloseClipboard();
    }

    static void OpenItemLocation(const AppItem& item) {
        std::wstring target = AppIndexer::ResolveItemRealTargetPath(item);
        std::wstring param = L"/select,\"" + target + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", param.c_str(), nullptr, SW_SHOWNORMAL);
    }

    static bool PromptAddFile(HWND hWnd, std::wstring& outName, std::wstring& outPath) {
        g_isModalDialogOpen = true;

        wchar_t filePath[MAX_PATH] = { 0 };
        OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
        ofn.hwndOwner = hWnd;
        ofn.lpstrFilter = Config::IsRussian() ? L"\x041F\x043E\x0438\x0441\x043A \x043F\x0440\x043E\x0433\x0440\x0430\x043C\x043C \x0438 \x0444\x0430\x0439\x043B\x043E\x0432 (*.*)\0*.*\0" : L"Applications & Files (*.*)\0*.*\0";
        ofn.lpstrFile = filePath;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;

        bool ok = false;
        if (GetOpenFileNameW(&ofn)) {
            std::wstring fullPath(filePath);
            size_t lastSlash = fullPath.find_last_of(L"\\/");
            std::wstring fileName = (lastSlash != std::wstring::npos) ? fullPath.substr(lastSlash + 1) : fullPath;
            size_t dotPos = fileName.find_last_of(L'.');
            outName = (dotPos != std::wstring::npos) ? fileName.substr(0, dotPos) : fileName;
            outPath = fullPath;
            ok = true;
        }

        g_isModalDialogOpen = false;
        SetForegroundWindow(hWnd);
        return ok;
    }

    static bool PromptAddFolder(HWND hWnd, std::wstring& outName, std::wstring& outPath) {
        g_isModalDialogOpen = true;
        bool ok = false;

        IFileDialog* pfd = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
            DWORD dwOptions;
            if (SUCCEEDED(pfd->GetOptions(&dwOptions))) {
                pfd->SetOptions(dwOptions | FOS_PICKFOLDERS);
            }
            if (SUCCEEDED(pfd->Show(hWnd))) {
                IShellItem* psi = nullptr;
                if (SUCCEEDED(pfd->GetResult(&psi)) && psi) {
                    PWSTR pszPath = nullptr;
                    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                        outPath = pszPath;
                        size_t lastSlash = outPath.find_last_of(L"\\/");
                        outName = (lastSlash != std::wstring::npos) ? outPath.substr(lastSlash + 1) : outPath;
                        if (outName.empty()) outName = outPath;
                        CoTaskMemFree(pszPath);
                        ok = true;
                    }
                    psi->Release();
                }
            }
            pfd->Release();
        }

        g_isModalDialogOpen = false;
        SetForegroundWindow(hWnd);
        return ok;
    }

    static bool PromptTabNameDialog(HWND hParent, const wchar_t* title, std::wstring& inOutName) {
        g_isModalDialogOpen = true;

        struct DlgState {
            std::wstring name;
            bool accepted = false;
            HWND hEdit = nullptr;
            HWND hBtnSave = nullptr;
            HWND hBtnCancel = nullptr;
            HBRUSH hbrBg = nullptr;
            HBRUSH hbrEdit = nullptr;
            COLORREF clrBg = 0;
            COLORREF clrText = 0;
            COLORREF clrEdit = 0;
            COLORREF clrBorder = 0;
            HFONT hFontMain = nullptr;
            HFONT hFontBold = nullptr;
        };

        DlgState state;
        state.name = inOutName;

        bool isDark = Config::IsDarkMode();
        state.clrBg = isDark ? RGB(32, 32, 32) : RGB(243, 243, 246);
        state.clrText = isDark ? RGB(255, 255, 255) : RGB(25, 25, 25);
        state.clrEdit = isDark ? RGB(42, 42, 42) : RGB(255, 255, 255);
        state.clrBorder = isDark ? RGB(60, 60, 60) : RGB(200, 200, 200);

        state.hbrBg = CreateSolidBrush(state.clrBg);
        state.hbrEdit = CreateSolidBrush(state.clrEdit);

        state.hFontMain = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");

        state.hFontBold = CreateFontW(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");

        static bool s_classRegistered = false;
        if (!s_classRegistered) {
            WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
            wc.lpfnWndProc = [](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
                DlgState* pState = (DlgState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
                switch (msg) {
                    case WM_CREATE: {
                        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
                        pState = (DlgState*)cs->lpCreateParams;
                        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pState);

                        const wchar_t* lblText = Config::IsRussian() ? L"\x041D\x0430\x0437\x0432\x0430\x043D\x0438\x0435 \x0432\x043A\x043B\x0430\x0434\x043A\x0438:" : L"Tab Name:";
                        HWND hLbl = CreateWindowExW(0, L"STATIC", lblText, WS_CHILD | WS_VISIBLE, 24, 18, 280, 20, hWnd, nullptr, nullptr, nullptr);
                        SendMessageW(hLbl, WM_SETFONT, (WPARAM)pState->hFontBold, TRUE);

                        pState->hEdit = CreateWindowExW(0, L"EDIT", pState->name.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 24, 44, 308, 28, hWnd, (HMENU)101, nullptr, nullptr);
                        SendMessageW(pState->hEdit, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);
                        SendMessageW(pState->hEdit, EM_SETSEL, 0, -1);

                        int curY = 88;
                        const wchar_t* saveText = Config::IsRussian() ? L"\x0421\x043E\x0445\x0440\x0430\x043D\x0438\x0442\x044C" : L"Save";
                        const wchar_t* cancelText = Config::IsRussian() ? L"\x041E\x0442\x043C\x0435\x043D\x0430" : L"Cancel";

                        pState->hBtnSave = CreateWindowExW(0, L"BUTTON", saveText, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 148, curY, 88, 30, hWnd, (HMENU)IDOK, nullptr, nullptr);
                        pState->hBtnCancel = CreateWindowExW(0, L"BUTTON", cancelText, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 244, curY, 88, 30, hWnd, (HMENU)IDCANCEL, nullptr, nullptr);

                        SetFocus(pState->hEdit);
                        return 0;
                    }
                    case WM_ERASEBKGND: {
                        HDC hdc = (HDC)wParam;
                        RECT rc;
                        GetClientRect(hWnd, &rc);
                        FillRect(hdc, &rc, pState->hbrBg);
                        return 1;
                    }
                    case WM_CTLCOLORSTATIC: {
                        HDC hdc = (HDC)wParam;
                        SetTextColor(hdc, pState->clrText);
                        SetBkColor(hdc, pState->clrBg);
                        return (LRESULT)pState->hbrBg;
                    }
                    case WM_CTLCOLOREDIT: {
                        HDC hdc = (HDC)wParam;
                        SetTextColor(hdc, pState->clrText);
                        SetBkColor(hdc, pState->clrEdit);
                        return (LRESULT)pState->hbrEdit;
                    }
                    case WM_DRAWITEM: {
                        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
                        HDC hdc = dis->hDC;
                        RECT rc = dis->rcItem;

                        if (dis->CtlID == IDOK) {
                            bool isDown = (dis->itemState & ODS_SELECTED);
                            HBRUSH hBr = CreateSolidBrush(isDown ? RGB(0, 90, 170) : RGB(0, 103, 192));
                            HPEN hPen = CreatePen(PS_SOLID, 1, RGB(0, 120, 215));
                            HGDIOBJ oldBr = SelectObject(hdc, hBr);
                            HGDIOBJ oldPen = SelectObject(hdc, hPen);
                            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
                            SelectObject(hdc, oldBr);
                            SelectObject(hdc, oldPen);
                            DeleteObject(hBr);
                            DeleteObject(hPen);

                            SetTextColor(hdc, RGB(255, 255, 255));
                            SetBkMode(hdc, TRANSPARENT);
                            SelectObject(hdc, pState->hFontBold);
                            const wchar_t* str = Config::IsRussian() ? L"\x0421\x043E\x0445\x0440\x0430\x043D\x0438\x0442\x044C" : L"Save";
                            DrawTextW(hdc, str, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            return TRUE;
                        }

                        if (dis->CtlID == IDCANCEL) {
                            bool isDown = (dis->itemState & ODS_SELECTED);
                            HBRUSH hBr = CreateSolidBrush(isDown ? RGB(60, 60, 60) : (Config::IsDarkMode() ? RGB(45, 45, 45) : RGB(225, 225, 225)));
                            HPEN hPen = CreatePen(PS_SOLID, 1, pState->clrBorder);
                            HGDIOBJ oldBr = SelectObject(hdc, hBr);
                            HGDIOBJ oldPen = SelectObject(hdc, hPen);
                            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
                            SelectObject(hdc, oldBr);
                            SelectObject(hdc, oldPen);
                            DeleteObject(hBr);
                            DeleteObject(hPen);

                            SetTextColor(hdc, pState->clrText);
                            SetBkMode(hdc, TRANSPARENT);
                            SelectObject(hdc, pState->hFontMain);
                            const wchar_t* str = Config::IsRussian() ? L"\x041E\x0442\x043C\x0435\x043D\x0430" : L"Cancel";
                            DrawTextW(hdc, str, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            return TRUE;
                        }

                        return FALSE;
                    }
                    case WM_COMMAND: {
                        int id = LOWORD(wParam);
                        if (id == IDOK) {
                            wchar_t buf[256] = { 0 };
                            GetWindowTextW(pState->hEdit, buf, 256);
                            pState->name = buf;
                            pState->accepted = !pState->name.empty();
                            DestroyWindow(hWnd);
                            return 0;
                        }
                        if (id == IDCANCEL) {
                            pState->accepted = false;
                            DestroyWindow(hWnd);
                            return 0;
                        }
                        break;
                    }
                    case WM_DESTROY: {
                        DeleteObject(pState->hbrBg);
                        DeleteObject(pState->hbrEdit);
                        DeleteObject(pState->hFontMain);
                        DeleteObject(pState->hFontBold);
                        return 0;
                    }
                    case WM_CLOSE: {
                        pState->accepted = false;
                        DestroyWindow(hWnd);
                        return 0;
                    }
                }
                return DefWindowProcW(hWnd, msg, wParam, lParam);
            };
            wc.hInstance = GetModuleHandle(nullptr);
            wc.lpszClassName = L"PerdangaCleanModalDialog";
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = nullptr;
            RegisterClassExW(&wc);
            s_classRegistered = true;
        }

        int dlgW = 368;
        int dlgH = 162;

        RECT parentRect;
        GetWindowRect(hParent, &parentRect);
        int dlgX = parentRect.left + (parentRect.right - parentRect.left - dlgW) / 2;
        int dlgY = parentRect.top + (parentRect.bottom - parentRect.top - dlgH) / 2;

        HWND hDlg = CreateWindowExW(
            WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
            L"PerdangaCleanModalDialog", title,
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
            dlgX, dlgY, dlgW, dlgH,
            hParent, nullptr, GetModuleHandle(nullptr), &state
        );

        BOOL bDark = isDark;
        DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &bDark, sizeof(bDark));
        DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(hDlg, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        COLORREF bdr = state.clrBorder;
        DwmSetWindowAttribute(hDlg, DWMWA_BORDER_COLOR, &bdr, sizeof(bdr));

        MSG msg;
        while (IsWindow(hDlg)) {
            if (!GetMessageW(&msg, nullptr, 0, 0)) {
                PostQuitMessage((int)msg.wParam);
                break;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                DestroyWindow(hDlg);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        g_isModalDialogOpen = false;
        SetForegroundWindow(hParent);

        if (state.accepted) {
            inOutName = state.name;
            return true;
        }
        return false;
    }

    static int ShowItemContextMenu(HWND hWnd, POINT pt, const AppItem& targetItem, int currentActiveTabIndex) {
        g_isModalDialogOpen = true;
        ApplyMenuTheme();

        HMENU hMenu = CreatePopupMenu();

        if (currentActiveTabIndex >= 0 && currentActiveTabIndex < (int)Config::g_tabs.size()) {
            const auto& activeTab = Config::g_tabs[currentActiveTabIndex];
            bool isPinnedInActive = Config::IsAppPinned(targetItem.name, activeTab.items);

            std::wstring activeLabel;
            if (activeTab.id == L"pinned") {
                activeLabel = isPinnedInActive
                    ? (Config::IsRussian() ? L"\x041E\x0442\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x043E\x0442 \x043D\x0430\x0447\x0430\x043B\x044C\x043D\x043E\x0433\x043E \x044D\x043A\x0440\x0430\x043D\x0430" : L"Unpin from Start")
                    : (Config::IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x043D\x0430 \x043D\x0430\x0447\x0430\x043B\x044C\x043D\x043E\x0433\x043E \x044D\x043A\x0440\x0430\x043D\x0435" : L"Pin to Start");
            } else {
                std::wstring tabName = Config::GetTabDisplayName(activeTab);
                activeLabel = isPinnedInActive
                    ? (Config::IsRussian() ? (L"\x0423\x0431\x0440\x0430\x0442\x044C \x0438\x0437 \x0432\x043A\x043B\x0430\x0434\x043A\x0438 \x00AB" + tabName + L"\x00BB") : (L"Remove from \"" + tabName + L"\""))
                    : (Config::IsRussian() ? (L"\x0414\x043E\x0431\x0430\x0432\x0438\x0442\x044C \x0432\x043E \x0432\x043A\x043B\x0430\x0434\x043A\x0443 \x00AB" + tabName + L"\x00BB") : (L"Add to \"" + tabName + L"\""));
            }
            AppendMenuW(hMenu, MF_STRING, ID_MENU_PIN_ACTION, activeLabel.c_str());
        }

        HMENU hSubTabs = CreatePopupMenu();
        for (size_t i = 0; i < Config::g_tabs.size(); ++i) {
            bool pinnedInThisTab = Config::IsAppPinned(targetItem.name, Config::g_tabs[i].items);
            UINT flags = MF_STRING;
            if (pinnedInThisTab) flags |= MF_CHECKED;

            std::wstring itemText = Config::GetTabDisplayName(Config::g_tabs[i]);
            AppendMenuW(hSubTabs, flags, ID_PIN_TO_TAB_BASE + (UINT)i, itemText.c_str());
        }
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hSubTabs, Config::IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x0432\x043E \x0432\x043A\x043B\x0430\x0434\x043A\x0443" : L"Pin to tab");

        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        if (!targetItem.isDirectory && targetItem.target.rfind(L"shell:", 0) != 0 && targetItem.target.rfind(L"ms-", 0) != 0) {
            const wchar_t* adminText = Config::IsRussian() ? L"\x0417\x0430\x043F\x0443\x0441\x043A \x043E\x0442 \x0438\x043C\x0435\x043D\x0438 \x0430\x0434\x043C\x0438\x043D\x0438\x0441\x0442\x0440\x0430\x0442\x043E\x0440\x0430" : L"Run as administrator";
            AppendMenuW(hMenu, MF_STRING, ID_MENU_RUN_ADMIN, adminText);
        }
        if (!targetItem.isDirectory && targetItem.target.rfind(L"shell:", 0) != 0 && targetItem.target.rfind(L"ms-", 0) != 0) {
            const wchar_t* locText = Config::IsRussian() ? L"\x041F\x0435\x0440\x0435\x0439\x0442\x0438 \x043A \x0440\x0430\x0441\x043F\x043E\x043B\x043E\x0436\x0435\x043D\x0438\x044E" : L"Open file location";
            AppendMenuW(hMenu, MF_STRING, ID_MENU_OPEN_LOCATION, locText);
        }
        if (targetItem.target.rfind(L"shell:", 0) != 0 && targetItem.target.rfind(L"ms-", 0) != 0) {
            const wchar_t* copyPathText = Config::IsRussian() ? L"\x041A\x043E\x043F\x0438\x0440\x043E\x0432\x0430\x0442\x044C \x043F\x0443\x0442\x044C" : L"Copy path";
            AppendMenuW(hMenu, MF_STRING, ID_MENU_COPY_PATH, copyPathText);
        }

        int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hWnd, nullptr);
        DestroyMenu(hMenu);

        g_isModalDialogOpen = false;
        return cmd;
    }

    static int ShowBackgroundContextMenu(HWND hWnd, POINT pt) {
        g_isModalDialogOpen = true;
        ApplyMenuTheme();

        HMENU hMenu = CreatePopupMenu();
        const wchar_t* addAppText = Config::IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x043F\x0440\x043E\x0433\x0440\x0430\x043C\x043C\x0443/\x0444\x0430\x0439\x043B..." : L"Pin application/file...";
        const wchar_t* addFolderText = Config::IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x043F\x0430\x043F\x043A\x0443..." : L"Pin folder...";

        AppendMenuW(hMenu, MF_STRING, ID_MENU_PIN_CUSTOM_FILE, addAppText);
        AppendMenuW(hMenu, MF_STRING, ID_MENU_PIN_CUSTOM_DIR, addFolderText);

        int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hWnd, nullptr);
        DestroyMenu(hMenu);

        g_isModalDialogOpen = false;
        return cmd;
    }

    static int ShowTabHeaderContextMenu(HWND hWnd, POINT pt, int tabIndex) {
        g_isModalDialogOpen = true;
        ApplyMenuTheme();

        HMENU hMenu = CreatePopupMenu();
        if (tabIndex >= 0 && tabIndex < (int)Config::g_tabs.size()) {
            std::wstring tabName = Config::GetTabDisplayName(Config::g_tabs[tabIndex]);
            std::wstring renText = Config::IsRussian() ? (L"\x041F\x0435\x0440\x0435\x0438\x043C\x0435\x043D\x043E\x0432\x0430\x0442\x044C \x00AB" + tabName + L"\x00BB...") : (L"Rename \"" + tabName + L"\"...");
            const wchar_t* delText = Config::IsRussian() ? L"\x0423\x0434\x0430\x043B\x0438\x0442\x044C \x0432\x043A\x043B\x0430\x0434\x043A\x0443" : L"Delete Tab";

            AppendMenuW(hMenu, MF_STRING, ID_SETTINGS_RENAME_CURRENT, renText.c_str());
            if (Config::g_tabs.size() > 1) {
                AppendMenuW(hMenu, MF_STRING, ID_SETTINGS_DELETE_CURRENT, delText);
            }
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        }

        UINT addFlags = MF_STRING;
        if (!Config::CanAddTab()) addFlags |= MF_GRAYED;
        const wchar_t* addTabText = Config::IsRussian() ? L"+ \x0414\x043E\x0431\x0430\x0432\x0438\x0442\x044C \x0432\x043A\x043B\x0430\x0434\x043A\x0443..." : L"+ Add New Tab...";
        AppendMenuW(hMenu, addFlags, ID_SETTINGS_ADD_TAB, addTabText);

        HMENU hLangMenu = CreatePopupMenu();
        AppendMenuW(hLangMenu, MF_STRING | (Config::g_configuredLanguage == AppLanguage::Auto ? MF_CHECKED : 0), ID_LANG_AUTO, Config::IsRussian() ? L"\x0410\x0432\x0442\x043E (\x0441\x0438\x0441\x0442\x0435\x043C\x043D\x044B\x0439)" : L"Auto (System)");
        AppendMenuW(hLangMenu, MF_STRING | (Config::g_configuredLanguage == AppLanguage::English ? MF_CHECKED : 0), ID_LANG_EN, L"English");
        AppendMenuW(hLangMenu, MF_STRING | (Config::g_configuredLanguage == AppLanguage::Russian ? MF_CHECKED : 0), ID_LANG_RU, L"\x0420\x0443\x0441\x0441\x043A\x0438\x0439");

        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        const wchar_t* langTitle = Config::IsRussian() ? L"\x042F\x0437\x044B\x043A" : L"Language";
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hLangMenu, langTitle);

        int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hWnd, nullptr);
        DestroyMenu(hMenu);

        g_isModalDialogOpen = false;
        return cmd;
    }

    static int ShowFooterContextMenu(HWND hWnd, POINT pt, int buttonIndex) {
        g_isModalDialogOpen = true;
        ApplyMenuTheme();

        HMENU hMenu = CreatePopupMenu();

        if (buttonIndex >= 0 && buttonIndex < (int)Config::g_footerButtons.size()) {
            const auto& btn = Config::g_footerButtons[buttonIndex];
            std::wstring label = Config::GetFooterButtonLabel(btn);
            if (!btn.builtin) {
                std::wstring removeText = Config::IsRussian()
                    ? (L"\x0423\x0434\x0430\x043B\x0438\x0442\x044C \x00AB" + label + L"\x00BB")
                    : (L"Remove \"" + label + L"\"");
                AppendMenuW(hMenu, MF_STRING, ID_FOOTER_REMOVE, removeText.c_str());
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            }
        }

        const wchar_t* addText = Config::IsRussian() ? L"+ \x0414\x043E\x0431\x0430\x0432\x0438\x0442\x044C \x043A\x043D\x043E\x043F\x043A\x0443..." : L"+ Add Button...";
        AppendMenuW(hMenu, MF_STRING, ID_FOOTER_ADD, addText);
        const wchar_t* aboutText = Config::IsRussian() ? L"\x0427\x0442\x043E \x0442\x0430\x043A\x043E\x0435 PSS?..." : L"What is PSS?...";
        AppendMenuW(hMenu, MF_STRING, ID_ABOUT_PSS, aboutText);
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

        for (size_t i = 0; i < Config::g_footerButtons.size(); ++i) {
            const auto& btn = Config::g_footerButtons[i];
            std::wstring label = Config::GetFooterButtonLabel(btn);
            std::wstring itemText = Config::IsRussian()
                ? (L"\x041F\x043E\x043A\x0430\x0437\x044B\x0432\x0430\x0442\x044C: " + label)
                : (L"Show: " + label);
            UINT flags = MF_STRING;
            if (btn.visible) flags |= MF_CHECKED;
            AppendMenuW(hMenu, flags, ID_FOOTER_TOGGLE_BASE + (UINT)i, itemText.c_str());
        }

        int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hWnd, nullptr);
        DestroyMenu(hMenu);

        g_isModalDialogOpen = false;
        return cmd;
    }

    static bool PromptFooterButtonDialog(HWND hParent, const wchar_t* title,
                                         std::wstring& inOutLabel, std::wstring& inOutCommand,
                                         bool& inOutAdmin, bool& inOutAccent) {
        g_isModalDialogOpen = true;

        struct DlgState {
            std::wstring label;
            std::wstring command;
            bool admin = false;
            bool accent = false;
            bool accepted = false;
            HWND hEditLabel = nullptr;
            HWND hEditCommand = nullptr;
            HWND hCheckAdmin = nullptr;
            HWND hCheckAccent = nullptr;
            HBRUSH hbrBg = nullptr;
            HBRUSH hbrEdit = nullptr;
            COLORREF clrBg = 0;
            COLORREF clrText = 0;
            COLORREF clrEdit = 0;
            COLORREF clrBorder = 0;
            HFONT hFontMain = nullptr;
            HFONT hFontBold = nullptr;
        };

        DlgState state;
        state.label = inOutLabel;
        state.command = inOutCommand;
        state.admin = inOutAdmin;
        state.accent = inOutAccent;

        bool isDark = Config::IsDarkMode();
        state.clrBg = isDark ? RGB(32, 32, 32) : RGB(243, 243, 246);
        state.clrText = isDark ? RGB(255, 255, 255) : RGB(25, 25, 25);
        state.clrEdit = isDark ? RGB(42, 42, 42) : RGB(255, 255, 255);
        state.clrBorder = isDark ? RGB(60, 60, 60) : RGB(200, 200, 200);

        state.hbrBg = CreateSolidBrush(state.clrBg);
        state.hbrEdit = CreateSolidBrush(state.clrEdit);

        state.hFontMain = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");

        state.hFontBold = CreateFontW(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");

        static bool s_classRegistered = false;
        if (!s_classRegistered) {
            WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
            wc.lpfnWndProc = [](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
                DlgState* pState = (DlgState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
                switch (msg) {
                    case WM_CREATE: {
                        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
                        pState = (DlgState*)cs->lpCreateParams;
                        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pState);

                        const wchar_t* lblLabel = Config::IsRussian() ? L"\x041D\x0430\x0437\x0432\x0430\x043D\x0438\x0435 \x043A\x043D\x043E\x043F\x043A\x0438:" : L"Button label:";
                        HWND hLbl1 = CreateWindowExW(0, L"STATIC", lblLabel, WS_CHILD | WS_VISIBLE, 24, 16, 360, 20, hWnd, nullptr, nullptr, nullptr);
                        SendMessageW(hLbl1, WM_SETFONT, (WPARAM)pState->hFontBold, TRUE);

                        pState->hEditLabel = CreateWindowExW(0, L"EDIT", pState->label.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 24, 40, 372, 28, hWnd, (HMENU)101, nullptr, nullptr);
                        SendMessageW(pState->hEditLabel, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);
                        SendMessageW(pState->hEditLabel, EM_SETSEL, 0, -1);

                        const wchar_t* lblCommand = Config::IsRussian() ? L"\x041A\x043E\x043C\x0430\x043D\x0434\x0430 \x0438\x043B\x0438 \x043F\x0443\x0442\x044C:" : L"Command or path:";
                        HWND hLbl2 = CreateWindowExW(0, L"STATIC", lblCommand, WS_CHILD | WS_VISIBLE, 24, 78, 360, 20, hWnd, nullptr, nullptr, nullptr);
                        SendMessageW(hLbl2, WM_SETFONT, (WPARAM)pState->hFontBold, TRUE);

                        pState->hEditCommand = CreateWindowExW(0, L"EDIT", pState->command.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 24, 102, 372, 28, hWnd, (HMENU)102, nullptr, nullptr);
                        SendMessageW(pState->hEditCommand, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);

                        const wchar_t* adminText = Config::IsRussian() ? L"\x0417\x0430\x043F\x0443\x0441\x043A \x043E\x0442 \x0438\x043C\x0435\x043D\x0438 \x0430\x0434\x043C\x0438\x043D\x0438\x0441\x0442\x0440\x0430\x0442\x043E\x0440\x0430" : L"Run as administrator";
                        pState->hCheckAdmin = CreateWindowExW(0, L"BUTTON", adminText, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 140, 372, 24, hWnd, (HMENU)103, nullptr, nullptr);
                        SendMessageW(pState->hCheckAdmin, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);
                        SetWindowTheme(pState->hCheckAdmin, L"", L"");
                        SendMessageW(pState->hCheckAdmin, BM_SETCHECK, pState->admin ? BST_CHECKED : BST_UNCHECKED, 0);

                        const wchar_t* accentText = Config::IsRussian() ? L"\x0412\x044B\x0434\x0435\x043B\x0438\x0442\x044C \x0446\x0432\x0435\x0442\x043E\x043C" : L"Accent highlight";
                        pState->hCheckAccent = CreateWindowExW(0, L"BUTTON", accentText, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 168, 372, 24, hWnd, (HMENU)104, nullptr, nullptr);
                        SendMessageW(pState->hCheckAccent, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);
                        SetWindowTheme(pState->hCheckAccent, L"", L"");
                        SendMessageW(pState->hCheckAccent, BM_SETCHECK, pState->accent ? BST_CHECKED : BST_UNCHECKED, 0);

                        const wchar_t* saveText = Config::IsRussian() ? L"\x0421\x043E\x0445\x0440\x0430\x043D\x0438\x0442\x044C" : L"Save";
                        const wchar_t* cancelText = Config::IsRussian() ? L"\x041E\x0442\x043C\x0435\x043D\x0430" : L"Cancel";

                        CreateWindowExW(0, L"BUTTON", saveText, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 212, 208, 88, 30, hWnd, (HMENU)IDOK, nullptr, nullptr);
                        CreateWindowExW(0, L"BUTTON", cancelText, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 308, 208, 88, 30, hWnd, (HMENU)IDCANCEL, nullptr, nullptr);

                        SetFocus(pState->hEditLabel);
                        return 0;
                    }
                    case WM_ERASEBKGND: {
                        HDC hdc = (HDC)wParam;
                        RECT rc;
                        GetClientRect(hWnd, &rc);
                        FillRect(hdc, &rc, pState->hbrBg);
                        return 1;
                    }
                    case WM_CTLCOLORSTATIC:
                    case WM_CTLCOLORBTN: {
                        HDC hdc = (HDC)wParam;
                        SetTextColor(hdc, pState->clrText);
                        SetBkColor(hdc, pState->clrBg);
                        return (LRESULT)pState->hbrBg;
                    }
                    case WM_CTLCOLOREDIT: {
                        HDC hdc = (HDC)wParam;
                        SetTextColor(hdc, pState->clrText);
                        SetBkColor(hdc, pState->clrEdit);
                        return (LRESULT)pState->hbrEdit;
                    }
                    case WM_DRAWITEM: {
                        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
                        HDC hdc = dis->hDC;
                        RECT rc = dis->rcItem;

                        if (dis->CtlID == IDOK) {
                            bool isDown = (dis->itemState & ODS_SELECTED);
                            HBRUSH hBr = CreateSolidBrush(isDown ? RGB(0, 90, 170) : RGB(0, 103, 192));
                            HPEN hPen = CreatePen(PS_SOLID, 1, RGB(0, 120, 215));
                            HGDIOBJ oldBr = SelectObject(hdc, hBr);
                            HGDIOBJ oldPen = SelectObject(hdc, hPen);
                            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
                            SelectObject(hdc, oldBr);
                            SelectObject(hdc, oldPen);
                            DeleteObject(hBr);
                            DeleteObject(hPen);

                            SetTextColor(hdc, RGB(255, 255, 255));
                            SetBkMode(hdc, TRANSPARENT);
                            SelectObject(hdc, pState->hFontBold);
                            const wchar_t* str = Config::IsRussian() ? L"\x0421\x043E\x0445\x0440\x0430\x043D\x0438\x0442\x044C" : L"Save";
                            DrawTextW(hdc, str, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            return TRUE;
                        }

                        if (dis->CtlID == IDCANCEL) {
                            bool isDown = (dis->itemState & ODS_SELECTED);
                            HBRUSH hBr = CreateSolidBrush(isDown ? RGB(60, 60, 60) : (Config::IsDarkMode() ? RGB(45, 45, 45) : RGB(225, 225, 225)));
                            HPEN hPen = CreatePen(PS_SOLID, 1, pState->clrBorder);
                            HGDIOBJ oldBr = SelectObject(hdc, hBr);
                            HGDIOBJ oldPen = SelectObject(hdc, hPen);
                            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
                            SelectObject(hdc, oldBr);
                            SelectObject(hdc, oldPen);
                            DeleteObject(hBr);
                            DeleteObject(hPen);

                            SetTextColor(hdc, pState->clrText);
                            SetBkMode(hdc, TRANSPARENT);
                            SelectObject(hdc, pState->hFontMain);
                            const wchar_t* str = Config::IsRussian() ? L"\x041E\x0442\x043C\x0435\x043D\x0430" : L"Cancel";
                            DrawTextW(hdc, str, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            return TRUE;
                        }

                        return FALSE;
                    }
                    case WM_COMMAND: {
                        int id = LOWORD(wParam);
                        if (id == IDOK) {
                            wchar_t labelBuf[256] = { 0 };
                            wchar_t cmdBuf[1024] = { 0 };
                            GetWindowTextW(pState->hEditLabel, labelBuf, 256);
                            GetWindowTextW(pState->hEditCommand, cmdBuf, 1024);
                            pState->label = labelBuf;
                            pState->command = cmdBuf;
                            pState->admin = (SendMessageW(pState->hCheckAdmin, BM_GETCHECK, 0, 0) == BST_CHECKED);
                            pState->accent = (SendMessageW(pState->hCheckAccent, BM_GETCHECK, 0, 0) == BST_CHECKED);
                            pState->accepted = !pState->label.empty() && !pState->command.empty();
                            DestroyWindow(hWnd);
                            return 0;
                        }
                        if (id == IDCANCEL) {
                            pState->accepted = false;
                            DestroyWindow(hWnd);
                            return 0;
                        }
                        break;
                    }
                    case WM_DESTROY: {
                        DeleteObject(pState->hbrBg);
                        DeleteObject(pState->hbrEdit);
                        DeleteObject(pState->hFontMain);
                        DeleteObject(pState->hFontBold);
                        return 0;
                    }
                    case WM_CLOSE: {
                        pState->accepted = false;
                        DestroyWindow(hWnd);
                        return 0;
                    }
                }
                return DefWindowProcW(hWnd, msg, wParam, lParam);
            };
            wc.hInstance = GetModuleHandle(nullptr);
            wc.lpszClassName = L"PerdangaFooterModalDialog";
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = nullptr;
            RegisterClassExW(&wc);
            s_classRegistered = true;
        }

        int dlgW = 420;
        int dlgH = 284;

        RECT parentRect = { 0, 0, 0, 0 };
        if (hParent) GetWindowRect(hParent, &parentRect);
        int dlgX = parentRect.left + (parentRect.right - parentRect.left - dlgW) / 2;
        int dlgY = parentRect.top + (parentRect.bottom - parentRect.top - dlgH) / 2;

        HWND hDlg = CreateWindowExW(
            WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
            L"PerdangaFooterModalDialog", title,
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
            dlgX, dlgY, dlgW, dlgH,
            hParent, nullptr, GetModuleHandle(nullptr), &state
        );

        BOOL bDark = isDark;
        DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &bDark, sizeof(bDark));
        DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(hDlg, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        COLORREF bdr = state.clrBorder;
        DwmSetWindowAttribute(hDlg, DWMWA_BORDER_COLOR, &bdr, sizeof(bdr));

        MSG msg;
        while (IsWindow(hDlg)) {
            if (!GetMessageW(&msg, nullptr, 0, 0)) {
                PostQuitMessage((int)msg.wParam);
                break;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                DestroyWindow(hDlg);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        g_isModalDialogOpen = false;
        if (hParent) SetForegroundWindow(hParent);

        if (state.accepted) {
            inOutLabel = state.label;
            inOutCommand = state.command;
            inOutAdmin = state.admin;
            inOutAccent = state.accent;
            return true;
        }
        return false;
    }

    static void PromptPssInfoDialog(HWND hParent) {
        g_isModalDialogOpen = true;

        struct DlgState {
            HBRUSH hbrBg = nullptr;
            HBRUSH hbrEdit = nullptr;
            COLORREF clrBg = 0;
            COLORREF clrText = 0;
            COLORREF clrBorder = 0;
            HFONT hFontMain = nullptr;
            HFONT hFontBold = nullptr;
            HICON hIcon = nullptr;
        };

        DlgState state;

        bool isDark = Config::IsDarkMode();
        state.clrBg = isDark ? RGB(32, 32, 32) : RGB(243, 243, 246);
        state.clrText = isDark ? RGB(255, 255, 255) : RGB(25, 25, 25);
        state.clrBorder = isDark ? RGB(60, 60, 60) : RGB(200, 200, 200);

        state.hbrBg = CreateSolidBrush(state.clrBg);
        state.hbrEdit = CreateSolidBrush(isDark ? RGB(42, 42, 42) : RGB(255, 255, 255));

        state.hFontMain = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");

        state.hFontBold = CreateFontW(17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Display");

        static bool s_classRegistered = false;
        if (!s_classRegistered) {
            WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
            wc.lpfnWndProc = [](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
                DlgState* pState = (DlgState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
                switch (msg) {
                    case WM_CREATE: {
                        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
                        pState = (DlgState*)cs->lpCreateParams;
                        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pState);

                        pState->hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_PSS_ICON),
                            IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR);
                        HWND hIconStatic = CreateWindowExW(0, L"STATIC", nullptr,
                            WS_CHILD | WS_VISIBLE | SS_ICON, 24, 20, 48, 48, hWnd, nullptr, nullptr, nullptr);
                        if (pState->hIcon) {
                            SendMessageW(hIconStatic, STM_SETICON, (WPARAM)pState->hIcon, 0);
                        }

                        const wchar_t* titleText = L"Perdanga Software Solutions";
                        HWND hTitle = CreateWindowExW(0, L"STATIC", titleText,
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 84, 22, 352, 24, hWnd, nullptr, nullptr, nullptr);
                        SendMessageW(hTitle, WM_SETFONT, (WPARAM)pState->hFontBold, TRUE);

                        const wchar_t* subtitleText = Config::IsRussian()
                            ? L"\x0423\x043D\x0438\x0432\x0435\x0440\x0441\x0430\x043B\x044C\x043D\x044B\x0439 \x043D\x0430\x0431\x043E\x0440 \x0438\x043D\x0441\x0442\x0440\x0443\x043C\x0435\x043D\x0442\x043E\x0432 PowerShell \x0434\x043B\x044F \x0440\x0430\x0437\x0432\x0451\x0440\x0442\x044B\x0432\x0430\x043D\x0438\x044F \x0438 \x043D\x0430\x0441\x0442\x0440\x043E\x0439\x043A\x0438 \x043F\x0440\x043E\x0433\x0440\x0430\x043C\x043C \x0432 Windows."
                            : L"An all-in-one PowerShell toolkit for Windows software deployment and configuration.";
                        HWND hSub = CreateWindowExW(0, L"STATIC", subtitleText,
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 84, 48, 352, 40, hWnd, nullptr, nullptr, nullptr);
                        SendMessageW(hSub, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);

                        const wchar_t* bulletsText = Config::IsRussian()
                            ? L"\x2022 \x0423\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0430, \x043E\x0431\x043D\x043E\x0432\x043B\x0435\x043D\x0438\x0435 \x0438 \x0443\x0434\x0430\x043B\x0435\x043D\x0438\x0435 \x043F\x0440\x043E\x0433\x0440\x0430\x043C\x043C (Winget / Chocolatey)\n"
                              L"\x2022 Zapret Manager \x2014 \x043E\x0431\x0445\x043E\x0434 DPI \x0434\x043B\x044F Discord \x0438 YouTube\n"
                              L"\x2022 \x041E\x0447\x0438\x0441\x0442\x043A\x0430 \x0441\x0438\x0441\x0442\x0435\x043C\x044B, \x0442\x0432\x0438\x043A\x0438, debloat \x0438 \x043E\x0431\x043D\x043E\x0432\x043B\x0435\x043D\x0438\x044F Windows\n"
                              L"\x2022 \x0410\x043A\x0442\x0438\x0432\x0430\x0446\x0438\x044F Windows \x0438 Spotify, \x0434\x0440\x0430\x0439\x0432\x0435\x0440\x044B, \x0441\x0432\x0435\x0434\x0435\x043D\x0438\x044F \x043E \x0441\x0438\x0441\x0442\x0435\x043C\x0435\n"
                              L"\x2022 \x0417\x0430\x0433\x0440\x0443\x0437\x043E\x0447\x043D\x044B\x0435 USB \x0438 autounattend.xml"
                            : L"\x2022 Install, update, and uninstall apps (Winget / Chocolatey)\n"
                              L"\x2022 Zapret Manager \x2014 DPI bypass for Discord and YouTube\n"
                              L"\x2022 System cleanup, tweaks, debloat, and Windows updates\n"
                              L"\x2022 Windows and Spotify activation, drivers, system info\n"
                              L"\x2022 Bootable USB and autounattend.xml";
                        HWND hBullets = CreateWindowExW(0, L"STATIC", bulletsText,
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 24, 102, 412, 120, hWnd, nullptr, nullptr, nullptr);
                        SendMessageW(hBullets, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);

                        const wchar_t* openText = Config::IsRussian() ? L"\x041E\x0442\x043A\x0440\x044B\x0442\x044C GitLab" : L"Open GitLab";
                        const wchar_t* closeText = Config::IsRussian() ? L"\x0417\x0430\x043A\x0440\x044B\x0442\x044C" : L"Close";

                        CreateWindowExW(0, L"BUTTON", openText, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 178, 232, 150, 30, hWnd, (HMENU)IDOK, nullptr, nullptr);
                        CreateWindowExW(0, L"BUTTON", closeText, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 336, 232, 100, 30, hWnd, (HMENU)IDCANCEL, nullptr, nullptr);
                        return 0;
                    }
                    case WM_ERASEBKGND: {
                        HDC hdc = (HDC)wParam;
                        RECT rc;
                        GetClientRect(hWnd, &rc);
                        FillRect(hdc, &rc, pState->hbrBg);
                        return 1;
                    }
                    case WM_CTLCOLORSTATIC: {
                        HDC hdc = (HDC)wParam;
                        SetTextColor(hdc, pState->clrText);
                        SetBkColor(hdc, pState->clrBg);
                        return (LRESULT)pState->hbrBg;
                    }
                    case WM_DRAWITEM: {
                        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
                        HDC hdc = dis->hDC;
                        RECT rc = dis->rcItem;

                        if (dis->CtlID == IDOK) {
                            bool isDown = (dis->itemState & ODS_SELECTED);
                            HBRUSH hBr = CreateSolidBrush(isDown ? RGB(0, 90, 170) : RGB(0, 103, 192));
                            HPEN hPen = CreatePen(PS_SOLID, 1, RGB(0, 120, 215));
                            HGDIOBJ oldBr = SelectObject(hdc, hBr);
                            HGDIOBJ oldPen = SelectObject(hdc, hPen);
                            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
                            SelectObject(hdc, oldBr);
                            SelectObject(hdc, oldPen);
                            DeleteObject(hBr);
                            DeleteObject(hPen);

                            SetTextColor(hdc, RGB(255, 255, 255));
                            SetBkMode(hdc, TRANSPARENT);
                            SelectObject(hdc, pState->hFontBold);
                            const wchar_t* str = Config::IsRussian() ? L"\x041E\x0442\x043A\x0440\x044B\x0442\x044C GitLab" : L"Open GitLab";
                            DrawTextW(hdc, str, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            return TRUE;
                        }

                        if (dis->CtlID == IDCANCEL) {
                            bool isDown = (dis->itemState & ODS_SELECTED);
                            HBRUSH hBr = CreateSolidBrush(isDown ? RGB(60, 60, 60) : (Config::IsDarkMode() ? RGB(45, 45, 45) : RGB(225, 225, 225)));
                            HPEN hPen = CreatePen(PS_SOLID, 1, pState->clrBorder);
                            HGDIOBJ oldBr = SelectObject(hdc, hBr);
                            HGDIOBJ oldPen = SelectObject(hdc, hPen);
                            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
                            SelectObject(hdc, oldBr);
                            SelectObject(hdc, oldPen);
                            DeleteObject(hBr);
                            DeleteObject(hPen);

                            SetTextColor(hdc, pState->clrText);
                            SetBkMode(hdc, TRANSPARENT);
                            SelectObject(hdc, pState->hFontMain);
                            const wchar_t* str = Config::IsRussian() ? L"\x0417\x0430\x043A\x0440\x044B\x0442\x044C" : L"Close";
                            DrawTextW(hdc, str, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            return TRUE;
                        }

                        return FALSE;
                    }
                    case WM_COMMAND: {
                        int id = LOWORD(wParam);
                        if (id == IDOK) {
                            ShellExecuteW(nullptr, L"open", L"https://gitlab.com/perdanga/perdanga-software-solutions", nullptr, nullptr, SW_SHOWNORMAL);
                            DestroyWindow(hWnd);
                            return 0;
                        }
                        if (id == IDCANCEL) {
                            DestroyWindow(hWnd);
                            return 0;
                        }
                        break;
                    }
                    case WM_DESTROY: {
                        if (pState->hIcon) {
                            DestroyIcon(pState->hIcon);
                            pState->hIcon = nullptr;
                        }
                        DeleteObject(pState->hbrBg);
                        DeleteObject(pState->hbrEdit);
                        DeleteObject(pState->hFontMain);
                        DeleteObject(pState->hFontBold);
                        return 0;
                    }
                    case WM_CLOSE: {
                        DestroyWindow(hWnd);
                        return 0;
                    }
                }
                return DefWindowProcW(hWnd, msg, wParam, lParam);
            };
            wc.hInstance = GetModuleHandle(nullptr);
            wc.lpszClassName = L"PerdangaPssInfoDialog";
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = nullptr;
            RegisterClassExW(&wc);
            s_classRegistered = true;
        }

        int dlgW = 460;
        int dlgH = 318;

        RECT parentRect = { 0, 0, 0, 0 };
        if (hParent) GetWindowRect(hParent, &parentRect);
        int dlgX = parentRect.left + (parentRect.right - parentRect.left - dlgW) / 2;
        int dlgY = parentRect.top + (parentRect.bottom - parentRect.top - dlgH) / 2;

        const wchar_t* title = Config::IsRussian() ? L"PSS - \x0447\x0442\x043E \x044D\x0442\x043E?" : L"PSS - What is it?";
        HWND hDlg = CreateWindowExW(
            WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
            L"PerdangaPssInfoDialog", title,
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
            dlgX, dlgY, dlgW, dlgH,
            hParent, nullptr, GetModuleHandle(nullptr), &state
        );

        BOOL bDark = isDark;
        DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &bDark, sizeof(bDark));
        DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(hDlg, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        COLORREF bdr = state.clrBorder;
        DwmSetWindowAttribute(hDlg, DWMWA_BORDER_COLOR, &bdr, sizeof(bdr));

        MSG msg;
        while (IsWindow(hDlg)) {
            if (!GetMessageW(&msg, nullptr, 0, 0)) {
                PostQuitMessage((int)msg.wParam);
                break;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                DestroyWindow(hDlg);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        g_isModalDialogOpen = false;
        if (hParent) SetForegroundWindow(hParent);
    }
};