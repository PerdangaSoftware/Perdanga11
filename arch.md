# Perdanga11 Architecture

This document describes the internal design, modules, threading model, data flows, and lifecycle of the native C++17 Win32 application **Perdanga11** (an alternative Start menu for Windows 11).

---

## 1. Core Principles

- **Single Translation Unit (Single-TU):** all logic is organized as header files (`src/*.hpp`) compiled through the single entry point `src/main.cpp`.
- **Zero third-party dependencies:** relies exclusively on Win32 API, COM, UI Automation, GDI+, DWM, UxTheme, PowrProf, and the C++17 standard library.
- **Build:** compiled with `cl.exe` using `/O2 /Os /EHsc /std:c++17 /utf-8 /SUBSYSTEM:WINDOWS` into `bin\Perdanga11.exe`.
- **Shell integration:** intercepts system Start menu triggers (`Win`, `Ctrl+Esc`, clicking the Start button) and hides native `StartMenuExperienceHost.exe` without modifying system files.
- **Localization and theming:** automatically detects language (`Auto`, `English`, `Russian`) and Windows theme (`AppsUseLightTheme`).

---

## 2. Project Structure

```text
Perdanga 11/
├── assets/
│   ├── ico/                   # Application and PSS icons
│   └── logo/                  # Brand logo and generated BMPs for the installer
├── src/
│   ├── main.cpp               # Entry point, CLI flags, single-instance mutex, tray icon
│   ├── Config.hpp             # INI configuration, tabs, footer, registry, theme, language
│   ├── AppIndexer.hpp         # IconCache, app/drive indexing, search scoring
│   ├── Hooks.hpp              # Low-level hooks, UIA, native Start suppression
│   ├── MenuRenderer.hpp       # Double-buffered GDI+ rendering pipeline
│   ├── MenuInteraction.hpp    # Power actions, launch worker, context menus, modal dialogs
│   ├── MenuState.hpp          # Window state, layout, search worker, animation, Pin/Unpin
│   ├── MenuWindow.hpp         # WndProc, timers, Drag & Drop, Hooks callback implementations
│   ├── resource.h             # Resource IDs (IDI_APP_ICON, IDI_PSS_ICON)
│   └── resource.rc            # Windows resource compiler script
├── installer/
│   └── setup.iss              # Inno Setup 6 installer script
├── tests/
│   └── self_check.cpp         # Automated self-check (asserts)
├── bin/                       # Output directory for Perdanga11.exe and config.ini
├── build/                     # Temporary build artifacts (.obj, .res)
├── dist/                      # Packaged installer (Perdanga11_Setup.exe)
├── build.bat                  # Automated build and packaging script
└── README.md
```

---

## 3. Module Dependency Graph

```mermaid
flowchart TD
    main["src/main.cpp"] --> res["resource.h"]
    main --> Config["Config.hpp"]
    main --> Indexer["AppIndexer.hpp"]
    main --> Hooks["Hooks.hpp"]
    main --> Renderer["MenuRenderer.hpp"]
    main --> Interaction["MenuInteraction.hpp"]
    main --> Window["MenuWindow.hpp"]

    Config -. "included at end of file" .-> Indexer
    Hooks --> Config
    Renderer --> Config
    Renderer --> Indexer
    Interaction --> Config
    Interaction --> Indexer
    Interaction --> Hooks
    Interaction --> res

    Window --> State["MenuState.hpp"]
    Window -. "inline implementations of Hooks::*" .-> Hooks
    State --> Config
    State --> Indexer
    State --> Hooks
    State --> Renderer
    State --> Interaction
```

Linking details:
- `Config.hpp` declares static facade methods (`StartAsyncIndexing`, `StopAsyncIndexing`, `ExtractCleanIcon`, `GetDefaultFolderIcon`, `LoadTabItems`) and includes `AppIndexer.hpp` at the bottom of the file for their `inline` definitions.
- `Hooks.hpp` declares `HandleShellWindow`, `WinEventProc`, `NativeStartWatchdogTimer`, `NativeStartWatchdogEnumProc`, `StartMenuWatcherThreadProc`, and `LowLevelMouseProc`, while their bodies live at the end of `MenuWindow.hpp` so they can access `MenuWindow` / `MenuState` / `MenuInteraction` directly.
- `MenuWindow` inherits from `MenuState` (`class MenuWindow : public MenuState`).

---

## 4. Custom Window Messages (IPC / Cross-Thread Communication)

| Message | Value | Sender | Purpose |
| --- | --- | --- | --- |
| `WM_TRAYICON` | `WM_USER + 1` | Shell (system tray) | LMB: toggle menu; RMB: tray context menu |
| `WM_APP_TOGGLE_MENU` | `WM_USER + 2` | `Hooks`, second process instance | Toggle menu visibility (`Toggle(!g_isVisible)`) |
| `WM_APP_CLOSE_MENU` | `WM_USER + 3` | `Hooks` | Immediately hide menu (`CloseImmediately()`) |
| `WM_APP_INDEX_READY` | `WM_USER + 4` | `AppIndexer`, `--pin`, `StartMenuWatcherThreadProc`, UIA | Reload pinned data and re-run search (`ReloadPinnedData()`) |
| `WM_APP_SEARCH_COMPLETE` | `WM_USER + 5` | `MenuState` (search worker) | Deliver `SearchPayload*` (`lParam`) for generation `gen` (`wParam`) |
| `WM_APP_NATIVE_START_OPENED` | `WM_USER + 6` | `Hooks::HandleShellWindow` | Open Perdanga11 instead of hidden native Start |

To accept messages from processes with different integrity levels, `AllowCrossIntegrityMessages()` calls `ChangeWindowMessageFilterEx` for `WM_APP_INDEX_READY`, `WM_APP_TOGGLE_MENU`, and `WM_PAINT`.

---

## 5. Threading Model & Synchronization

The application uses several dedicated threads with clear responsibilities:

```mermaid
flowchart LR
    UI["Main UI Thread<br/>(WinMain / WndProc)"]
    Hook["Hook Thread<br/>(WH_KEYBOARD_LL, WH_MOUSE_LL, RegNotify)"]
    Watcher["StartMenu Watcher Thread<br/>(FindFirstChangeNotificationW)"]
    Idx["Index Thread<br/>(AppIndexer::StartAsyncIndexing)"]
    Search["Search Worker Thread<br/>(MenuState::RunSearchJob)"]
    Launch["Launch Worker Thread<br/>(MenuInteraction::ExecuteLaunchJob)"]
    Reg["Shell Reg Thread<br/>(RegisterShellContextMenu)"]
    UIA["Detached UIA Threads<br/>(clicks inside native Search)"]

    Hook -- "PostMessageW(TOGGLE/CLOSE)" --> UI
    Watcher -- "PostMessageW(INDEX_READY)" --> UI
    Idx -- "shared_ptr snapshot + INDEX_READY" --> UI
    Search -- "PostMessageW(SEARCH_COMPLETE, SearchPayload*)" --> UI
    UI -- "EnqueueLaunch(LaunchJob)" --> Launch
    UI -- "condition_variable (pending query)" --> Search
    UIA -- "PostMessageW(INDEX_READY)" --> UI
```

Synchronization primitives:
- `Config::g_indexMutex` — guards publishing `std::shared_ptr<const IndexSnapshot> Config::g_indexSnapshot`, the `g_isIndexingComplete` flag, and mutations to `Config::g_tabs`. Readers grab a snapshot copy briefly and scan lock-free.
- `MenuState::g_searchMutex`, `g_searchCv`, `g_searchGeneration` (`std::atomic<uint64_t>`) — coalesces search requests; stale generations abort inside the scan loop every 2048 items (`(i & 2047) == 0`).
- `MenuInteraction::g_launchMutex`, `g_launchCv`, `g_launchQueue` — FIFO queue for asynchronous launching so the UI thread never blocks on `ShellExecuteExW` / UAC.
- `IconCache::s_cacheMutex` — thread-safe access to icon caches (`s_fileIconCache`, `s_shortcutIconCache`, `s_extCache`, default icons).
- `Hooks::g_searchItemMutex` — passes the last right-clicked native Search item name between detached UIA threads and `StartMenuWatcherThreadProc`.
- `FastChar::s_initFlag` (`std::once_flag`) — one-time initialization of the 65536-entry `wchar_t` lowercase lookup table.

---

## 6. Application Lifecycle

### Startup (`src/main.cpp`)
1. Attach thread to the interactive `Default` desktop (`OpenDesktopW` / `SetThreadDesktop`).
2. Parse command-line arguments:
   - `--autostart` / `-autostart` — suppresses opening the window on duplicate launch during the first 60 seconds of uptime.
   - `--pin "<path>"` — one-shot helper mode: extracts name and type (file or directory), calls `Config::SaveApp`, notifies the existing window with `WM_APP_INDEX_READY` + `WM_PAINT`, and exits without creating a GUI.
3. Enforce single instance via named mutex `Perdanga11_SingleInstanceMutex`. If already running (and not `--autostart` during boot), posts `WM_APP_TOGGLE_MENU` to the existing window.
4. Initialize `FastChar::EnsureInit()`, COM (`COINIT_APARTMENTTHREADED`), and GDI+ (`GdiplusStartup`).
5. Spawn a background thread to register Explorer context menu entries (`Config::RegisterShellContextMenu()`).
6. Create the hidden popup window via `MenuWindow::Create(hInstance)` and configure `AllowCrossIntegrityMessages`.
7. Install hooks (`Hooks::Install`) and start two-phase indexing (`Config::StartAsyncIndexing`).
8. Register the system tray icon (`Shell_NotifyIconW`) and subclass `WndProc` with `SubclassedTrayProc`.
9. Run the `GetMessageW` loop.

### Shutdown
After the message loop exits (via `DestroyWindow` from the tray menu):
1. `Hooks::Uninstall()` — stops watcher thread, unhooks WinEvent hooks, posts `WM_QUIT` to the hook thread, closes registry/event handles.
2. `regThread.join()` (if still joinable).
3. Stop workers: `MenuInteraction::StopLaunchWorker()`, `MenuState::StopSearchWorker()`, `Config::StopAsyncIndexing()`.
4. Remove tray icon (`NIM_DELETE`), clear `IconCache::Clear()`, close mutex, call `GdiplusShutdown` and `CoUninitialize`.

---

## 7. Module Breakdown

### 7.1 `Config.hpp` — Configuration, State & OS Integration
- **`config.ini` location:** `GetConfigPath()` first checks whether a writable `config.ini` exists next to `Perdanga11.exe` (portable mode); otherwise copies/creates it in `%APPDATA%\Perdanga11\config.ini`. New files are initialized with a UTF-16 LE BOM (`0xFF 0xFE`).
- **Localization & theme:**
  - `GetSystemLanguage()` selects Russian for `ru`/`uk`/`be` UI language, system language, locale name, or LCID; otherwise English.
  - `UpdateThemeCache()` reads `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize\AppsUseLightTheme`.
- **Tabs (`TabDefinition`):**
  - Loaded from `[Settings] Tabs` (up to `MAX_TABS = 128`).
  - Built-in tabs: `pinned` (section `[Apps]`) and `folders` (section `[Folders]`; auto-populated with `AppIndexer::ScanFrequentFolders()` when empty).
  - Custom tabs store metadata in `[Tab_<id>]` and items in a separate `[TabItems_<id>]` section. Legacy tabs sharing `[Tab_<id>]` for both are migrated automatically on load.
  - `CleanOrphanedTabSections()` deletes unused `Tab_*` / `TabItems_*` sections.
- **Footer buttons (`FooterButton`):**
  - Built-ins: `pss` (defaults to launching `wt.exe powershell.exe ... PSS.ps1 | iex` with `Admin=1`), `downloads`, `explorer`, `settings`, `power`.
  - Custom buttons can be added, toggled, and removed from the footer context menu.
- **OS integration:**
  - `RegisterShellContextMenu()` removes legacy keys, registers `Perdanga11.Pin` under `HKCU\Software\Classes\{*,exefile,lnkfile,Directory,Folder}\shell`, and creates a `FOLDERID_SendTo` shortcut.
  - `SetAutostart()` manages `HKCU\...\Run\Perdanga11`, `Explorer\Serialize\StartupDelayInMSec = 0`, and a shortcut in `FOLDERID_Startup`.

### 7.2 `AppIndexer.hpp` — Icon Cache, Indexing & Search Scoring
- **`IconCache`:**
  - Three maps (`s_extCache`, `s_fileIconCache`, `s_shortcutIconCache`) capped at `MAX_ICON_CACHE_ENTRIES = 1024`.
  - Sources: `SHGetFileInfoW` (folders, drives, extensions), `ExtractIconExW` (`.exe`, shortcuts with custom icon locations), and `IShellItemImageFactory` (UWP `shell:AppsFolder\...`).
- **Two-phase indexing (`StartAsyncIndexing`):**
  - **Phase 1 (fast):** scans `.lnk` files in `CommonPrograms`, `Programs`, `Desktop`, and `PublicDesktop`, plus allowlisted UWP apps from `FOLDERID_AppsFolder` (Microsoft Store, NVIDIA Control Panel, Weather, Snipping Tool). Filters out `System32`/`SysWOW64`, system utility folders, and junk keywords (`uninstall`, `setup`, `readme`, `update`, etc.). Adds standard known folders (`Desktop`, `Downloads`, `Documents`, `Pictures`, `Videos`, `Music`) and fixed/removable drives. Publishes an initial `IndexSnapshot` (`g_isIndexingComplete = false`) and posts `WM_APP_INDEX_READY`.
  - **Phase 2 (full):** recursively scans (`ScanDirectoryFast`, `FindFirstFileExW` with `FindExInfoBasic` and `FIND_FIRST_EX_LARGE_FETCH`, max depth 32) all `DRIVE_FIXED` and `DRIVE_REMOVABLE` volumes, skipping reparse points, `System Volume Information`, and `WinSxS`. Results are packed into `CompactFileItem` (name, `dirId`, size, `FILETIME`, `isDirectory`) referencing a shared `dirPool`. After `shrink_to_fit()` and publishing the final snapshot, calls `SetProcessWorkingSetSize(-1, -1)` to trim the working set.
  - *Known limitation:* the file index is built once at startup (no live USN/`ReadDirectoryChangesW` watcher).
- **Search scoring:**
  - `ConvertKeyboardLayout()` maps accidental Russian-layout input to English QWERTY equivalents (e.g., `сркщьу` → `chrome`).
  - `CalculateItemScoreFast()` (pinned & installed apps): exact match (100), prefix (96), substring (92 − offset), converted layout (98/94/88), multi-token in name (95) or across fields (72), extension match (80), target path match (68), Levenshtein fuzzy match for queries ≥ 4 chars and distance ≤ 2 (55 − 10·dist).
  - `CalculateCompactScoreFast()` (`userFiles`): allocation-free scoring using `FindCaseInsensitive` backed by `FastChar::ToLower`.

### 7.3 `Hooks.hpp` — Shell Interception & UI Automation
- **`LowLevelKeyboardProc` (`WH_KEYBOARD_LL`):**
  - Ignores injected events (`LLKHF_INJECTED`).
  - Intercepts `Ctrl+Esc` and standalone `LWin` / `RWin`.
  - On `Win` key-up without any combination key, injects dummy key `0xE8` (masks the release from native Start) and posts `WM_APP_TOGGLE_MENU`.
  - If another key is pressed while `Win` is held (e.g., `Win+E`), the combination passes through normally.
- **`LowLevelMouseProc` (`WH_MOUSE_LL`):**
  - When visible, clicks outside `menuRect` post `WM_APP_CLOSE_MENU` (unless a modal dialog is open).
  - Left-clicking the computed Start button hit area (when directly over `Shell_TrayWnd` / `Shell_SecondaryTrayWnd` and not over the Search button) toggles the menu.
  - Right-clicking an item in native `SearchHost.exe` / `StartMenuExperienceHost.exe` asynchronously captures its name via UI Automation (`GetSearchElementAtPoint`); the next left-click checks for "Pin to Start" / "Unpin from Start" and calls `MenuState::PinAppByName` / `UnpinAppByName`.
- **Native Start suppression:**
  - `WinEventProc` (`EVENT_SYSTEM_FOREGROUND`, `EVENT_OBJECT_SHOW`) and fallback `NativeStartWatchdogTimer` (400 ms) hide `StartMenuExperienceHost.exe` (`SW_HIDE`, move to `-32000, -32000`) and open Perdanga11 (if hidden and ≥ 1800 ms have passed since the last launch).
  - When `SearchHost.exe` appears, Perdanga11 closes automatically.
- **Taskbar geometry tracking:**
  - `UpdateStartButtonRect()` detects taskbar edge (`ABE_TOP`, `ABE_BOTTOM`, `ABE_LEFT`, `ABE_RIGHT`) and `TaskbarAl`, locates the Start button via `FindWindowExW`, then UI Automation (`StartButton`, `SearchButton`, `SearchTextBox`) with stale-rect protection and computed fallback.
  - The hook thread watches `HKCU\...\Explorer\Advanced` via `RegNotifyChangeKeyValue`.

### 7.4 `MenuState.hpp` — State, Search, Layout & Animation
- **Dimensions & view modes:** fixed `740 × 720` window with three views:
  - `MODE_TABS` — 6-column grid, `106 × 98` cells, `540 px` viewport.
  - `MODE_ALL_APPS` — same grid over `installedApps`, excluding `System32`/`SysWOW64` paths.
  - `g_isSearchMode = true` — virtualized results table (`34 px` row height, `554 px` viewport) that lazily formats `userFiles` metadata only for visible rows (`GetSearchRowTooltipInfo`).
- **Async search:** `EN_CHANGE` triggers `TIMER_SEARCH_DEBOUNCE` (15 ms), then `ExecuteAsyncSearch()` dispatches a job to the search worker with an incremented `g_searchGeneration`. Results sort by `(score desc, isDirectory desc, name.length asc)`.
- **Positioning & animation:** `Toggle(true)` computes `(g_targetX, g_targetY)` relative to taskbar edge and `TaskbarAl`, clamps within the monitor work area (`ClampMenuPosition`), and runs a quartic ease-out animation (`1 - (1 - t)^4`, `190 ms`, `14 ms` timer) combining a `20 px` slide with `LWA_ALPHA`.
- **Keyboard navigation:** `SearchEditSubclass` handles arrow keys in grid and table views, `Enter` (launch selected or `ShellExecuteW` raw query), `Shift+Enter` (multi-launch without closing), and `Esc`.

### 7.5 `MenuInteraction.hpp` — Actions, Launching & Dialogs
- **Power actions:** `DoLock()`, `DoSleep()`, `DoShutdown()`, `DoRestart()` (acquires `SE_SHUTDOWN_NAME` privilege with `rundll32.exe` / `shutdown.exe` fallbacks).
- **Async launch worker (`LaunchWorker`):** tries `CreateProcessW` first for non-elevated `.exe` targets with the parent directory as working directory; falls back to `ShellExecuteExW` (`runas` / `open`) for `shell:`, `ms-`, URLs, directories, and admin launches.
- **Remote admin script guard:** `RequiresRemoteAdminConfirmation()` prompts a `MessageBoxW` (`MB_DEFBUTTON2`) whenever an `Admin=1` button combines remote fetch (`http://`, `https://`, `irm`, `iwr`, `invoke-webrequest`, `downloadstring`) with script execution (`iex`, `invoke-expression`, `powershell`, `pwsh`).
- **Themed popup menus:** `ApplyMenuTheme()` calls undocumented ordinal `135` (`SetPreferredAppMode`) from `uxtheme.dll`.
- **Modal dialogs:** `PromptTabNameDialog`, `PromptFooterButtonDialog`, and `PromptPssInfoDialog` are custom Win32 dialog classes with DWM dark mode, rounded corners, owner-draw buttons, and `Enter`/`Esc` handling in `RunModalDialog()`.

### 7.6 `MenuRenderer.hpp` — GDI+ Rendering Pipeline
- Fonts (`Segoe UI Variable Display/Text/Small`, `Segoe Fluent Icons`) are initialized once in `InitFonts()` with fallbacks to `Segoe UI` / `Segoe MDL2 Assets`.
- `WM_PAINT` renders into an off-screen `HDC` / `HBITMAP` and blits via `BitBlt(..., SRCCOPY)` to eliminate flicker:
  1. `DrawBackground` — themed background.
  2. `DrawSearchBar` — search input container, focus border, vector magnifying glass.
  3. Search mode: `DrawSearchTableHeader`, `DrawTableList` (draws only `[firstVisible, lastVisible]`), `DrawScrollBar`, `DrawSearchItemTooltip`.
  4. Tab / All Apps mode: `DrawSubHeader` (clipped tab strip, overflow arrows, `+` button, `All apps >` / `< Back` toggle), `DrawGrid` (launch flash, dashed drag slot), `DrawScrollBar`, `DrawFloatingDragItem`, `DrawItemPathTooltip`.
  5. `DrawFooterBar` — object count in search mode and footer buttons.
  6. `DrawPowerFlyoutUpward` — shadowed power menu card (when `g_isPowerMenuOpen`).

### 7.7 `MenuWindow.hpp` — Event Dispatcher & Timers
The window is created with `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED` and `WS_POPUP | WS_CLIPCHILDREN`. `UpdateThemeAttributes()` sets `DWMWA_USE_IMMERSIVE_DARK_MODE`, `DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUND`, attribute `38` (backdrop = `3`), and `DWMWA_BORDER_COLOR`.

| Timer | Interval | Purpose |
| --- | --- | --- |
| `TIMER_ANIMATION` | 14 ms | Open animation step (`StepAnimation`) |
| `TIMER_UPDATE_RECT` | 2500 ms | Periodic Start button rect refresh |
| `TIMER_INIT_TASKBAR_POLL` | 200 ms | Initial taskbar polling until first valid rect |
| `TIMER_RECT_DEBOUNCE` | 200 ms | Debounced refresh after display/theme change |
| `TIMER_SEARCH_DEBOUNCE` | 15 ms | Debounced search execution after typing |
| `TIMER_HOVER_TOOLTIP` | 320 ms | Show tooltip with resolved path, size, and date |
| `TIMER_NATIVE_START_WATCHDOG` | 400 ms | Check and hide any visible native Start window |
| `TIMER_LAUNCH_FLASH` | 500 ms | Clear launch highlight on tile/row |
| `TIMER_RESET_DEACTIVATE` | 600 ms | Clear `g_suppressCloseOnDeactivate` after multi-launch |

Key interactions:
- **Drag & Drop reordering:** active in `MODE_TABS` when search is empty; activates after moving > 5 px, reorders `activeTab.items` under `g_indexMutex`, and persists via `SaveAllTabItemsOrder`.
- **Multi-launch:** holding `Shift` on LMB/`Enter` or using middle-click (`WM_MBUTTONUP`) sets `g_suppressCloseOnDeactivate = true`, keeps the menu topmost, and starts `TIMER_RESET_DEACTIVATE`.
- **Scrollbar:** expands from 4 px to 8 px on hover, supports track jump-click and thumb dragging via `SetCapture`.

---

## 8. Key Sequence Flows

### 8.1 Instant Search
```mermaid
sequenceDiagram
    participant U as User
    participant W as MenuWindow
    participant S as MenuState
    participant Worker as Search Worker
    participant R as MenuRenderer

    U->>W: Type query (EN_CHANGE)
    W->>S: TriggerSearch() (15 ms timer)
    S->>Worker: g_pendingSearchQuery + gen++, notify_one
    Worker->>Worker: Copy shared_ptr<IndexSnapshot>
    Worker->>Worker: Score pinned + installed + userFiles (check gen)
    Worker->>Worker: Sort results
    Worker->>W: PostMessageW(WM_APP_SEARCH_COMPLETE, gen, payload)
    W->>W: Verify gen == g_searchGeneration
    W->>R: WM_PAINT -> DrawTableList(visible rows)
```

### 8.2 `Win` Key Interception & Menu Open
```mermaid
sequenceDiagram
    participant K as Keyboard
    participant H as Hook Thread
    participant W as MenuWindow
    participant OS as StartMenuExperienceHost

    K->>H: LWin DOWN
    H-->>K: Block (return 1)
    K->>H: LWin UP (no combo key)
    H->>OS: Inject 0xE8 (suppress shell Start reaction)
    H->>W: PostMessageW(WM_APP_TOGGLE_MENU)
    W->>OS: DismissNativeShellOverlays()
    W->>W: ReloadPinnedData(), compute anchor from taskbar
    W->>W: Animate (alpha 0→255, offset→0 over 190 ms)
```

---

## 9. `config.ini` Schema

```ini
[Settings]
Language=auto                       ; auto | ru | en
Tabs=pinned,folders,tab_123456      ; tab order
FooterButtons=pss,downloads,explorer,settings,power

[Tab_pinned]
Name=Pinned
Section=Apps
IsFolder=0
Visible=1

[Apps]
MyApp=C:\Path\To\app.exe

[Folders]
Downloads=C:\Users\User\Downloads

[Tab_tab_123456]
Name=Tools
Section=TabItems_tab_123456
IsFolder=0
Visible=1

[TabItems_tab_123456]
Notepad=C:\Windows\notepad.exe

[Footer_pss]
Label=PSS
Glyph=
Command=wt.exe powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "irm https://gitlab.com/perdanga/perdanga-software-solutions/raw/main/PSS.ps1 | iex"
Admin=1
Visible=1
Accent=0
```

---

## 10. Build, Packaging & Self-Check

- **`build.bat`:**
  1. Locates `cl.exe` (via `vswhere.exe` and `vcvars64.bat` if not in `PATH`).
  2. Stops running `Perdanga11.exe` and `Perdanga11_Setup.exe`.
  3. Compiles `src\resource.rc` → `build\resource.res`.
  4. Compiles `src\main.cpp` → `bin\Perdanga11.exe`.
  5. Generates `assets\logo\logo_small.bmp` (55×55) and `assets\logo\wizard_banner.bmp` (164×314) from `assets\logo\perdanga11.png`.
  6. Builds `dist\Perdanga11_Setup.exe` from `installer\setup.iss` if Inno Setup 6 is installed.
  7. Launches `bin\Perdanga11.exe`.
- **`installer/setup.iss`:** installs `Perdanga11.exe`, icons, and logo; optionally creates a desktop shortcut and enables autostart (`HKCU\...\Run`, `StartupDelayInMSec=0`, Startup shortcut). Kills any running instance via `taskkill.exe` on install/uninstall.
- **`tests/self_check.cpp`:** verifies `FastChar` thread safety, long env var expansion (`> MAX_PATH`), custom tab save/migration without ghost tiles, `ClampMenuPosition`, icon caching, `[Footer_pss]` preservation, remote admin script confirmation, directory skip filters, and layout-converted search scoring.
