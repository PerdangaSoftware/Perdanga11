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
#include <cassert>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "Config.hpp"
#include "MenuInteraction.hpp"
#include "MenuState.hpp"

static std::wstring MakeTempIniPath() {
    wchar_t tmpDir[MAX_PATH] = { 0 };
    DWORD n = GetTempPathW(MAX_PATH, tmpDir);
    assert(n > 0 && n < MAX_PATH);
    return std::wstring(tmpDir) + L"perdanga11_self_check_" + std::to_wstring(GetCurrentProcessId()) + L".ini";
}

int main() {
    ScopedComInit com;

    // 1. Concurrent FastChar initialization & Cyrillic/ASCII lowercasing
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i) {
        workers.emplace_back([]() {
            assert(Config::ToLower(L"Perdanga11") == L"perdanga11");
            assert(Config::ToLower(L"\x041F\x0420\x0418\x0412\x0415\x0422") == L"\x043F\x0440\x0438\x0432\x0435\x0442");
        });
    }
    for (auto& t : workers) t.join();

    // 2. Safe ExpandEnvPath (including > MAX_PATH expansion)
    std::wstring expandedWin = Config::ExpandEnvPath(L"%SystemRoot%\\System32");
    assert(expandedWin.find(L'%') == std::wstring::npos);
    assert(Config::DoesFolderExist(expandedWin));

    std::wstring longVal(320, L'a');
    SetEnvironmentVariableW(L"PERDANGA_TEST_LONG", longVal.c_str());
    std::wstring expandedLong = Config::ExpandEnvPath(L"%PERDANGA_TEST_LONG%");
    assert(expandedLong == longVal);
    SetEnvironmentVariableW(L"PERDANGA_TEST_LONG", nullptr);

    // 3. Custom tab INI round-trip, ghost-tile prevention, and legacy migration
    std::wstring testIni = MakeTempIniPath();
    DeleteFileW(testIni.c_str());
    Config::g_cachedConfigPath = testIni;

    Config::LoadTabs();
    size_t baseCount = Config::g_tabs.size();
    assert(baseCount >= 2);

    // Name tab "cmd" to verify metadata key Name=cmd does not turn into a ghost tile
    Config::AddTab(L"cmd");
    assert(Config::g_tabs.size() == baseCount + 1);
    TabDefinition& customTab = Config::g_tabs.back();
    assert(customTab.section.rfind(L"TabItems_", 0) == 0);

    std::wstring notepadExe = Config::ResolveAppPath(L"notepad.exe");
    Config::SaveTabItem(customTab, L"MyNotepad", notepadExe);
    customTab.items = Config::LoadTabItems(customTab);
    assert(customTab.items.size() == 1);
    assert(customTab.items[0].name == L"MyNotepad");

    // Reordering must NOT wipe [Tab_<id>] metadata
    Config::SaveAllTabItemsOrder(customTab, customTab.items);
    Config::LoadTabs();
    assert(Config::g_tabs.size() == baseCount + 1);
    assert(Config::g_tabs.back().name == L"cmd");
    assert(Config::g_tabs.back().items.size() == 1);
    assert(Config::g_tabs.back().items[0].name == L"MyNotepad");

    // Legacy tab where Section == Tab_<id> must migrate without losing Name or items
    WritePrivateProfileStringW(L"Settings", L"Tabs", L"pinned,folders,legacy1", testIni.c_str());
    WritePrivateProfileStringW(L"Tab_legacy1", L"Name", L"notepad", testIni.c_str());
    WritePrivateProfileStringW(L"Tab_legacy1", L"Section", L"Tab_legacy1", testIni.c_str());
    WritePrivateProfileStringW(L"Tab_legacy1", L"IsFolder", L"0", testIni.c_str());
    WritePrivateProfileStringW(L"Tab_legacy1", L"Visible", L"1", testIni.c_str());
    WritePrivateProfileStringW(L"Tab_legacy1", L"RealApp", notepadExe.c_str(), testIni.c_str());

    Config::LoadTabs();
    assert(Config::g_tabs.size() == 3);
    assert(Config::g_tabs[2].id == L"legacy1");
    assert(Config::g_tabs[2].name == L"notepad");
    assert(Config::g_tabs[2].section == L"TabItems_legacy1");
    assert(Config::g_tabs[2].items.size() == 1);
    assert(Config::g_tabs[2].items[0].name == L"RealApp");

    WritePrivateProfileStringW(L"Settings", L"Tabs", L",,,", testIni.c_str());
    Config::LoadTabs();
    assert(Config::g_tabs.size() == 2);
    assert(Config::GetActiveTab().id == L"pinned");

    RECT smallWork = { 0, 0, 1280, 680 };
    POINT pSmall = MenuState::ClampMenuPosition(smallWork, 270, 680 - 720 - 12, 740, 720, 12);
    assert(pSmall.y == 0);
    assert(pSmall.x == 270);

    RECT normalWork = { 0, 0, 1920, 1032 };
    POINT pNormal = MenuState::ClampMenuPosition(normalWork, 590, 1032 - 720 - 12, 740, 720, 12);
    assert(pNormal.x == 590 && pNormal.y == 300);

    HICON ic1 = IconCache::GetCachedFileIcon(notepadExe);
    HICON ic2 = IconCache::GetCachedFileIcon(notepadExe);
    assert(ic1 != nullptr && ic1 == ic2);

    // 4. Footer_pss user edits are preserved across LoadFooterButtons()
    WritePrivateProfileStringW(L"Footer_pss", L"Admin", L"0", testIni.c_str());
    WritePrivateProfileStringW(L"Footer_pss", L"Command", L"cmd.exe", testIni.c_str());
    Config::LoadFooterButtons();
    bool foundPss = false;
    for (const auto& btn : Config::g_footerButtons) {
        if (btn.id == L"pss") {
            foundPss = true;
            assert(!btn.isAdmin);
            assert(btn.command == L"cmd.exe");
        }
    }
    assert(foundPss);

    // 5. Remote admin script confirmation check
    assert(MenuInteraction::RequiresRemoteAdminConfirmation(Config::GetDefaultPssCommand(), true));
    assert(!MenuInteraction::RequiresRemoteAdminConfirmation(Config::GetDefaultPssCommand(), false));
    assert(!MenuInteraction::RequiresRemoteAdminConfirmation(L"cmd.exe /k dir", true));

    // 6. Directory skip filter, real directory scan & search layout conversion
    assert(AppIndexer::ShouldSkipDirectory(L"System Volume Information"));
    assert(AppIndexer::ShouldSkipDirectory(L"WinSxS"));
    assert(!AppIndexer::ShouldSkipDirectory(L"ProgramData"));
    assert(!AppIndexer::ShouldSkipDirectory(L"Windows"));
    assert(!AppIndexer::ShouldSkipDirectory(L"Projects"));

    std::vector<std::wstring> dirPool;
    std::vector<CompactFileItem> scanned;
    AppIndexer::g_stopIndexing.store(false);
    AppIndexer::ScanDirectoryFast(L"assets", 4, 0, dirPool, scanned);
    assert(!dirPool.empty() && !scanned.empty());
    bool foundPng = false;
    for (const auto& item : scanned) {
        if (AppIndexer::CalculateCompactScoreFast(item, L"png", L"png", { L"png" }, { L"" }) > 0) {
            foundPng = true;
            break;
        }
    }
    assert(foundPng);

    CompactFileItem cf;
    cf.name = L"ChromeSetup.exe";
    std::wstring q = L"\x0441\x0440\x043A\x0449\x044C\x0443"; // "сркщьу" -> "chrome"
    std::wstring conv = AppIndexer::ConvertKeyboardLayout(q);
    assert(conv == L"chrome");
    assert(AppIndexer::CalculateCompactScoreFast(cf, q, conv, { q }, { conv }) >= 90);

    DeleteFileW(testIni.c_str());
    IconCache::Clear();
    puts("All self-checks passed.");
    return 0;
}
