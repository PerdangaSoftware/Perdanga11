#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN

#include <windowsx.h>
#include <commctrl.h>
#include "resource.h"
#include "MenuState.hpp"
#include "Log.hpp"

class MenuWindow : public MenuState {
public:
    static void UpdateThemeAttributes(HWND hwnd) {
        BOOL isDark = Config::IsDarkMode();
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &isDark, sizeof(isDark));

        DWM_WINDOW_CORNER_PREFERENCE cornerPref = DWMWCP_ROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));

        int backdrop = 3;
        DwmSetWindowAttribute(hwnd, 38, &backdrop, sizeof(backdrop));

        COLORREF borderColor = isDark ? RGB(54, 54, 54) : RGB(215, 215, 220);
        DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &borderColor, sizeof(borderColor));
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        switch (uMsg) {
            case WM_CREATE: {
                g_hWnd = hwnd;

                g_hFontSearch = CreateFontW(17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                    DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");
                if (!g_hFontSearch) {
                    Log::Win32Error(L"CreateFontW(search font)");
                }

                MenuRenderer::InitFonts();
                Config::LoadTabs();
                UpdateThemeAttributes(hwnd);

                g_hSearchEdit = CreateWindowExW(
                    0, L"EDIT", L"",
                    WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL,
                    86, 29, MENU_WIDTH - 150, 20,
                    hwnd, (HMENU)ID_SEARCH_BOX, GetModuleHandle(nullptr), nullptr
                );

                if (g_hSearchEdit) {
                    if (g_hFontSearch) SendMessageW(g_hSearchEdit, WM_SETFONT, (WPARAM)g_hFontSearch, TRUE);
                    if (!SetWindowSubclass(g_hSearchEdit, SearchEditSubclass, 0, 0)) { Log::Win32Error(L"SetWindowSubclass(search edit)"); }

                    const wchar_t* cueText = Config::IsRussian()
                        ? L"\x041F\x043E\x0438\x0441\x043A \x043F\x0440\x0438\x043B\x043E\x0436\x0435\x043D\x0438\x0439 \x0438 \x0444\x0430\x0439\x043B\x043E\x0432..."
                        : L"Type here to search...";
                    SendMessageW(g_hSearchEdit, EM_SETCUEBANNER, FALSE, (LPARAM)cueText);
                } else {
                    Log::Win32Error(L"CreateWindowExW(search edit)");
                }

                SetTimer(hwnd, TIMER_UPDATE_RECT, 2500, nullptr);
                SetTimer(hwnd, TIMER_INIT_TASKBAR_POLL, 200, nullptr);
                SetTimer(hwnd, TIMER_NATIVE_START_WATCHDOG, 400, nullptr);
                return 0;
            }

            case WM_DISPLAYCHANGE:
            case WM_SETTINGCHANGE:
            case WM_THEMECHANGED: {
                Config::UpdateThemeCache();
                UpdateThemeAttributes(hwnd);
                Hooks::UpdateStartButtonRect();
                SetTimer(hwnd, TIMER_RECT_DEBOUNCE, 200, nullptr);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }

            case WM_ERASEBKGND:
                return 1;

            case WM_CHAR: {
                if (wParam >= 32 && GetFocus() != g_hSearchEdit) {
                    SetFocus(g_hSearchEdit);
                    SendMessageW(g_hSearchEdit, WM_CHAR, wParam, lParam);
                    return 0;
                }
                break;
            }

            case WM_MOUSEWHEEL: {
                short zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);

                g_showTooltip = false;
                KillTimer(hwnd, TIMER_HOVER_TOOLTIP);

                if (pt.y >= 60 && pt.y <= 104 && pt.x >= 36 && pt.x <= (g_toggleViewRect.left - 8)) {
                    if (g_maxTabScrollX > 0) {
                        g_tabScrollX -= (zDelta > 0 ? 48 : -48);
                        g_tabScrollX = (std::max)(0, (std::min)(g_maxTabScrollX, g_tabScrollX));
                        RecalculateTabLayout();
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }

                if (g_maxScrollY > 0) {
                    if (g_isSearchMode) {
                        g_scrollY += (zDelta > 0 ? -(TABLE_ROW_HEIGHT * 3) : (TABLE_ROW_HEIGHT * 3));
                    } else {
                        if (zDelta > 0) {
                            g_scrollY -= CELL_HEIGHT;
                        } else {
                            g_scrollY += CELL_HEIGHT;
                        }
                    }
                    g_scrollY = (std::max)(0, (std::min)(g_maxScrollY, g_scrollY));
                    InvalidateGridArea();
                }
                return 0;
            }

            case WM_APP_INDEX_READY: {
                ReloadPinnedData();
                return 0;
            }

            case WM_APP_SEARCH_COMPLETE: {
                uint64_t gen = (uint64_t)wParam;
                auto* pPayload = (SearchPayload*)lParam;
                if (pPayload) {
                    if (gen == g_searchGeneration.load()) {
                        g_searchApps = std::move(pPayload->searchApps);
                        g_searchResults = std::move(pPayload->results);
                        if (g_isSearchMode) {
                            int totalRows = (int)g_searchResults.size();
                            g_maxScrollY = (std::max)(0, (totalRows * TABLE_ROW_HEIGHT) - TABLE_VIEWPORT_HEIGHT);
                        } else {
                            int totalRows = ((int)g_displayItems.size() + GRID_COLS - 1) / GRID_COLS;
                            g_maxScrollY = (std::max)(0, (totalRows * CELL_HEIGHT) - VIEWPORT_HEIGHT);
                        }
                        g_scrollY = (std::max)(0, (std::min)(g_maxScrollY, g_scrollY));
                        g_hoveredIndex = -1;
                        g_showTooltip = false;
                        InvalidateGridArea();
                    }
                    delete pPayload;
                }
                return 0;
            }

            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORSTATIC: {
                HDC hdcEdit = (HDC)wParam;
                bool isDark = Config::IsDarkMode();
                SetTextColor(hdcEdit, isDark ? RGB(255, 255, 255) : RGB(20, 20, 20));
                SetBkColor(hdcEdit, isDark ? RGB(34, 34, 34) : RGB(255, 255, 255));
                static HBRUSH hbrDark = nullptr;
                static HBRUSH hbrLight = nullptr;
                static bool brushInitialized = false;
                static bool brushDarkMode = true;
                if (!brushInitialized || brushDarkMode != isDark) {
                    if (hbrDark) { DeleteObject(hbrDark); hbrDark = nullptr; }
                    if (hbrLight) { DeleteObject(hbrLight); hbrLight = nullptr; }
                    hbrDark = CreateSolidBrush(RGB(34, 34, 34));
                    hbrLight = CreateSolidBrush(RGB(255, 255, 255));
                    brushInitialized = true;
                    brushDarkMode = isDark;
                }
                return (LRESULT)(isDark ? hbrDark : hbrLight);
            }

            case WM_TIMER: {
                if (wParam == TIMER_ANIMATION) {
                    StepAnimation();
                } else if (wParam == TIMER_UPDATE_RECT) {
                    Hooks::UpdateStartButtonRect();
                } else if (wParam == TIMER_INIT_TASKBAR_POLL) {
                    Hooks::UpdateStartButtonRect(true);
                    if ((Hooks::g_startButtonRect.right - Hooks::g_startButtonRect.left) > 0) {
                        KillTimer(hwnd, TIMER_INIT_TASKBAR_POLL);
                    }
                } else if (wParam == TIMER_RECT_DEBOUNCE) {
                    KillTimer(hwnd, TIMER_RECT_DEBOUNCE);
                    Hooks::UpdateStartButtonRect();
                } else if (wParam == TIMER_SEARCH_DEBOUNCE) {
                    KillTimer(hwnd, TIMER_SEARCH_DEBOUNCE);
                    ExecuteAsyncSearch();
                } else if (wParam == TIMER_HOVER_TOOLTIP) {
                    KillTimer(hwnd, TIMER_HOVER_TOOLTIP);
                    int maxIdx = g_isSearchMode ? (int)g_searchResults.size() : (int)g_displayItems.size();
                    if (g_hoveredIndex >= 0 && g_hoveredIndex < maxIdx && !g_isDragging && !MenuInteraction::g_isPowerMenuOpen) {
                        g_showTooltip = true;
                        g_tooltipItemIndex = g_hoveredIndex;
                        InvalidateGridArea();
                    }
                } else if (wParam == TIMER_NATIVE_START_WATCHDOG) {
                    Hooks::NativeStartWatchdogTimer(hwnd, uMsg, wParam, 0);
                } else if (wParam == TIMER_LAUNCH_FLASH) {
                    KillTimer(hwnd, TIMER_LAUNCH_FLASH);
                    g_justLaunchedIndex = -1;
                    InvalidateGridArea();
                } else if (wParam == TIMER_RESET_DEACTIVATE) {
                    KillTimer(hwnd, TIMER_RESET_DEACTIVATE);
                    g_suppressCloseOnDeactivate = false;
                }
                return 0;
            }

            case WM_APP_TOGGLE_MENU: {
                Toggle(!g_isVisible);
                return 0;
            }

            case WM_APP_CLOSE_MENU: {
                CloseImmediately();
                return 0;
            }

            case WM_APP_NATIVE_START_OPENED: {
                if (!g_isVisible) {
                    Toggle(true);
                }
                return 0;
            }

            case WM_COMMAND: {
                if (LOWORD(wParam) == ID_SEARCH_BOX) {
                    if (HIWORD(wParam) == EN_CHANGE) {
                        g_scrollY = 0;
                        g_showTooltip = false;
                        KillTimer(hwnd, TIMER_HOVER_TOOLTIP);
                        TriggerSearch();
                    } else if (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS) {
                        RECT rcSearch = { 50, 18, MENU_WIDTH - 50, 56 };
                        InvalidateRect(hwnd, &rcSearch, FALSE);
                    }
                }
                return 0;
            }

            case WM_ACTIVATE: {
                if (LOWORD(wParam) == WA_INACTIVE && !g_isDragging && !MenuInteraction::g_isModalDialogOpen) {
                    if (g_suppressCloseOnDeactivate) {
                        return 0;
                    }
                    if (GetTickCount() - g_openTimestamp > 250) {
                        CloseImmediately();
                    }
                }
                return 0;
            }

            case WM_LBUTTONDOWN: {
                int x = GET_X_LPARAM(lParam);
                int y = GET_Y_LPARAM(lParam);
                POINT pt = { x, y };

                g_showTooltip = false;
                KillTimer(hwnd, TIMER_HOVER_TOOLTIP);

                if (pt.x >= 52 && pt.x <= (MENU_WIDTH - 52) && pt.y >= 20 && pt.y <= 54) {
                    if (GetFocus() != g_hSearchEdit) {
                        SetFocus(g_hSearchEdit);
                    }
                } else {
                    if (GetFocus() == g_hSearchEdit) {
                        SetFocus(hwnd);
                    }
                }

                int scrollStartY = g_isSearchMode ? TABLE_ROW_START_Y : GRID_START_Y;
                int scrollHeight = g_isSearchMode ? TABLE_VIEWPORT_HEIGHT : VIEWPORT_HEIGHT;
                if (g_maxScrollY > 0 && pt.x >= (MENU_WIDTH - 24) && pt.x <= MENU_WIDTH && pt.y >= scrollStartY && pt.y <= (scrollStartY + scrollHeight)) {
                    float thumbY = GetScrollThumbY();
                    float thumbH = GetScrollThumbHeight();
                    if ((float)pt.y < thumbY || (float)pt.y > (thumbY + thumbH)) {
                        float trackAvail = (float)scrollHeight - thumbH;
                        if (trackAvail > 0.0f) {
                            float clickRatio = ((float)pt.y - (float)scrollStartY - thumbH * 0.5f) / trackAvail;
                            int newScrollY = (int)(clickRatio * (float)g_maxScrollY + 0.5f);
                            g_scrollY = (std::max)(0, (std::min)(g_maxScrollY, newScrollY));
                        }
                    }
                    g_isScrollbarDragging = true;
                    g_scrollDragStartY = pt.y;
                    g_scrollDragStartScrollY = g_scrollY;
                    SetCapture(hwnd);
                    InvalidateGridArea();
                    return 0;
                }

                if (MenuInteraction::g_isPowerMenuOpen) {
                    if (PtInRect(&g_powerFlyoutRect, pt)) {
                        int itemH = 38;
                        int idx = (y - (g_powerFlyoutRect.top + 6)) / itemH;
                        if (idx == 0) { MenuInteraction::DoLock(); CloseImmediately(); }
                        else if (idx == 1) { MenuInteraction::DoSleep(); CloseImmediately(); }
                        else if (idx == 2) { MenuInteraction::DoShutdown(); CloseImmediately(); }
                        else if (idx == 3) { MenuInteraction::DoRestart(); CloseImmediately(); }
                        return 0;
                    } else if (!PtInRect(&g_powerButtonRect, pt)) {
                        MenuInteraction::g_isPowerMenuOpen = false;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }

                if (g_currentMode == MODE_TABS) {
                    wchar_t searchContent[64] = { 0 };
                    GetWindowTextW(g_hSearchEdit, searchContent, 64);

                    int relY = y - GRID_START_Y + g_scrollY;
                    if (searchContent[0] == L'\0' && x >= GRID_START_X && x < GRID_START_X + (GRID_COLS * CELL_WIDTH) && relY >= 0 && y < (MENU_HEIGHT - 52)) {
                        int col = (x - GRID_START_X) / CELL_WIDTH;
                        int row = relY / CELL_HEIGHT;
                        int idx = row * GRID_COLS + col;
                        const auto& activeTab = Config::GetActiveTab();
                        if (idx >= 0 && idx < (int)activeTab.items.size()) {
                            g_dragPotentialIndex = idx;
                            g_dragStartPt = { x, y };
                            g_isDragging = false;
                            SetCapture(hwnd);
                        }
                    }
                }
                return 0;
            }

            case WM_MOUSEMOVE: {
                int x = GET_X_LPARAM(lParam);
                int y = GET_Y_LPARAM(lParam);
                POINT pt = { x, y };

                if (g_isScrollbarDragging) {
                    int dy = y - g_scrollDragStartY;
                    float trackAvail = GetScrollTrackHeight() - GetScrollThumbHeight();
                    if (trackAvail > 0.0f) {
                        int deltaScroll = (int)(((float)dy / trackAvail) * (float)g_maxScrollY);
                        int newScroll = g_scrollDragStartScrollY + deltaScroll;
                        newScroll = (std::max)(0, (std::min)(g_maxScrollY, newScroll));
                        if (newScroll != g_scrollY) {
                            g_scrollY = newScroll;
                            InvalidateGridArea();
                        }
                    }
                    return 0;
                }

                if (MenuInteraction::g_isPowerMenuOpen && PtInRect(&g_powerFlyoutRect, pt)) {
                    int itemH = 38;
                    int idx = (y - (g_powerFlyoutRect.top + 6)) / itemH;
                    if (idx >= 0 && idx < 4 && idx != MenuInteraction::g_powerMenuHoverIndex) {
                        MenuInteraction::g_powerMenuHoverIndex = idx;
                        InvalidateRect(hwnd, &g_powerFlyoutRect, FALSE);
                    }
                    return 0;
                } else if (MenuInteraction::g_powerMenuHoverIndex != -1) {
                    MenuInteraction::g_powerMenuHoverIndex = -1;
                    InvalidateRect(hwnd, &g_powerFlyoutRect, FALSE);
                }

                if (g_dragPotentialIndex != -1) {
                    int dx = abs(x - g_dragStartPt.x);
                    int dy = abs(y - g_dragStartPt.y);

                    if (!g_isDragging && (dx > 5 || dy > 5)) {
                        g_isDragging = true;
                        g_dragItemIndex = g_dragPotentialIndex;
                        g_showTooltip = false;
                        KillTimer(hwnd, TIMER_HOVER_TOOLTIP);
                    }

                    if (g_isDragging) {
                        g_dragCurrentPt = pt;
                        int relY = y - GRID_START_Y + g_scrollY;
                        int col = (std::max)(0, (std::min)(GRID_COLS - 1, (x - GRID_START_X) / CELL_WIDTH));
                        int row = (std::max)(0, relY / CELL_HEIGHT);
                        int targetIdx = row * GRID_COLS + col;
                        const auto& activeTab = Config::GetActiveTab();
                        targetIdx = (std::max)(0, (std::min)((int)activeTab.items.size() - 1, targetIdx));

                        if (targetIdx != g_dragTargetIndex) g_dragTargetIndex = targetIdx;
                        InvalidateGridArea();
                        return 0;
                    }
                }

                if (g_hasTabOverflow) {
                    bool lHov = PtInRect(&g_scrollLeftRect, pt);
                    if (lHov != g_scrollLeftHovered) {
                        g_scrollLeftHovered = lHov;
                        InvalidateRect(hwnd, &g_scrollLeftRect, FALSE);
                    }
                    bool rHov = PtInRect(&g_scrollRightRect, pt);
                    if (rHov != g_scrollRightHovered) {
                        g_scrollRightHovered = rHov;
                        InvalidateRect(hwnd, &g_scrollRightRect, FALSE);
                    }
                }

                bool inTabStrip = (pt.x >= g_tabClipLeft && pt.x <= g_tabClipRight && pt.y >= 60 && pt.y <= 104);

                for (auto& tab : Config::g_tabs) {
                    if (!tab.visible) continue;
                    bool hov = inTabStrip && PtInRect(&tab.rect, pt);
                    if (hov != tab.hovered) {
                        tab.hovered = hov;
                        RECT r = tab.rect;
                        InflateRect(&r, 4, 4);
                        InvalidateRect(hwnd, &r, FALSE);
                    }
                }

                bool addHov = inTabStrip && PtInRect(&g_addTabRect, pt);
                if (addHov != g_addTabHovered) { g_addTabHovered = addHov; InvalidateRect(hwnd, &g_addTabRect, FALSE); }

                bool togHov = PtInRect(&g_toggleViewRect, pt);
                if (togHov != g_toggleViewHovered) { g_toggleViewHovered = togHov; InvalidateRect(hwnd, &g_toggleViewRect, FALSE); }

                bool pwrHov = PtInRect(&g_powerButtonRect, pt);
                if (pwrHov != g_powerHovered) { g_powerHovered = pwrHov; InvalidateRect(hwnd, &g_powerButtonRect, FALSE); }

                bool setHov = PtInRect(&g_settingsButtonRect, pt);
                if (setHov != g_settingsHovered) { g_settingsHovered = setHov; InvalidateRect(hwnd, &g_settingsButtonRect, FALSE); }

                bool expHov = PtInRect(&g_explorerButtonRect, pt);
                if (expHov != g_explorerHovered) { g_explorerHovered = expHov; InvalidateRect(hwnd, &g_explorerButtonRect, FALSE); }

                bool dwnHov = PtInRect(&g_downloadsButtonRect, pt);
                if (dwnHov != g_downloadsHovered) { g_downloadsHovered = dwnHov; InvalidateRect(hwnd, &g_downloadsButtonRect, FALSE); }

                int scrollStartY = g_isSearchMode ? TABLE_ROW_START_Y : GRID_START_Y;
                int scrollHeight = g_isSearchMode ? TABLE_VIEWPORT_HEIGHT : VIEWPORT_HEIGHT;
                bool isScrollHov = (g_maxScrollY > 0 && x >= (MENU_WIDTH - 24) && x <= MENU_WIDTH && y >= scrollStartY && y <= (scrollStartY + scrollHeight));
                if (isScrollHov != g_isScrollbarHovered) {
                    g_isScrollbarHovered = isScrollHov;
                    InvalidateGridArea();
                }

                int newHover = isScrollHov ? -1 : GetItemIndexAtPoint(x, y);

                if (newHover != g_hoveredIndex) {
                    g_hoveredIndex = newHover;
                    g_showTooltip = false;
                    KillTimer(hwnd, TIMER_HOVER_TOOLTIP);
                    if (g_hoveredIndex >= 0 && !g_isDragging) {
                        SetTimer(hwnd, TIMER_HOVER_TOOLTIP, 320, nullptr);
                    }
                    InvalidateGridArea();
                }

                TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                return 0;
            }

            case WM_MOUSELEAVE: {
                if (!g_isDragging && !g_isScrollbarDragging) {
                    g_hoveredIndex = -1;
                    g_showTooltip = false;
                    KillTimer(hwnd, TIMER_HOVER_TOOLTIP);
                    for (auto& tab : Config::g_tabs) tab.hovered = false;
                    g_addTabHovered = false;
                    g_scrollLeftHovered = false;
                    g_scrollRightHovered = false;
                    g_toggleViewHovered = false;
                    g_powerHovered = false;
                    g_settingsHovered = false;
                    g_explorerHovered = false;
                    g_downloadsHovered = false;
                    g_isScrollbarHovered = false;
                    InvalidateGridArea();
                }
                return 0;
            }

            case WM_MBUTTONUP: {
                int x = GET_X_LPARAM(lParam);
                int y = GET_Y_LPARAM(lParam);
                int idx = GetItemIndexAtPoint(x, y);

                int maxIdx = g_isSearchMode ? (int)g_searchResults.size() : (int)g_displayItems.size();
                if (idx >= 0 && idx < maxIdx) {
                    AppItem targetApp = g_isSearchMode ? GetSearchRowAppItem(idx) : g_displayItems[idx];
                    MenuInteraction::ExecuteApp(targetApp, false);
                    g_suppressCloseOnDeactivate = true;
                    g_justLaunchedIndex = idx;
                    g_justLaunchedTime = GetTickCount();
                    SetTimer(hwnd, TIMER_LAUNCH_FLASH, 500, nullptr);
                    SetTimer(hwnd, TIMER_RESET_DEACTIVATE, 600, nullptr);
                    SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    SetForegroundWindow(g_hWnd);
                    SetFocus(g_hWnd);
                    InvalidateGridArea();
                }
                return 0;
            }

            case WM_RBUTTONUP: {
                if (g_isDragging) return 0;
                POINT pt;
                GetCursorPos(&pt);
                POINT clientPt = pt;
                ScreenToClient(hwnd, &clientPt);

                g_showTooltip = false;
                KillTimer(hwnd, TIMER_HOVER_TOOLTIP);

                RECT rc;
                GetClientRect(hwnd, &rc);

                if (clientPt.y >= 60 && clientPt.y <= 104 && clientPt.x >= 36 && clientPt.x <= (g_toggleViewRect.left - 8)) {
                    int clickedTab = -1;
                    if (clientPt.x >= g_tabClipLeft && clientPt.x <= g_tabClipRight) {
                        for (size_t i = 0; i < Config::g_tabs.size(); ++i) {
                            if (Config::g_tabs[i].visible && PtInRect(&Config::g_tabs[i].rect, clientPt)) {
                                clickedTab = (int)i;
                                break;
                            }
                        }
                    }

                    int cmd = MenuInteraction::ShowTabHeaderContextMenu(hwnd, pt, clickedTab);
                    if (cmd == ID_SETTINGS_RENAME_CURRENT && clickedTab >= 0) {
                        std::wstring name = Config::g_tabs[clickedTab].name;
                        const wchar_t* title = Config::IsRussian() ? L"\x041F\x0435\x0440\x0435\x0438\x043C\x0435\x043D\x043E\x0432\x0430\x0442\x044C \x0432\x043A\x043B\x0430\x0434\x043A\x0443" : L"Rename Tab";
                        if (MenuInteraction::PromptTabNameDialog(hwnd, title, name)) {
                            Config::RenameTab(clickedTab, name);
                            ReloadPinnedData();
                        }
                    } else if (cmd == ID_SETTINGS_DELETE_CURRENT && clickedTab >= 0) {
                        Config::DeleteTab(clickedTab);
                        ReloadPinnedData();
                    } else if (cmd == ID_SETTINGS_ADD_TAB) {
                        std::wstring newName = Config::IsRussian() ? L"\x041D\x043E\x0432\x0430\x044F \x0432\x043A\x043B\x0430\x0434\x043A\x0430" : L"New Tab";
                        const wchar_t* title = Config::IsRussian() ? L"\x0421\x043E\x0437\x0434\x0430\x0442\x044C \x043D\x043E\x0432\x0443\x044E \x0432\x043A\x043B\x0430\x0434\x043A\x0443" : L"Create New Tab";
                        if (MenuInteraction::PromptTabNameDialog(hwnd, title, newName)) {
                            Config::AddTab(newName);
                            ReloadPinnedData();
                            EnsureTabVisible(Config::g_activeTabIndex);
                        }
                    } else if (cmd == ID_LANG_AUTO) {
                        Config::SetLanguage(AppLanguage::Auto);
                        ReloadPinnedData();
                    } else if (cmd == ID_LANG_EN) {
                        Config::SetLanguage(AppLanguage::English);
                        ReloadPinnedData();
                    } else if (cmd == ID_LANG_RU) {
                        Config::SetLanguage(AppLanguage::Russian);
                        ReloadPinnedData();
                    }
                    return 0;
                }

                if (clientPt.y >= rc.bottom - 52) {
                    if (PtInRect(&g_powerButtonRect, clientPt)) {
                        MenuInteraction::g_isPowerMenuOpen = !MenuInteraction::g_isPowerMenuOpen;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }

                if (clientPt.y < 60) {
                    return 0;
                }

                TabDefinition activeTab;
                {
                    std::lock_guard<std::mutex> lock(Config::g_indexMutex);
                    activeTab = Config::GetActiveTab();
                }

                int maxIdx = g_isSearchMode ? (int)g_searchResults.size() : (int)g_displayItems.size();
                if (g_hoveredIndex >= 0 && g_hoveredIndex < maxIdx) {
                    g_contextItemIndex = g_hoveredIndex;
                    AppItem targetItem = g_isSearchMode ? GetSearchRowAppItem(g_contextItemIndex) : g_displayItems[g_contextItemIndex];

                    int cmd = MenuInteraction::ShowItemContextMenu(hwnd, pt, targetItem, Config::g_activeTabIndex);

                    if (cmd == ID_MENU_PIN_ACTION) {
                        if (Config::IsAppPinned(targetItem.name, activeTab.items)) {
                            Config::DeleteTabItem(activeTab, targetItem.name);
                        } else {
                            std::wstring pinTarget = AppIndexer::ResolveItemRealTargetPath(targetItem);
                            Config::SaveTabItem(activeTab, targetItem.name, pinTarget);
                        }
                        ReloadPinnedData();
                    } else if (cmd >= ID_PIN_TO_TAB_BASE && cmd < ID_PIN_TO_TAB_BASE + 50) {
                        int tabIdx = cmd - ID_PIN_TO_TAB_BASE;
                        TabDefinition targetTab;
                        bool hasTab = false;
                        {
                            std::lock_guard<std::mutex> lock(Config::g_indexMutex);
                            if (tabIdx >= 0 && tabIdx < (int)Config::g_tabs.size()) {
                                targetTab = Config::g_tabs[tabIdx];
                                hasTab = true;
                            }
                        }
                        if (hasTab) {
                            if (Config::IsAppPinned(targetItem.name, targetTab.items)) {
                                Config::DeleteTabItem(targetTab, targetItem.name);
                            } else {
                                std::wstring pinTarget = AppIndexer::ResolveItemRealTargetPath(targetItem);
                                Config::SaveTabItem(targetTab, targetItem.name, pinTarget);
                            }
                            ReloadPinnedData();
                        }
                    } else if (cmd == ID_MENU_RUN_ADMIN) {
                        MenuInteraction::ExecuteApp(targetItem, true);
                        CloseImmediately();
                    } else if (cmd == ID_MENU_OPEN_LOCATION) {
                        MenuInteraction::OpenItemLocation(targetItem);
                        CloseImmediately();
                    } else if (cmd == ID_MENU_COPY_PATH) {
                        std::wstring realPath = AppIndexer::ResolveItemRealTargetPath(targetItem);
                        MenuInteraction::CopyToClipboard(hwnd, realPath);
                        CloseImmediately();
                    }
                } else {
                    int cmd = MenuInteraction::ShowBackgroundContextMenu(hwnd, pt);
                    std::wstring name, path;
                    if (cmd == ID_MENU_PIN_CUSTOM_FILE && MenuInteraction::PromptAddFile(hwnd, name, path)) {
                        Config::SaveTabItem(activeTab, name, path);
                        ReloadPinnedData();
                    } else if (cmd == ID_MENU_PIN_CUSTOM_DIR && MenuInteraction::PromptAddFolder(hwnd, name, path)) {
                        Config::SaveTabItem(activeTab, name, path);
                        ReloadPinnedData();
                    }
                }
                return 0;
            }

            case WM_LBUTTONUP: {
                int x = GET_X_LPARAM(lParam);
                int y = GET_Y_LPARAM(lParam);
                POINT pt = { x, y };

                if (g_isScrollbarDragging) {
                    g_isScrollbarDragging = false;
                    ReleaseCapture();
                    bool isScrollHov = (g_maxScrollY > 0 && pt.x >= (MENU_WIDTH - 24) && pt.x <= MENU_WIDTH && pt.y >= GRID_START_Y && pt.y <= (GRID_START_Y + VIEWPORT_HEIGHT));
                    g_isScrollbarHovered = isScrollHov;
                    InvalidateGridArea();
                    return 0;
                }

                ReleaseCapture();
                g_showTooltip = false;
                KillTimer(hwnd, TIMER_HOVER_TOOLTIP);

                if (g_isDragging) {
                    bool reordered = false;
                    {
                        std::lock_guard<std::mutex> lock(Config::g_indexMutex);
                        if (!Config::g_tabs.empty()) {
                            auto& activeTab = Config::GetActiveTab();
                            if (g_dragItemIndex >= 0 && g_dragTargetIndex >= 0 &&
                                g_dragItemIndex != g_dragTargetIndex &&
                                g_dragItemIndex < (int)activeTab.items.size()) {
                                AppItem moved = activeTab.items[g_dragItemIndex];
                                activeTab.items.erase(activeTab.items.begin() + g_dragItemIndex);
                                activeTab.items.insert(activeTab.items.begin() + g_dragTargetIndex, moved);
                                Config::SaveAllTabItemsOrder(activeTab, activeTab.items);
                                reordered = true;
                            }
                        }
                    }
                    if (reordered) {
                        TriggerSearch();
                    }
                    g_isDragging = false;
                    g_dragPotentialIndex = -1;
                    g_dragItemIndex = -1;
                    g_dragTargetIndex = -1;
                    InvalidateGridArea();
                    return 0;
                }
                g_dragPotentialIndex = -1;

                if (g_hasTabOverflow) {
                    if (PtInRect(&g_scrollLeftRect, pt)) {
                        g_tabScrollX -= 120;
                        g_tabScrollX = (std::max)(0, (std::min)(g_maxTabScrollX, g_tabScrollX));
                        RecalculateTabLayout();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    if (PtInRect(&g_scrollRightRect, pt)) {
                        g_tabScrollX += 120;
                        g_tabScrollX = (std::max)(0, (std::min)(g_maxTabScrollX, g_tabScrollX));
                        RecalculateTabLayout();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }

                if (pt.x >= g_tabClipLeft && pt.x <= g_tabClipRight && pt.y >= 60 && pt.y <= 104) {
                    for (size_t i = 0; i < Config::g_tabs.size(); ++i) {
                        if (Config::g_tabs[i].visible && PtInRect(&Config::g_tabs[i].rect, pt)) {
                            Config::g_activeTabIndex = (int)i;
                            g_currentMode = MODE_TABS;
                            g_scrollY = 0;
                            EnsureTabVisible((int)i);
                            TriggerSearch();
                            return 0;
                        }
                    }

                    if (PtInRect(&g_addTabRect, pt)) {
                        std::wstring newName = Config::IsRussian() ? L"\x041D\x043E\x0432\x0430\x044F \x0432\x043A\x043B\x0430\x0434\x043A\x0430" : L"New Tab";
                        const wchar_t* title = Config::IsRussian() ? L"\x0421\x043E\x0437\x0434\x0430\x0442\x044C \x043D\x043E\x0432\x0443\x044E \x0432\x043A\x043B\x0430\x0434\x043A\x0443" : L"Create New Tab";
                        if (MenuInteraction::PromptTabNameDialog(hwnd, title, newName)) {
                            Config::AddTab(newName);
                            ReloadPinnedData();
                            EnsureTabVisible(Config::g_activeTabIndex);
                        }
                        return 0;
                    }
                }

                if (PtInRect(&g_toggleViewRect, pt)) {
                    g_currentMode = (g_currentMode == MODE_ALL_APPS) ? MODE_TABS : MODE_ALL_APPS;
                    g_scrollY = 0;
                    TriggerSearch();
                    return 0;
                }

                if (PtInRect(&g_powerButtonRect, pt)) {
                    MenuInteraction::g_isPowerMenuOpen = !MenuInteraction::g_isPowerMenuOpen;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }

                bool isShiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

                if (PtInRect(&g_settingsButtonRect, pt)) {
                    if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"ms-settings:", nullptr, nullptr, SW_SHOWNORMAL) <= 32) Log::Debug(L"Perdanga11: ShellExecuteW failed for settings\n");
                    if (isShiftHeld) {
                        g_suppressCloseOnDeactivate = true;
                        SetTimer(hwnd, TIMER_RESET_DEACTIVATE, 600, nullptr);
                        SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                        SetForegroundWindow(g_hWnd);
                    } else {
                        CloseImmediately();
                    }
                    return 0;
                }

                if (PtInRect(&g_explorerButtonRect, pt)) {
                    if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL) <= 32) Log::Debug(L"Perdanga11: ShellExecuteW failed for explorer\n");
                    if (isShiftHeld) {
                        g_suppressCloseOnDeactivate = true;
                        SetTimer(hwnd, TIMER_RESET_DEACTIVATE, 600, nullptr);
                        SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                        SetForegroundWindow(g_hWnd);
                    } else {
                        CloseImmediately();
                    }
                    return 0;
                }

                if (PtInRect(&g_downloadsButtonRect, pt)) {
                    if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"shell:Downloads", nullptr, nullptr, SW_SHOWNORMAL) <= 32) Log::Debug(L"Perdanga11: ShellExecuteW failed for downloads\n");
                    if (isShiftHeld) {
                        g_suppressCloseOnDeactivate = true;
                        SetTimer(hwnd, TIMER_RESET_DEACTIVATE, 600, nullptr);
                        SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                        SetForegroundWindow(g_hWnd);
                    } else {
                        CloseImmediately();
                    }
                    return 0;
                }

                int maxIdx = g_isSearchMode ? (int)g_searchResults.size() : (int)g_displayItems.size();
                if (g_hoveredIndex >= 0 && g_hoveredIndex < maxIdx) {
                    g_justLaunchedTime = GetTickCount();
                    g_justLaunchedIndex = g_hoveredIndex;
                    Hooks::DismissNativeShellOverlays();
                    AppItem app = g_isSearchMode ? GetSearchRowAppItem(g_hoveredIndex) : g_displayItems[g_hoveredIndex];
                    MenuInteraction::ExecuteApp(app, false);
                    if (isShiftHeld) {
                        g_suppressCloseOnDeactivate = true;
                        SetTimer(hwnd, TIMER_LAUNCH_FLASH, 500, nullptr);
                        SetTimer(hwnd, TIMER_RESET_DEACTIVATE, 600, nullptr);
                        SetWindowPos(g_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                        SetForegroundWindow(g_hWnd);
                        SetFocus(g_hWnd);
                        InvalidateGridArea();
                    } else {
                        CloseImmediately();
                    }
                    return 0;
                }
                return 0;
            }

            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC hdc = BeginPaint(hwnd, &ps);

                RECT rc;
                GetClientRect(hwnd, &rc);

                HDC memDC = CreateCompatibleDC(hdc);
                HBITMAP memBitmap = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
                HGDIOBJ oldBitmap = SelectObject(memDC, memBitmap);

                Gdiplus::Graphics g(memDC);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);

                MenuRenderer::DrawBackground(g, rc);

                wchar_t searchContent[64] = { 0 };
                GetWindowTextW(g_hSearchEdit, searchContent, 64);
                bool hasSearch = (searchContent[0] != L'\0');
                MenuRenderer::DrawSearchBar(g, rc, hasSearch, GetFocus() == g_hSearchEdit);

                if (hasSearch) {
                    MenuRenderer::DrawSearchTableHeader(g, rc);

                    if (g_searchResults.empty()) {
                        MenuRenderer::DrawEmptyCard(g, rc);
                    } else {
                        MenuRenderer::DrawTableList(g, memDC, rc, (int)g_searchResults.size(),
                                                   GetSearchRowDisplayInfo,
                                                   TABLE_START_X, TABLE_ROW_START_Y, TABLE_ROW_HEIGHT,
                                                   TABLE_VIEWPORT_HEIGHT, g_scrollY, g_hoveredIndex,
                                                   g_justLaunchedIndex, g_justLaunchedTime);

                        MenuRenderer::DrawScrollBar(g, rc, TABLE_ROW_START_Y, TABLE_VIEWPORT_HEIGHT, g_scrollY, g_maxScrollY, g_isScrollbarHovered, g_isScrollbarDragging);

                        if (g_showTooltip && g_tooltipItemIndex >= 0 && g_tooltipItemIndex < (int)g_searchResults.size() && !g_isDragging) {
                            std::wstring name, path, sz, dt, tgt, fullDt;
                            HICON ico = nullptr;
                            bool isDir = false;
                            if (GetSearchRowTooltipInfo(g_tooltipItemIndex, name, path, sz, dt, ico, isDir, tgt, &fullDt)) {
                                int rTop = TABLE_ROW_START_Y + (g_tooltipItemIndex * TABLE_ROW_HEIGHT) - g_scrollY;
                                std::wstring realTgt = AppIndexer::ResolveItemRealTargetPath(tgt);
                                MenuRenderer::DrawSearchItemTooltip(g, name, realTgt, sz, fullDt.empty() ? dt : fullDt, isDir, rTop, TABLE_ROW_HEIGHT, rc.right);
                            }
                        }
                    }
                } else {
                    RecalculateTabLayout();

                    MenuRenderer::DrawSubHeader(g, rc, Config::g_tabs, Config::g_activeTabIndex,
                                                g_tabScrollX, g_maxTabScrollX, g_hasTabOverflow,
                                                g_tabClipLeft, g_tabClipRight,
                                                g_scrollLeftRect, g_scrollLeftHovered,
                                                g_scrollRightRect, g_scrollRightHovered,
                                                g_addTabRect, g_addTabHovered,
                                                g_toggleViewRect, g_currentMode == MODE_ALL_APPS, g_toggleViewHovered);

                    if (g_displayItems.empty()) {
                        MenuRenderer::DrawEmptyCard(g, rc);
                    } else {
                        MenuRenderer::DrawGrid(g, memDC, rc, g_displayItems,
                                               GRID_START_X, GRID_START_Y, GRID_COLS, CELL_WIDTH, CELL_HEIGHT,
                                               VIEWPORT_HEIGHT, g_scrollY, g_hoveredIndex,
                                               g_isDragging, g_dragItemIndex, g_dragTargetIndex,
                                               g_justLaunchedIndex, g_justLaunchedTime);

                        MenuRenderer::DrawScrollBar(g, rc, GRID_START_Y, VIEWPORT_HEIGHT, g_scrollY, g_maxScrollY, g_isScrollbarHovered, g_isScrollbarDragging);

                        const auto& activeTab = Config::GetActiveTab();
                        if (g_isDragging && g_dragItemIndex >= 0 && g_dragItemIndex < (int)activeTab.items.size()) {
                            MenuRenderer::DrawFloatingDragItem(g, memDC, activeTab.items[g_dragItemIndex], g_dragCurrentPt, CELL_WIDTH, CELL_HEIGHT);
                        }

                        if (g_showTooltip && g_tooltipItemIndex >= 0 && g_tooltipItemIndex < (int)g_displayItems.size() && !g_isDragging) {
                            int col = g_tooltipItemIndex % GRID_COLS;
                            int row = g_tooltipItemIndex / GRID_COLS;
                            int tLeft = GRID_START_X + (col * CELL_WIDTH);
                            int tTop = GRID_START_Y + (row * CELL_HEIGHT) - g_scrollY;
                            MenuRenderer::DrawItemPathTooltip(g, g_displayItems[g_tooltipItemIndex], tLeft, tTop, CELL_WIDTH, CELL_HEIGHT, rc.right, rc.bottom);
                        }
                    }
                }

                int footerY = rc.bottom - 52;
                g_powerButtonRect     = { rc.right - 62,  footerY + 6, rc.right - 24,  footerY + 44 };
                g_settingsButtonRect  = { rc.right - 106, footerY + 6, rc.right - 68,  footerY + 44 };
                g_explorerButtonRect  = { rc.right - 150, footerY + 6, rc.right - 112, footerY + 44 };
                g_downloadsButtonRect = { rc.right - 194, footerY + 6, rc.right - 156, footerY + 44 };

                std::wstring hoveredPath = L"";
                int searchCount = (int)g_searchResults.size();

                MenuRenderer::DrawFooterBar(g, rc,
                                            g_powerButtonRect, g_powerHovered,
                                            g_settingsButtonRect, g_settingsHovered,
                                            g_explorerButtonRect, g_explorerHovered,
                                            g_downloadsButtonRect, g_downloadsHovered,
                                            hasSearch, (hasSearch ? searchCount : (int)g_displayItems.size()), hoveredPath);

                if (MenuInteraction::g_isPowerMenuOpen) {
                    g_powerFlyoutRect = { rc.right - 236, footerY - 168, rc.right - 24, footerY - 4 };
                    MenuRenderer::DrawPowerFlyoutUpward(g, g_powerFlyoutRect, MenuInteraction::g_powerMenuHoverIndex);
                }

                BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);

                SelectObject(memDC, oldBitmap);
                DeleteObject(memBitmap);
                DeleteDC(memDC);
                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_ENDSESSION:
                if (wParam) {
                    DestroyWindow(hwnd);
                }
                return 0;

            case WM_DESTROY: {
                KillTimer(hwnd, TIMER_ANIMATION);
                KillTimer(hwnd, TIMER_UPDATE_RECT);
                KillTimer(hwnd, TIMER_RECT_DEBOUNCE);
                KillTimer(hwnd, TIMER_SEARCH_DEBOUNCE);
                KillTimer(hwnd, TIMER_HOVER_TOOLTIP);
                KillTimer(hwnd, TIMER_LAUNCH_FLASH);
                KillTimer(hwnd, TIMER_RESET_DEACTIVATE);
                KillTimer(hwnd, TIMER_BLOCK_START);
                StopSearchWorker();
                Config::StopAsyncIndexing();
                if (g_hSearchEdit) {
                    RemoveWindowSubclass(g_hSearchEdit, SearchEditSubclass, 0);
                    g_hSearchEdit = nullptr;
                }
                if (g_hFontSearch) { DeleteObject(g_hFontSearch); g_hFontSearch = nullptr; }

                MenuRenderer::FreeFonts();
                PostQuitMessage(0);
                return 0;
            }
        }

        return DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }

    static HWND Create(HINSTANCE hInstance) {
        WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInstance;
        wc.lpszClassName = L"Perdanga11WindowClass";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
        wc.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
        wc.hbrBackground = nullptr;
        if (!RegisterClassExW(&wc)) {
            DWORD err = GetLastError();
            if (err != ERROR_CLASS_ALREADY_EXISTS) {
                Log::Debugf(L"Perdanga11: RegisterClassExW(Perdanga11WindowClass) failed (GetLastError=%lu)\n", err);
                return nullptr;
            }
        }

        HWND hwnd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
            wc.lpszClassName,
            L"Perdanga11",
            WS_POPUP | WS_CLIPCHILDREN,
            0, 0, MENU_WIDTH, MENU_HEIGHT,
            nullptr, nullptr, hInstance, nullptr
        );
        if (!hwnd) {
            Log::Win32Error(L"CreateWindowExW(main window)");
            return nullptr;
        }

        UpdateThemeAttributes(hwnd);

        return hwnd;
    }
};

inline void CALLBACK Hooks::WinEventProc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    if (!hwnd || hwnd == g_hTargetWnd) return;
    if (event != EVENT_SYSTEM_FOREGROUND && event != EVENT_OBJECT_SHOW) return;

    if (IsNativeStartWindow(hwnd)) {
        ShowWindow(hwnd, SW_HIDE);
        SetWindowPos(hwnd, nullptr, -32000, -32000, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
        if (!MenuWindow::g_isVisible && (GetTickCount() - MenuState::g_justLaunchedTime >= 1800)) {
            PostMessageW(g_hTargetWnd, WM_APP_NATIVE_START_OPENED, 0, 0);
        }
        return;
    }

    if (IsNativeSearchWindow(hwnd)) {
        if (MenuWindow::g_isVisible) {
            PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
        }
        return;
    }

    wchar_t className[256] = { 0 };
    GetClassNameW(hwnd, className, 256);
    if (wcscmp(className, L"Windows.UI.Core.CoreWindow") != 0 &&
        wcscmp(className, L"XamlExplorerHostIslandWindow") != 0) return;

    wchar_t title[256] = { 0 };
    GetWindowTextW(hwnd, title, 256);

    if (wcscmp(title, L"Search") == 0 || wcscmp(title, L"\x041F\x043E\x0438\x0441\x043A") == 0) {
        if (MenuWindow::g_isVisible) {
            PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
        }
        return;
    }

    if (wcscmp(title, L"Start") == 0 || wcscmp(title, L"\x041F\x0443\x0441\x043A") == 0) {
        ShowWindow(hwnd, SW_HIDE);
        SetWindowPos(hwnd, nullptr, -32000, -32000, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
        if (!MenuWindow::g_isVisible && (GetTickCount() - MenuState::g_justLaunchedTime >= 1800)) {
            PostMessageW(g_hTargetWnd, WM_APP_NATIVE_START_OPENED, 0, 0);
        }
    }
}

inline void CALLBACK Hooks::NativeStartWatchdogTimer(HWND, UINT, UINT_PTR, DWORD) {
    EnumWindows(NativeStartWatchdogEnumProc, 0);
}

inline BOOL CALLBACK Hooks::NativeStartWatchdogEnumProc(HWND hwnd, LPARAM) {
    if (!IsWindowVisible(hwnd)) return TRUE;

    if (IsNativeStartWindow(hwnd)) {
        ShowWindow(hwnd, SW_HIDE);
        SetWindowPos(hwnd, nullptr, -32000, -32000, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
        if (!MenuWindow::g_isVisible && (GetTickCount() - MenuState::g_justLaunchedTime >= 1800)) {
            PostMessageW(g_hTargetWnd, WM_APP_NATIVE_START_OPENED, 0, 0);
        }
        return TRUE;
    }

    if (IsNativeSearchWindow(hwnd)) {
        if (MenuWindow::g_isVisible) {
            PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
        }
        return TRUE;
    }

    wchar_t className[64] = { 0 };
    GetClassNameW(hwnd, className, 64);
    if (wcscmp(className, L"Windows.UI.Core.CoreWindow") == 0 ||
        wcscmp(className, L"XamlExplorerHostIslandWindow") == 0) {
        wchar_t title[64] = { 0 };
        GetWindowTextW(hwnd, title, 64);
        if (wcscmp(title, L"Search") == 0 || wcscmp(title, L"\x041F\x043E\x0438\x0441\x043A") == 0) {
            if (MenuWindow::g_isVisible) {
                PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
            }
            return TRUE;
        }
        if (wcscmp(title, L"Start") == 0 || wcscmp(title, L"\x041F\x0443\x0441\x043A") == 0) {
            ShowWindow(hwnd, SW_HIDE);
            SetWindowPos(hwnd, nullptr, -32000, -32000, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
            if (!MenuWindow::g_isVisible && (GetTickCount() - MenuState::g_justLaunchedTime >= 1800)) {
                PostMessageW(g_hTargetWnd, WM_APP_NATIVE_START_OPENED, 0, 0);
            }
        }
    }

    return TRUE;
}

inline DWORD WINAPI Hooks::StartMenuWatcherThreadProc(LPVOID) {
    HDESK hDefaultDesk = OpenDesktopW(L"Default", 0, FALSE, GENERIC_ALL);
    if (hDefaultDesk) {
        SetThreadDesktop(hDefaultDesk);
        CloseDesktop(hDefaultDesk);
    }

    wchar_t localStatePath[MAX_PATH] = { 0 };
    ExpandEnvironmentStringsW(L"%LocalAppData%\\Packages\\Microsoft.Windows.StartMenuExperienceHost_cw5n1h2txyewy\\LocalState", localStatePath, MAX_PATH);

    HANDLE hChange = FindFirstChangeNotificationW(localStatePath, FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
    if (hChange == INVALID_HANDLE_VALUE) return 0;

    while (g_startWatcherRunning) {
        DWORD dwWait = WaitForSingleObject(hChange, 500);
        if (!g_startWatcherRunning) break;

        if (dwWait == WAIT_OBJECT_0) {
            std::wstring target;
            {
                std::lock_guard<std::mutex> lock(g_searchItemMutex);
                if (!g_lastSearchItemName.empty() && (GetTickCount() - g_lastSearchItemTick < 8000)) {
                    target = g_lastSearchItemName;
                    g_lastSearchItemName.clear();
                }
            }
            if (!target.empty()) {
                if (MenuState::PinAppByName(target)) {
                    PostMessageW(g_hTargetWnd, WM_APP_INDEX_READY, 0, 0);
                    PostMessageW(g_hTargetWnd, WM_PAINT, 0, 0);
                }
            }
            FindNextChangeNotification(hChange);
        }
    }

    FindCloseChangeNotification(hChange);
    return 0;
}

inline DWORD WINAPI Hooks::LookupWorkerProc(LPVOID) {
    for (;;) {
        LookupJob job;
        {
            std::unique_lock<std::mutex> lock(g_lookupMutex);
            g_lookupCv.wait(lock, []() { return g_lookupWorkerStop || g_lookupHasJob; });
            if (g_lookupWorkerStop) return 0;
            job = std::move(g_lookupJob);
            g_lookupHasJob = false;
            g_lookupJob = {};
        }

        if (job.kind == LookupJobKind::StoreName) {
            std::wstring target = GetSearchElementAtPoint(job.hTop, job.pt);
            std::wstring clean = CleanAppName(target);
            if (!clean.empty()) {
                std::lock_guard<std::mutex> lock(g_searchItemMutex);
                g_lastSearchItemName = clean;
                g_lastSearchItemTick = GetTickCount();
            }
        } else if (job.kind == LookupJobKind::PinOrUnpin) {
            std::wstring action = GetSearchElementAtPoint(job.hTop, job.pt);
            HWND targetWnd = g_hTargetWnd;
            if (targetWnd && IsWindow(targetWnd)) {
                if (IsPinToStartAction(action)) {
                    if (MenuState::PinAppByName(job.target)) {
                        PostMessageW(targetWnd, WM_APP_INDEX_READY, 0, 0);
                        PostMessageW(targetWnd, WM_PAINT, 0, 0);
                    }
                } else if (IsUnpinFromStartAction(action)) {
                    if (MenuState::UnpinAppByName(job.target)) {
                        PostMessageW(targetWnd, WM_APP_INDEX_READY, 0, 0);
                        PostMessageW(targetWnd, WM_PAINT, 0, 0);
                    }
                }
            }
        }

        g_searchLookupInProgress.store(false);
    }
}

inline LRESULT CALLBACK Hooks::LowLevelMouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        MSLLHOOKSTRUCT* pMouse = (MSLLHOOKSTRUCT*)lParam;
        POINT pt = pMouse->pt;

        if (wParam == WM_RBUTTONUP) {
            HWND hUnder = WindowFromPoint(pt);
            HWND hTop = hUnder ? GetAncestor(hUnder, GA_ROOT) : nullptr;
            if (!hTop) hTop = hUnder;
            if (hTop && (IsNativeSearchWindow(hTop) || IsNativeStartWindow(hTop) || (hUnder && (IsNativeSearchWindow(hUnder) || IsNativeStartWindow(hUnder))))) {
                bool expected = false;
                if (g_searchLookupInProgress.compare_exchange_strong(expected, true)) {
                    LookupJob job;
                    job.kind = LookupJobKind::StoreName;
                    job.hTop = hTop;
                    job.pt = pt;
                    EnqueueLookup(std::move(job));
                }
            }
        }

        if (wParam == WM_LBUTTONDOWN) {
            std::wstring target;
            {
                std::lock_guard<std::mutex> lock(g_searchItemMutex);
                if (!g_lastSearchItemName.empty() && (GetTickCount() - g_lastSearchItemTick < 10000)) {
                    target = g_lastSearchItemName;
                    g_lastSearchItemName.clear();
                }
            }
            if (!target.empty()) {
                HWND hUnder = WindowFromPoint(pt);
                if (hUnder) {
                    HWND hTop = GetAncestor(hUnder, GA_ROOT);
                    if (!hTop) hTop = hUnder;
                    bool expected = false;
                    if (g_searchLookupInProgress.compare_exchange_strong(expected, true)) {
                        LookupJob job;
                        job.kind = LookupJobKind::PinOrUnpin;
                        job.hTop = hTop;
                        job.pt = pt;
                        job.target = std::move(target);
                        EnqueueLookup(std::move(job));
                    }
                }
            }
        }

        bool isOverSearch = false;
        if ((g_searchButtonRect.right - g_searchButtonRect.left) > 0 &&
            (g_searchButtonRect.bottom - g_searchButtonRect.top) > 0) {
            if (PtInRect(&g_searchButtonRect, pt)) {
                isOverSearch = true;
            }
        }

        if (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN || wParam == WM_NCLBUTTONDOWN || wParam == WM_NCRBUTTONDOWN) {
            if (MenuWindow::g_isVisible) {
                if (MenuInteraction::g_isModalDialogOpen) {
                    return CallNextHookEx(g_hMouseHook, nCode, wParam, lParam);
                }

                RECT menuRect = { MenuWindow::g_targetX, MenuWindow::g_targetY, 
                                  MenuWindow::g_targetX + MenuWindow::MENU_WIDTH, 
                                  MenuWindow::g_targetY + MenuWindow::MENU_HEIGHT };

                if (!PtInRect(&menuRect, pt)) {
                    if (isOverSearch) {
                        PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
                        return CallNextHookEx(g_hMouseHook, nCode, wParam, lParam);
                    }

                    RECT startHit = g_startButtonRect;
                    startHit.left -= 4;
                    startHit.top -= 4;
                    if ((g_searchButtonRect.right - g_searchButtonRect.left) > 0 && g_searchButtonRect.left >= g_startButtonRect.left) {
                        startHit.right = (std::min)(g_startButtonRect.right, g_searchButtonRect.left);
                    } else {
                        startHit.right = g_startButtonRect.right;
                    }
                    startHit.bottom += 4;

                    if (PtInRect(&startHit, pt) && IsCursorDirectlyOnTaskbar(pt)) {
                        g_mouseClickIntercepted = true;
                        PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
                        return 1;
                    }

                    PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
                }
            }
        }

        if (IsCursorDirectlyOnTaskbar(pt)) {
            if (isOverSearch) {
                if (wParam == WM_LBUTTONDOWN || wParam == WM_NCLBUTTONDOWN) {
                    if (MenuWindow::g_isVisible) {
                        PostMessageW(g_hTargetWnd, WM_APP_CLOSE_MENU, 0, 0);
                    }
                }
                return CallNextHookEx(g_hMouseHook, nCode, wParam, lParam);
            }

            RECT hitArea = g_startButtonRect;
            hitArea.left -= 6;
            hitArea.top -= 6;
            if (g_taskbarAlignment == 0 && g_taskbarEdge == ABE_BOTTOM) {
                hitArea.left = (std::min)(hitArea.left, (LONG)0);
            }
            if ((g_searchButtonRect.right - g_searchButtonRect.left) > 0 && g_searchButtonRect.left >= g_startButtonRect.left) {
                hitArea.right = (std::min)(g_startButtonRect.right, g_searchButtonRect.left);
            } else {
                hitArea.right = g_startButtonRect.right + 6;
            }
            hitArea.bottom += 6;

            if (wParam == WM_LBUTTONDOWN || wParam == WM_NCLBUTTONDOWN) {
                if (PtInRect(&hitArea, pt)) {
                    g_mouseClickIntercepted = true;
                    PostMessageW(g_hTargetWnd, WM_APP_TOGGLE_MENU, 0, 0);
                    return 1;
                }
            } else if (wParam == WM_LBUTTONUP || wParam == WM_NCLBUTTONUP) {
                if (g_mouseClickIntercepted || PtInRect(&hitArea, pt)) {
                    g_mouseClickIntercepted = false;
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(g_hMouseHook, nCode, wParam, lParam);
}