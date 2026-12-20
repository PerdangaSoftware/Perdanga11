#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cwctype>
#include <string>
#include <vector>
#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include <thread>
#include <mutex>
#include <atomic>
#include <memory>

#define WM_APP_INDEX_READY      (WM_USER + 4)
#define WM_APP_SEARCH_COMPLETE  (WM_USER + 5)

enum class AppLanguage {
    Auto = 0,
    Russian = 1,
    English = 2
};

struct AppItem {
    std::wstring name;
    std::wstring target;
    std::wstring arguments;
    std::wstring lowerName;
    std::wstring lowerExt;
    std::wstring lowerTarget;
    bool isDirectory = false;
    HICON hIcon = nullptr;
    int searchScore = 0;
    std::wstring displayPath;
    std::wstring sizeStr;
    std::wstring dateStr;
};

struct TabDefinition {
    std::wstring id;
    std::wstring name;
    std::wstring section;
    bool isFolder = false;
    bool visible = true;
    std::vector<AppItem> items;
    RECT rect = { 0, 0, 0, 0 };
    bool hovered = false;
};

struct CompactFileItem {
    uint32_t dirId = 0;
    std::wstring name;
    uint64_t fileSize = 0;
    FILETIME lastWriteTime = { 0, 0 };
    bool isDirectory = false;
};

struct SearchResultEntry {
    uint8_t source = 0;
    uint32_t sourceIndex = 0;
    int16_t score = 0;
    bool isDirectory = false;
};

struct SearchPayload {
    std::vector<AppItem> searchApps;
    std::vector<SearchResultEntry> results;
};

struct ScopedComInit {
    bool initialized = false;
    explicit ScopedComInit(DWORD coInit = COINIT_APARTMENTTHREADED) {
        HRESULT hr = CoInitializeEx(nullptr, coInit);
        initialized = (hr == S_OK || hr == S_FALSE);
    }
    ~ScopedComInit() {
        if (initialized) CoUninitialize();
    }
};

struct IndexSnapshot {
    std::vector<AppItem> installedApps;
    std::vector<AppItem> frequentFolders;
    std::vector<std::wstring> dirPool;
    std::vector<CompactFileItem> userFiles;
};

class FastChar {
public:
    static inline wchar_t s_lowerTable[65536];
    static inline std::atomic<bool> s_initialized{ false };
    static inline std::once_flag s_initFlag;

    static void EnsureInit() {
        if (s_initialized.load(std::memory_order_acquire)) return;
        std::call_once(s_initFlag, []() {
            for (DWORD i = 0; i < 65536; ++i) {
                wchar_t c = (wchar_t)i;
                CharLowerBuffW(&c, 1);
                s_lowerTable[i] = c;
            }
            s_initialized.store(true, std::memory_order_release);
        });
    }

    static inline wchar_t ToLower(wchar_t c) {
        if (!s_initialized.load(std::memory_order_acquire)) EnsureInit();
        return s_lowerTable[(uint16_t)c];
    }
};

class Config {
public:
    struct FooterButton {
        std::wstring id;
        std::wstring label;
        std::wstring glyph;
        std::wstring command;
        bool isAdmin = false;
        bool visible = true;
        bool accent = false;
        bool builtin = false;
    };

    static const inline size_t MAX_TABS = 128;

    static inline std::shared_ptr<const IndexSnapshot> g_indexSnapshot;
    static inline std::vector<TabDefinition> g_tabs;
    static inline std::vector<FooterButton> g_footerButtons;
    static inline int g_activeTabIndex = 0;
    static inline std::mutex g_indexMutex;
    static inline bool g_isIndexingComplete = false;
    static inline AppLanguage g_configuredLanguage = AppLanguage::Auto;
    static inline bool g_cachedDarkMode = true;

    static void UpdateThemeCache() {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD val = 0;
            DWORD sz = sizeof(val);
            if (RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (LPBYTE)&val, &sz) == ERROR_SUCCESS) {
                g_cachedDarkMode = (val == 0);
                RegCloseKey(hKey);
                return;
            }
            RegCloseKey(hKey);
        }
        g_cachedDarkMode = true;
    }

    static bool IsDarkMode() {
        return g_cachedDarkMode;
    }

    static void FormatFileSize(uint64_t bytes, wchar_t* outBuf, size_t bufSize) {
        if (bytes < 1024) {
            swprintf_s(outBuf, bufSize, Config::IsRussian() ? L"%llu \x0411" : L"%llu B", bytes);
        } else if (bytes < 1024 * 1024) {
            uint64_t kb = (bytes + 1023) / 1024;
            swprintf_s(outBuf, bufSize, Config::IsRussian() ? L"%llu \x041A\x0411" : L"%llu KB", kb);
        } else if (bytes < 1024ULL * 1024 * 1024) {
            double mb = (double)bytes / (1024.0 * 1024.0);
            swprintf_s(outBuf, bufSize, Config::IsRussian() ? L"%.1f \x041C\x0411" : L"%.1f MB", mb);
        } else {
            double gb = (double)bytes / (1024.0 * 1024.0 * 1024.0);
            swprintf_s(outBuf, bufSize, Config::IsRussian() ? L"%.2f \x0413\x0411" : L"%.2f GB", gb);
        }
    }

    static void FormatFileTime(const FILETIME& ft, wchar_t* outBuf, size_t bufSize, bool withTime = false) {
        if (ft.dwLowDateTime == 0 && ft.dwHighDateTime == 0) {
            outBuf[0] = L'\0';
            return;
        }
        FILETIME localFt;
        if (FileTimeToLocalFileTime(&ft, &localFt)) {
            SYSTEMTIME st;
            if (FileTimeToSystemTime(&localFt, &st)) {
                if (withTime) {
                    swprintf_s(outBuf, bufSize, L"%02d.%02d.%04d %02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
                } else {
                    swprintf_s(outBuf, bufSize, L"%02d.%02d.%04d", st.wDay, st.wMonth, st.wYear);
                }
                return;
            }
        }
        outBuf[0] = L'\0';
    }

    static std::wstring FormatNumberWithSpaces(size_t val) {
        std::wstring s = std::to_wstring(val);
        int n = (int)s.length() - 3;
        while (n > 0) {
            s.insert(n, L" ");
            n -= 3;
        }
        return s;
    }

    static void EnsureConfigUnicode() {
        std::wstring iniPath = GetConfigPath();
        DWORD attr = GetFileAttributesW(iniPath.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) {
            HANDLE hFile = CreateFileW(iniPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hFile != INVALID_HANDLE_VALUE) {
                unsigned char bom[2] = { 0xFF, 0xFE };
                DWORD written = 0;
                WriteFile(hFile, bom, sizeof(bom), &written, nullptr);
                CloseHandle(hFile);
            }
        }
    }

    static AppLanguage GetSystemLanguage() {
        LANGID uiLang = GetUserDefaultUILanguage();
        WORD primaryUi = PRIMARYLANGID(uiLang);
        if (primaryUi == LANG_RUSSIAN || primaryUi == LANG_UKRAINIAN || primaryUi == LANG_BELARUSIAN) {
            return AppLanguage::Russian;
        }

        LANGID sysLang = GetSystemDefaultUILanguage();
        WORD primarySys = PRIMARYLANGID(sysLang);
        if (primarySys == LANG_RUSSIAN || primarySys == LANG_UKRAINIAN || primarySys == LANG_BELARUSIAN) {
            return AppLanguage::Russian;
        }

        wchar_t localeName[LOCALE_NAME_MAX_LENGTH] = { 0 };
        if (GetUserDefaultLocaleName(localeName, LOCALE_NAME_MAX_LENGTH)) {
            if (_wcsnicmp(localeName, L"ru", 2) == 0 ||
                _wcsnicmp(localeName, L"uk", 2) == 0 ||
                _wcsnicmp(localeName, L"be", 2) == 0) {
                return AppLanguage::Russian;
            }
        }

        LCID lcid = GetUserDefaultLCID();
        if (PRIMARYLANGID(lcid) == LANG_RUSSIAN) {
            return AppLanguage::Russian;
        }

        return AppLanguage::English;
    }

    static bool IsRussian() {
        if (g_configuredLanguage == AppLanguage::Russian) return true;
        if (g_configuredLanguage == AppLanguage::English) return false;
        return (GetSystemLanguage() == AppLanguage::Russian);
    }

    static void SetLanguage(AppLanguage lang) {
        g_configuredLanguage = lang;
        std::wstring iniPath = GetConfigPath();
        const wchar_t* val = (lang == AppLanguage::Russian) ? L"ru" : ((lang == AppLanguage::English) ? L"en" : L"auto");
        WritePrivateProfileStringW(L"Settings", L"Language", val, iniPath.c_str());
    }

    static std::wstring GetTabDisplayName(const TabDefinition& tab) {
        if (tab.id == L"pinned" || _wcsicmp(tab.name.c_str(), L"pinned") == 0 || _wcsicmp(tab.name.c_str(), L"\x0417\x0430\x043A\x0440\x0435\x043F\x043B\x0435\x043D\x043E") == 0) {
            return IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x043B\x0435\x043D\x043E" : L"Pinned";
        }
        if (tab.id == L"folders" || _wcsicmp(tab.name.c_str(), L"folders") == 0 || _wcsicmp(tab.name.c_str(), L"\x041F\x0430\x043F\x043A\x0438") == 0) {
            return IsRussian() ? L"\x041F\x0430\x043F\x043A\x0438" : L"Folders";
        }
        return tab.name;
    }

    static bool CanAddTab() {
        return g_tabs.size() < MAX_TABS;
    }

    static bool DoesFolderExist(const std::wstring& path) {
        if (path.empty()) return false;
        DWORD attr = GetFileAttributesW(path.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
    }

    static bool DoesFileExist(const std::wstring& path) {
        if (path.empty()) return false;
        DWORD attr = GetFileAttributesW(path.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
    }

    static std::wstring ToLower(std::wstring str) {
        FastChar::EnsureInit();
        for (auto& c : str) {
            c = FastChar::ToLower(c);
        }
        return str;
    }

    static std::wstring GetExecutablePath() {
        wchar_t buffer[MAX_PATH];
        GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        return std::wstring(buffer);
    }

    static inline std::wstring g_cachedConfigPath;

    static std::wstring ExpandEnvPath(const std::wstring& path) {
        if (path.empty()) return path;
        wchar_t buf[MAX_PATH] = { 0 };
        DWORD len = ExpandEnvironmentStringsW(path.c_str(), buf, MAX_PATH);
        if (len > 0 && len <= MAX_PATH) {
            return std::wstring(buf);
        }
        if (len > MAX_PATH) {
            std::wstring out(len, L'\0');
            DWORD written = ExpandEnvironmentStringsW(path.c_str(), out.data(), len);
            if (written > 0 && written <= len) {
                out.resize(written - 1);
                return out;
            }
        }
        return path;
    }

    static std::wstring GetConfigPath() {
        if (!g_cachedConfigPath.empty()) return g_cachedConfigPath;

        std::wstring exePath = GetExecutablePath();
        size_t pos = exePath.find_last_of(L"\\/");
        std::wstring exeDir = (pos != std::wstring::npos) ? exePath.substr(0, pos + 1) : L"";
        std::wstring localIni = exeDir + L"config.ini";

        if (DoesFileExist(localIni)) {
            std::wstring testTmp = exeDir + L"__perm_test.tmp";
            HANDLE hTest = CreateFileW(testTmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hTest != INVALID_HANDLE_VALUE) {
                CloseHandle(hTest);
                DeleteFileW(testTmp.c_str());
                g_cachedConfigPath = localIni;
                return g_cachedConfigPath;
            }
        }

        PWSTR pAppData = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &pAppData)) && pAppData) {
            std::wstring appDataFolder = std::wstring(pAppData) + L"\\Perdanga11";
            CoTaskMemFree(pAppData);
            CreateDirectoryW(appDataFolder.c_str(), nullptr);
            std::wstring appDataIni = appDataFolder + L"\\config.ini";

            if (!DoesFileExist(appDataIni) && DoesFileExist(localIni)) {
                CopyFileW(localIni.c_str(), appDataIni.c_str(), TRUE);
            }
            g_cachedConfigPath = appDataIni;
            return g_cachedConfigPath;
        }

        g_cachedConfigPath = localIni;
        return g_cachedConfigPath;
    }

    static bool IsAppPinned(const std::wstring& name, const std::vector<AppItem>& pinnedList) {
        std::wstring lower = ToLower(name);
        for (const auto& item : pinnedList) {
            if (_wcsicmp(item.name.c_str(), name.c_str()) == 0 ||
                item.lowerName == lower ||
                (!item.target.empty() && _wcsicmp(item.target.c_str(), name.c_str()) == 0)) {
                return true;
            }
        }
        return false;
    }

    static void SaveApp(const std::wstring& name, const std::wstring& path) {
        EnsureConfigUnicode();
        std::wstring iniPath = GetConfigPath();
        DWORD attr = GetFileAttributesW(path.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            WritePrivateProfileStringW(L"Folders", name.c_str(), path.c_str(), iniPath.c_str());
        } else {
            WritePrivateProfileStringW(L"Apps", name.c_str(), path.c_str(), iniPath.c_str());
        }
    }

    static void DeleteApp(const std::wstring& name) {
        std::wstring iniPath = GetConfigPath();
        WritePrivateProfileStringW(L"Apps", name.c_str(), nullptr, iniPath.c_str());
    }

    static void RegisterShellContextMenu() {
        std::wstring exePath = GetExecutablePath();
        if (exePath.empty() || !DoesFileExist(exePath)) return;

        const wchar_t* parentKeys[] = {
            L"Software\\Classes\\exefile\\shell",
            L"Software\\Classes\\lnkfile\\shell",
            L"Software\\Classes\\*\\shell",
            L"Software\\Classes\\Directory\\shell",
            L"Software\\Classes\\Folder\\shell"
        };

        for (const wchar_t* parent : parentKeys) {
            HKEY hParent = nullptr;
            if (RegOpenKeyExW(HKEY_CURRENT_USER, parent, 0, KEY_READ | KEY_WRITE, &hParent) == ERROR_SUCCESS) {
                wchar_t subKeyName[256];
                DWORD index = 0;
                DWORD nameLen = 256;
                std::vector<std::wstring> toDelete;

                while (RegEnumKeyExW(hParent, index++, subKeyName, &nameLen, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
                    std::wstring lower = ToLower(subKeyName);
                    if (lower.rfind(L"perdanga11", 0) == 0 || lower == L"pintoperdanga11") {
                        toDelete.push_back(subKeyName);
                    }
                    nameLen = 256;
                }

                for (const auto& k : toDelete) {
                    RegDeleteTreeW(hParent, k.c_str());
                }
                RegCloseKey(hParent);
            }
        }

        std::wstring cmdStr = L"\"" + exePath + L"\" --pin \"%1\"";
        std::wstring iconStr = L"\"" + exePath + L"\",0";
        const wchar_t* menuText = IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x0432 Perdanga11" : L"Pin to Perdanga11";

        const wchar_t* registerKeys[] = {
            L"Software\\Classes\\*\\shell\\Perdanga11.Pin",
            L"Software\\Classes\\exefile\\shell\\Perdanga11.Pin",
            L"Software\\Classes\\lnkfile\\shell\\Perdanga11.Pin",
            L"Software\\Classes\\Directory\\shell\\Perdanga11.Pin",
            L"Software\\Classes\\Folder\\shell\\Perdanga11.Pin"
        };

        for (const wchar_t* subKey : registerKeys) {
            HKEY hKey = nullptr;
            if (RegCreateKeyExW(HKEY_CURRENT_USER, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
                RegSetValueExW(hKey, nullptr, 0, REG_SZ, (const BYTE*)menuText, (DWORD)((wcslen(menuText) + 1) * sizeof(wchar_t)));
                RegSetValueExW(hKey, L"MUIVerb", 0, REG_SZ, (const BYTE*)menuText, (DWORD)((wcslen(menuText) + 1) * sizeof(wchar_t)));
                RegSetValueExW(hKey, L"Icon", 0, REG_SZ, (const BYTE*)iconStr.c_str(), (DWORD)((iconStr.length() + 1) * sizeof(wchar_t)));

                const wchar_t* emptyVal = L"";
                RegSetValueExW(hKey, L"NeverDefault", 0, REG_SZ, (const BYTE*)emptyVal, sizeof(wchar_t));
                DWORD zeroVal = 0;
                DWORD oneVal = 1;
                DWORD browserFlags = 0x00000008;
                RegSetValueExW(hKey, L"LaunchTarget", 0, REG_DWORD, (const BYTE*)&zeroVal, sizeof(DWORD));
                RegSetValueExW(hKey, L"ZoneCheck", 0, REG_DWORD, (const BYTE*)&zeroVal, sizeof(DWORD));
                RegSetValueExW(hKey, L"NoZoneCheck", 0, REG_DWORD, (const BYTE*)&oneVal, sizeof(DWORD));
                RegSetValueExW(hKey, L"BrowserFlags", 0, REG_DWORD, (const BYTE*)&browserFlags, sizeof(DWORD));

                HKEY hCmd = nullptr;
                if (RegCreateKeyExW(hKey, L"command", 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hCmd, nullptr) == ERROR_SUCCESS) {
                    RegSetValueExW(hCmd, nullptr, 0, REG_SZ, (const BYTE*)cmdStr.c_str(), (DWORD)((cmdStr.length() + 1) * sizeof(wchar_t)));
                    RegCloseKey(hCmd);
                }
                RegCloseKey(hKey);
            }
        }

        PWSTR pSendTo = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SendTo, 0, nullptr, &pSendTo)) && pSendTo) {
            std::wstring sendToLnk = std::wstring(pSendTo) + L"\\" + (IsRussian() ? L"\x0417\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x0432 Perdanga11.lnk" : L"Pin to Perdanga11.lnk");
            CoTaskMemFree(pSendTo);

            IShellLinkW* psl = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&psl))) {
                psl->SetPath(exePath.c_str());
                psl->SetArguments(L"--pin");
                psl->SetIconLocation(exePath.c_str(), 0);
                IPersistFile* ppf = nullptr;
                if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, (void**)&ppf))) {
                    ppf->Save(sendToLnk.c_str(), TRUE);
                    ppf->Release();
                }
                psl->Release();
            }
        }
    }

    static std::wstring GetStartupShortcutPath() {
        PWSTR pStartup = nullptr;
        std::wstring path;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Startup, 0, nullptr, &pStartup)) && pStartup) {
            path = std::wstring(pStartup) + L"\\Perdanga11.lnk";
            CoTaskMemFree(pStartup);
        }
        return path;
    }

    static bool IsAutostartEnabled() {
        HKEY hRunKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hRunKey) == ERROR_SUCCESS) {
            DWORD type = 0;
            LONG res = RegQueryValueExW(hRunKey, L"Perdanga11", nullptr, &type, nullptr, nullptr);
            RegCloseKey(hRunKey);
            if (res == ERROR_SUCCESS) return true;
        }

        std::wstring path = GetStartupShortcutPath();
        if (!path.empty() && DoesFileExist(path)) return true;

        return false;
    }

    static void SetAutostart(bool enable) {
        std::wstring exePath = GetExecutablePath();
        std::wstring shortcutPath = GetStartupShortcutPath();

        HKEY hRunKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hRunKey, nullptr) == ERROR_SUCCESS) {
            if (enable && !exePath.empty()) {
                std::wstring cmd = L"\"" + exePath + L"\" --autostart";
                RegSetValueExW(hRunKey, L"Perdanga11", 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)((cmd.length() + 1) * sizeof(wchar_t)));
            } else {
                RegDeleteValueW(hRunKey, L"Perdanga11");
            }
            RegCloseKey(hRunKey);
        }

        HKEY hKeySerialize = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Serialize", 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKeySerialize, nullptr) == ERROR_SUCCESS) {
            if (enable) {
                DWORD zero = 0;
                RegSetValueExW(hKeySerialize, L"StartupDelayInMSec", 0, REG_DWORD, (const BYTE*)&zero, sizeof(DWORD));
            }
            RegCloseKey(hKeySerialize);
        }

        if (enable) {
            if (!shortcutPath.empty() && !exePath.empty()) {
                IShellLinkW* psl = nullptr;
                if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&psl))) {
                    psl->SetPath(exePath.c_str());
                    psl->SetArguments(L"--autostart");
                    std::wstring workDir = exePath.substr(0, exePath.find_last_of(L"\\/"));
                    psl->SetWorkingDirectory(workDir.c_str());
                    psl->SetIconLocation(exePath.c_str(), 0);

                    IPersistFile* ppf = nullptr;
                    if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, (void**)&ppf))) {
                        ppf->Save(shortcutPath.c_str(), TRUE);
                        ppf->Release();
                    }
                    psl->Release();
                }
            }
        } else {
            if (!shortcutPath.empty()) {
                DeleteFileW(shortcutPath.c_str());
            }
        }
    }

    static std::wstring ResolveAppPath(const std::wstring& target) {
        if (target.empty()) return target;

        std::wstring expanded = ExpandEnvPath(target);
        if (GetFileAttributesW(expanded.c_str()) != INVALID_FILE_ATTRIBUTES) return expanded;

        if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) return target;

        wchar_t sysDir[MAX_PATH];
        GetSystemDirectoryW(sysDir, MAX_PATH);
        std::wstring check = std::wstring(sysDir) + L"\\" + target;
        if (GetFileAttributesW(check.c_str()) != INVALID_FILE_ATTRIBUTES) return check;

        wchar_t winDir[MAX_PATH];
        GetWindowsDirectoryW(winDir, MAX_PATH);
        check = std::wstring(winDir) + L"\\" + target;
        if (GetFileAttributesW(check.c_str()) != INVALID_FILE_ATTRIBUTES) return check;

        wchar_t resolved[MAX_PATH];
        if (SearchPathW(nullptr, target.c_str(), L".exe", MAX_PATH, resolved, nullptr)) {
            return resolved;
        }
        return target;
    }

    static void SaveTabItem(const TabDefinition& tab, const std::wstring& name, const std::wstring& path) {
        EnsureConfigUnicode();
        std::wstring iniPath = GetConfigPath();
        WritePrivateProfileStringW(tab.section.c_str(), name.c_str(), path.c_str(), iniPath.c_str());
    }

    static void DeleteTabItem(const TabDefinition& tab, const std::wstring& name) {
        std::wstring iniPath = GetConfigPath();
        WritePrivateProfileStringW(tab.section.c_str(), name.c_str(), nullptr, iniPath.c_str());
    }

    static void SaveAllTabItemsOrder(const TabDefinition& tab, const std::vector<AppItem>& items) {
        EnsureConfigUnicode();
        std::wstring iniPath = GetConfigPath();
        WritePrivateProfileStringW(tab.section.c_str(), nullptr, nullptr, iniPath.c_str());
        for (const auto& item : items) {
            WritePrivateProfileStringW(tab.section.c_str(), item.name.c_str(), item.target.c_str(), iniPath.c_str());
        }
    }

    static std::vector<AppItem> LoadTabItems(const TabDefinition& tab);

    static void CleanOrphanedTabSections() {
        std::wstring iniPath = GetConfigPath();
        wchar_t sectionNames[16384] = { 0 };
        DWORD len = GetPrivateProfileSectionNamesW(sectionNames, 16384, iniPath.c_str());
        if (len == 0) return;

        std::unordered_set<std::wstring> validSections;
        validSections.insert(L"settings");
        validSections.insert(L"apps");
        validSections.insert(L"folders");

        for (const auto& tab : g_tabs) {
            validSections.insert(ToLower(L"tab_" + tab.id));
            validSections.insert(ToLower(tab.section));
        }

        wchar_t* ptr = sectionNames;
        while (*ptr != L'\0') {
            std::wstring sec = ptr;
            std::wstring lowerSec = ToLower(sec);

            if (lowerSec.rfind(L"tab_", 0) == 0 || lowerSec.rfind(L"tabitems_", 0) == 0) {
                if (validSections.count(lowerSec) == 0) {
                    WritePrivateProfileStringW(sec.c_str(), nullptr, nullptr, iniPath.c_str());
                }
            }
            ptr += wcslen(ptr) + 1;
        }
    }

    static void LoadTabs() {
        EnsureConfigUnicode();
        UpdateThemeCache();
        std::wstring iniPath = GetConfigPath();

        wchar_t langBuf[32] = { 0 };
        GetPrivateProfileStringW(L"Settings", L"Language", L"auto", langBuf, 32, iniPath.c_str());
        if (_wcsicmp(langBuf, L"ru") == 0) g_configuredLanguage = AppLanguage::Russian;
        else if (_wcsicmp(langBuf, L"en") == 0) g_configuredLanguage = AppLanguage::English;
        else g_configuredLanguage = AppLanguage::Auto;

        LoadFooterButtons();

        wchar_t tabsList[2048] = { 0 };
        GetPrivateProfileStringW(L"Settings", L"Tabs", L"", tabsList, 2048, iniPath.c_str());

        g_tabs.clear();

        if (tabsList[0] != L'\0') {
            std::wstring sList = tabsList;
            size_t start = 0;
            while (start < sList.length() && g_tabs.size() < MAX_TABS) {
                size_t comma = sList.find(L',', start);
                std::wstring tabId = (comma == std::wstring::npos) ? sList.substr(start) : sList.substr(start, comma - start);
                if (!tabId.empty()) {
                    TabDefinition tab;
                    tab.id = tabId;
                    std::wstring sec = L"Tab_" + tabId;

                    wchar_t bufName[256];
                    GetPrivateProfileStringW(sec.c_str(), L"Name", tabId.c_str(), bufName, 256, iniPath.c_str());
                    tab.name = bufName;

                    wchar_t bufSec[256];
                    std::wstring defSec = (tabId == L"pinned") ? L"Apps" : ((tabId == L"folders") ? L"Folders" : (L"TabItems_" + tabId));
                    GetPrivateProfileStringW(sec.c_str(), L"Section", defSec.c_str(), bufSec, 256, iniPath.c_str());
                    tab.section = bufSec;

                    tab.isFolder = (GetPrivateProfileIntW(sec.c_str(), L"IsFolder", (tabId == L"folders") ? 1 : 0, iniPath.c_str()) != 0);
                    tab.visible = (GetPrivateProfileIntW(sec.c_str(), L"Visible", 1, iniPath.c_str()) != 0);

                    g_tabs.push_back(tab);
                }
                if (comma == std::wstring::npos) break;
                start = comma + 1;
            }
        }

        if (g_tabs.empty()) {
            TabDefinition tPinned;
            tPinned.id = L"pinned";
            tPinned.name = L"Pinned";
            tPinned.section = L"Apps";
            tPinned.isFolder = false;
            tPinned.visible = true;

            TabDefinition tFolders;
            tFolders.id = L"folders";
            tFolders.name = L"Folders";
            tFolders.section = L"Folders";
            tFolders.isFolder = true;
            tFolders.visible = true;

            g_tabs.push_back(tPinned);
            g_tabs.push_back(tFolders);

            SaveTabs();
        }

        bool anyVisible = false;
        for (const auto& tab : g_tabs) {
            if (tab.visible) { anyVisible = true; break; }
        }
        if (!anyVisible && !g_tabs.empty()) {
            g_tabs[0].visible = true;
            SaveTabs();
        }

        CleanOrphanedTabSections();

        bool migratedTabs = false;
        for (auto& tab : g_tabs) {
            tab.items = LoadTabItems(tab);
            // Migrate legacy custom tabs whose items shared the [Tab_<id>] metadata section.
            std::wstring metaSec = L"Tab_" + tab.id;
            if (_wcsicmp(tab.section.c_str(), metaSec.c_str()) == 0) {
                tab.section = L"TabItems_" + tab.id;
                SaveAllTabItemsOrder(tab, tab.items);
                WritePrivateProfileStringW(metaSec.c_str(), nullptr, nullptr, iniPath.c_str());
                migratedTabs = true;
            }
        }
        if (migratedTabs) {
            SaveTabs();
        }

        if (g_activeTabIndex >= (int)g_tabs.size() || !g_tabs[g_activeTabIndex].visible) {
            g_activeTabIndex = 0;
            for (size_t i = 0; i < g_tabs.size(); ++i) {
                if (g_tabs[i].visible) {
                    g_activeTabIndex = (int)i;
                    break;
                }
            }
        }
    }

    static void SaveTabs() {
        EnsureConfigUnicode();
        std::wstring iniPath = GetConfigPath();
        std::wstring tabIdList;

        for (size_t i = 0; i < g_tabs.size(); ++i) {
            if (i > 0) tabIdList += L",";
            tabIdList += g_tabs[i].id;

            std::wstring sec = L"Tab_" + g_tabs[i].id;
            WritePrivateProfileStringW(sec.c_str(), L"Name", g_tabs[i].name.c_str(), iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Section", g_tabs[i].section.c_str(), iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"IsFolder", g_tabs[i].isFolder ? L"1" : L"0", iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Visible", g_tabs[i].visible ? L"1" : L"0", iniPath.c_str());
        }

        WritePrivateProfileStringW(L"Settings", L"Tabs", tabIdList.c_str(), iniPath.c_str());
    }

    static std::wstring GetFooterBuiltinLabel(const std::wstring& id) {
        if (id == L"pss") return L"PSS";
        if (id == L"downloads") return IsRussian() ? L"\x0417\x0430\x0433\x0440\x0443\x0437\x043A\x0438" : L"Downloads";
        if (id == L"explorer") return IsRussian() ? L"\x041F\x0440\x043E\x0432\x043E\x0434\x043D\x0438\x043A" : L"Explorer";
        if (id == L"settings") return IsRussian() ? L"\x041F\x0430\x0440\x0430\x043C\x0435\x0442\x0440\x044B" : L"Settings";
        if (id == L"power") return IsRussian() ? L"\x041F\x0438\x0442\x0430\x043D\x0438\x0435" : L"Power";
        return id;
    }

    static const wchar_t* GetFooterBuiltinGlyph(const std::wstring& id) {
        if (id == L"pss") return L"";
        if (id == L"downloads") return L"\xE896";
        if (id == L"explorer") return L"\xED25";
        if (id == L"settings") return L"\xE713";
        if (id == L"power") return L"\xE7E8";
        return L"";
    }

    static std::wstring GetDefaultPssCommand() {
        return L"wt.exe powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"irm https://gitlab.com/perdanga/perdanga-software-solutions/raw/main/PSS.ps1 | iex\"";
    }

    static bool IsBuiltinFooterId(const std::wstring& id) {
        return id == L"pss" || id == L"downloads" || id == L"explorer" || id == L"settings" || id == L"power";
    }

    static std::wstring GetFooterButtonLabel(const FooterButton& btn) {
        if (btn.builtin) return GetFooterBuiltinLabel(btn.id);
        return btn.label;
    }

    static std::wstring GetFooterButtonGlyph(const FooterButton& btn) {
        if (btn.builtin) return GetFooterBuiltinGlyph(btn.id);
        return btn.glyph;
    }

    static void ApplyFooterDefaults() {
        g_footerButtons.clear();

        FooterButton pss;
        pss.id = L"pss";
        pss.label = L"PSS";
        pss.command = GetDefaultPssCommand();
        pss.isAdmin = true;
        pss.accent = false;
        pss.builtin = true;
        pss.visible = true;
        g_footerButtons.push_back(pss);

        const wchar_t* builtins[] = { L"downloads", L"explorer", L"settings", L"power" };
        for (const wchar_t* id : builtins) {
            FooterButton btn;
            btn.id = id;
            btn.label = GetFooterBuiltinLabel(id);
            btn.glyph = GetFooterBuiltinGlyph(id);
            btn.builtin = true;
            btn.visible = true;
            g_footerButtons.push_back(btn);
        }

        SaveFooterButtons();
    }

    static void SaveFooterButtons() {
        EnsureConfigUnicode();
        std::wstring iniPath = GetConfigPath();
        std::wstring idList;

        for (size_t i = 0; i < g_footerButtons.size(); ++i) {
            if (i > 0) idList += L",";
            idList += g_footerButtons[i].id;

            std::wstring sec = L"Footer_" + g_footerButtons[i].id;
            WritePrivateProfileStringW(sec.c_str(), L"Label", g_footerButtons[i].label.c_str(), iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Glyph", g_footerButtons[i].glyph.c_str(), iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Command", g_footerButtons[i].command.c_str(), iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Admin", g_footerButtons[i].isAdmin ? L"1" : L"0", iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Visible", g_footerButtons[i].visible ? L"1" : L"0", iniPath.c_str());
            WritePrivateProfileStringW(sec.c_str(), L"Accent", g_footerButtons[i].accent ? L"1" : L"0", iniPath.c_str());
        }

        WritePrivateProfileStringW(L"Settings", L"FooterButtons", idList.c_str(), iniPath.c_str());
    }

    static void LoadFooterButtons() {
        EnsureConfigUnicode();
        std::wstring iniPath = GetConfigPath();

        wchar_t listBuf[2048] = { 0 };
        GetPrivateProfileStringW(L"Settings", L"FooterButtons", L"", listBuf, 2048, iniPath.c_str());

        g_footerButtons.clear();
        if (listBuf[0] == L'\0') {
            ApplyFooterDefaults();
            return;
        }

        std::wstring idList = listBuf;
        size_t start = 0;
        while (start < idList.length() && g_footerButtons.size() < 64) {
            size_t comma = idList.find(L',', start);
            std::wstring id = (comma == std::wstring::npos) ? idList.substr(start) : idList.substr(start, comma - start);
            if (!id.empty()) {
                FooterButton btn;
                btn.id = id;
                btn.builtin = IsBuiltinFooterId(id);
                std::wstring sec = L"Footer_" + id;

                wchar_t buf[2048] = { 0 };
                GetPrivateProfileStringW(sec.c_str(), L"Label", id.c_str(), buf, 2048, iniPath.c_str());
                btn.label = buf;

                wchar_t glyphBuf[16] = { 0 };
                GetPrivateProfileStringW(sec.c_str(), L"Glyph", L"", glyphBuf, 16, iniPath.c_str());
                btn.glyph = glyphBuf;

                wchar_t cmdBuf[2048] = { 0 };
                GetPrivateProfileStringW(sec.c_str(), L"Command", L"", cmdBuf, 2048, iniPath.c_str());
                btn.command = cmdBuf;

                btn.isAdmin = (GetPrivateProfileIntW(sec.c_str(), L"Admin", 0, iniPath.c_str()) != 0);
                btn.visible = (GetPrivateProfileIntW(sec.c_str(), L"Visible", 1, iniPath.c_str()) != 0);
                btn.accent = (GetPrivateProfileIntW(sec.c_str(), L"Accent", 0, iniPath.c_str()) != 0);

                if (btn.builtin) {
                    btn.label = GetFooterBuiltinLabel(id);
                    btn.glyph = GetFooterBuiltinGlyph(id);
                }

                g_footerButtons.push_back(btn);
            }
            if (comma == std::wstring::npos) break;
            start = comma + 1;
        }

        if (g_footerButtons.empty()) {
            ApplyFooterDefaults();
        }
    }

    static void AddFooterButton(const std::wstring& label, const std::wstring& command, bool isAdmin, bool accent) {
        FooterButton btn;
        btn.id = L"custom_" + std::to_wstring(GetTickCount64());
        btn.label = label;
        btn.command = command;
        btn.isAdmin = isAdmin;
        btn.accent = accent;
        btn.visible = true;
        g_footerButtons.push_back(btn);
        SaveFooterButtons();
    }

    static void RemoveFooterButton(size_t index) {
        if (index >= g_footerButtons.size()) return;
        if (g_footerButtons[index].builtin) return;
        g_footerButtons.erase(g_footerButtons.begin() + index);
        SaveFooterButtons();
    }

    static void SetFooterButtonVisible(size_t index, bool visible) {
        if (index >= g_footerButtons.size()) return;
        g_footerButtons[index].visible = visible;
        SaveFooterButtons();
    }

    static TabDefinition& GetActiveTab() {
        if (g_activeTabIndex >= 0 && g_activeTabIndex < (int)g_tabs.size()) {
            return g_tabs[g_activeTabIndex];
        }
        return g_tabs[0];
    }

    static void AddTab(const std::wstring& name) {
        if (!CanAddTab()) return;

        std::wstring safeId = L"tab_" + std::to_wstring(GetTickCount64());
        TabDefinition newTab;
        newTab.id = safeId;
        newTab.name = name;
        newTab.section = L"TabItems_" + safeId;
        newTab.isFolder = false;
        newTab.visible = true;

        std::lock_guard<std::mutex> lock(g_indexMutex);
        g_tabs.push_back(newTab);
        SaveTabs();
        g_activeTabIndex = (int)g_tabs.size() - 1;
    }

    static void RenameTab(int index, const std::wstring& newName) {
        std::lock_guard<std::mutex> lock(g_indexMutex);
        if (index >= 0 && index < (int)g_tabs.size()) {
            g_tabs[index].name = newName;
            SaveTabs();
        }
    }

    static void DeleteTab(int index) {
        std::lock_guard<std::mutex> lock(g_indexMutex);
        if (g_tabs.size() <= 1 || index < 0 || index >= (int)g_tabs.size()) return;
        std::wstring iniPath = GetConfigPath();
        std::wstring tabId = g_tabs[index].id;
        std::wstring tabSection = g_tabs[index].section;

        WritePrivateProfileStringW((L"Tab_" + tabId).c_str(), nullptr, nullptr, iniPath.c_str());

        if (_wcsicmp(tabSection.c_str(), L"Apps") != 0 && _wcsicmp(tabSection.c_str(), L"Folders") != 0) {
            WritePrivateProfileStringW(tabSection.c_str(), nullptr, nullptr, iniPath.c_str());
        }

        g_tabs.erase(g_tabs.begin() + index);
        SaveTabs();
        CleanOrphanedTabSections();
        LoadTabs();
    }

    static void StartAsyncIndexing(HWND notifyWnd);
    static void StopAsyncIndexing();
    static HICON ExtractCleanIcon(const std::wstring& path, bool isDir = false);
    static HICON GetDefaultFolderIcon();
};

#include "AppIndexer.hpp"

inline void Config::StartAsyncIndexing(HWND notifyWnd) {
    AppIndexer::StartAsyncIndexing(notifyWnd);
}

inline void Config::StopAsyncIndexing() {
    AppIndexer::StopAsyncIndexing();
}

inline HICON Config::ExtractCleanIcon(const std::wstring& path, bool isDir) {
    return AppIndexer::ExtractCleanIcon(path, isDir);
}

inline HICON Config::GetDefaultFolderIcon() {
    return AppIndexer::GetDefaultFolderIcon();
}

inline std::vector<AppItem> Config::LoadTabItems(const TabDefinition& tab) {
    std::vector<AppItem> list;
    std::wstring iniPath = GetConfigPath();

    wchar_t buffer[16384];
    DWORD charsRead = GetPrivateProfileSectionW(tab.section.c_str(), buffer, sizeof(buffer) / sizeof(wchar_t), iniPath.c_str());

    if (charsRead == 0 && tab.isFolder && tab.id == L"folders") {
        std::vector<AppItem> defaultFrequent = AppIndexer::ScanFrequentFolders();
        SaveAllTabItemsOrder(tab, defaultFrequent);
        return defaultFrequent;
    }

    bool isLegacySharedSection = (_wcsicmp(tab.section.c_str(), (L"Tab_" + tab.id).c_str()) == 0);
    wchar_t* ptr = buffer;
    while (*ptr != L'\0') {
        std::wstring line(ptr);
        size_t eqPos = line.find(L'=');
        if (eqPos != std::wstring::npos) {
            std::wstring keyName = line.substr(0, eqPos);
            if (isLegacySharedSection &&
                (_wcsicmp(keyName.c_str(), L"Name") == 0 ||
                 _wcsicmp(keyName.c_str(), L"Section") == 0 ||
                 _wcsicmp(keyName.c_str(), L"IsFolder") == 0 ||
                 _wcsicmp(keyName.c_str(), L"Visible") == 0)) {
                ptr += wcslen(ptr) + 1;
                continue;
            }
            AppItem item;
            item.name = keyName;
            item.target = line.substr(eqPos + 1);
            item.lowerName = Config::ToLower(item.name);
            item.lowerTarget = Config::ToLower(item.target);

            size_t dot = item.target.find_last_of(L'.');
            item.lowerExt = (dot != std::wstring::npos) ? Config::ToLower(item.target.substr(dot)) : L"";

            DWORD targetAttr = GetFileAttributesW(item.target.c_str());
            item.isDirectory = (targetAttr != INVALID_FILE_ATTRIBUTES && (targetAttr & FILE_ATTRIBUTE_DIRECTORY));

            if (item.isDirectory) {
                if (DoesFolderExist(item.target)) {
                    item.hIcon = AppIndexer::ExtractCleanIcon(item.target, true);
                    list.push_back(item);
                }
            } else if (item.target.rfind(L"shell:", 0) == 0 || item.target.rfind(L"ms-", 0) == 0) {
                item.hIcon = AppIndexer::ExtractCleanIcon(item.target, false);
                list.push_back(item);
            } else {
                std::wstring resolved = ResolveAppPath(item.target);
                if (GetFileAttributesW(resolved.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    item.hIcon = AppIndexer::ExtractCleanIcon(item.target, false);
                    list.push_back(item);
                }
            }
        }
        ptr += wcslen(ptr) + 1;
    }

    return list;
}