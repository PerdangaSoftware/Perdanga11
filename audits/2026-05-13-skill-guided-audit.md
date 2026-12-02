# Skill-guided аудит Perdanga11

- **Дата:** 2026-05-13
- **Область:** полный аудит репозитория (все исходники в `src/`, `installer/`, `build.bat`, конфиг/ресурсы)
- **Метод:** статический аудит с явным применением установленных скиллов
- **Использованные скиллы:** `find-bugs`, `code-review`, `static-analysis`, `concurrency-debugging`, `memory-safe-c-cpp`; дополнительно учитывались `msvc-cl`, `modern-c-cpp-standards`, `verification-before-completion`
- **Ограничения:** сборка/тесты/ASan/clang-tidy/cppcheck/runtime не запускались; выводы основаны на чтении кода и точечных grep-проверках.

## 1. Scope / Pre-conclusion audit (по `find-bugs`)

### Файлы, просмотренные полностью

| Файл | Статус |
|---|---|
| `src/main.cpp` | прочитан полностью (234 строки) |
| `src/MenuWindow.hpp` | прочитан полностью (1192 строки) |
| `src/MenuState.hpp` | прочитан полностью (1083 строки) |
| `src/Config.hpp` | прочитан полностью (839 строк) |
| `src/AppIndexer.hpp` | прочитан полностью (1098 строк) |
| `src/Hooks.hpp` | прочитан полностью (652 строки) |
| `src/MenuRenderer.hpp` | прочитан полностью (967 строк) |
| `src/MenuInteraction.hpp` | прочитан полностью (524 строки) |
| `src/resource.h`, `src/resource.rc` | прочитаны полностью |
| `build.bat` | прочитан полностью |
| `installer/installer.cpp` | прочитан полностью (270 строк) |
| `installer/setup.iss`, `installer/installer.rc` | просмотрены выборочно/по структуре (не полный line-by-line разбор) |
| `bin/config.ini`, `README.md` | просмотрены выборочно |

### Attack surface map

| Поверхность | Где | Вход/доверие |
|---|---|---|
| Пользовательский ввод | Search edit (`MenuWindow.hpp`, `MenuState.hpp:529-610`) | произвольный текст, Enter запускает query |
| Конфиг/INI | `Config.hpp`, `bin/config.ini` | user-writable, влияет на targets/args/tabs |
| CLI args | `main.cpp:122-171` | `--pin <path>`, `--autostart` |
| Shell integration | `Config.hpp:351-442`, SendTo shortcut, registry | HKCU, shell verbs, `%1` |
| Глобальные хуки | `Hooks.hpp:343-386,1062-1192` | все keyboard/mouse события системы |
| UI Automation / shell windows | `Hooks.hpp:461-544,937-1060` | внешние окна Start/Search, UIA tree |
| Файловая система | `AppIndexer.hpp` scan all drives, `Config` load/save | имена файлов, пути, reparse points |
| Реестр | autostart, theme, shell verbs, uninstall | HKCU |
| Внешние процессы/команды | `ShellExecuteW`, `shutdown.exe`, `rundll32.exe`, `explorer.exe` | command execution / protocol handlers |
| Clipboard | `MenuInteraction.hpp:110-124` | запись пути в clipboard |
| IPC/окна | `FindWindowW` + `PostMessage` (`main.cpp:165-170,176-179`) | межпроцессные сообщения по window class |

### Security checklist (`find-bugs`)

| Проверка | Статус | Комментарий |
|---|---|---|
| Injection (command/path/registry) | **FAIL** | `ShellExecuteW` на query и target/args; shell verbs с `%1`; нет строгой валидации target |
| XSS | N/A | нет web/HTML rendering |
| Authentication | N/A | локальное desktop app |
| Authorization/IDOR | **FAIL/Concern** | нет проверки владельца окна при `FindWindowW`+`PostMessage`; trust boundary слабая |
| CSRF | N/A | нет web session |
| Race conditions / TOCTOU | **FAIL** | data races на shared state; TOCTOU на file/registry checks типичны для desktop, но критичнее races |
| Session | N/A | нет web session |
| Cryptography | N/A | крипто не используется; secrets не обрабатываются явно |
| Information disclosure | **Concern** | ошибки часто глотаются; UIA/search hooks наблюдают пользовательский ввод/окна |
| DoS / resource exhaustion | **FAIL** | detached thread storm, полный scan дисков, отсутствие лимитов поиска/индекса |
| Business logic / edge cases | **FAIL** | theme brush stale, clipboard leak on failure, Win key state, shutdown path, config corruption |

### Области, не проверенные полностью

- Реальное поведение на Windows 11 22H2/23H2/24H2+, multi-monitor, DPI 125-200%, RTL, accessibility.
- Поведение под AV/EDR из-за low-level hooks и `TerminateProcess`.
- Реальная эксплуатация shell/registry/protocol handler цепочек.
- `installer/setup.iss` line-by-line.
- Runtime memory/handle leaks (нужны UMDH/Debug CRT/Application Verifier).

## 2. Консолидированные находки

### F1. Произвольное выполнение поискового запроса

- **Severity:** Critical
- **Skills:** `find-bugs`, `code-review`, `memory-safe-c-cpp` (trust boundary)
- **File:Line:** `src/MenuState.hpp:597-603`
- **Evidence:** при пустом результате Enter берёт `query` и делает `ShellExecuteW(nullptr, L"open", query, ...)`.
- **Problem:** поисковая строка становится неявным command launcher.
- **Fix:** убрать неявный запуск; явный run-mode (`> cmd`), allowlist схем (`http/https/ms-settings/shell:` по политике), подтверждение для executable/script/protocol handler.
- **Reference:** CWE-78/CWE-646 (command/protocol handling), least privilege.

### F2. Невалидируемый запуск target/arguments, включая `runas`

- **Severity:** Critical
- **Skills:** `find-bugs`, `code-review`
- **File:Line:** `src/MenuInteraction.hpp:96-108`
- **Evidence:** `ShellExecuteW(nullptr, asAdmin ? L"runas" : L"open", item.target.c_str(), item.arguments.c_str(), ...)` без проверки типа/существования/доверия.
- **Problem:** config/pin может привести к запуску нежелательной цели; `runas` усиливает impact.
- **Fix:** нормализовать target; разрешить только ожидаемые типы; раздельная политика для exe/lnk/folder/URI; подтверждение `runas`; лог источника.

### F3. Инвазивный глобальный keyboard hook

- **Severity:** Critical
- **Skills:** `code-review`, `concurrency-debugging` (state), `find-bugs`
- **File:Line:** `src/Hooks.hpp:343-386`, install `555-556`
- **Evidence:** перехват `VK_LWIN/VK_RWIN`, подавление, `keybd_event` reinject, состояние `g_winKeyDown/g_winCombinationPressed`.
- **Problem:** системный side effect, риск залипания/конфликтов с IME/accessibility/AV.
- **Fix:** минимизировать hook; использовать `SendInput`; failsafe reset; опция отключения; рассмотреть alternative integration.

### F4. Принудительное убийство процессов по имени

- **Severity:** Critical
- **Skills:** `find-bugs`, `code-review`
- **File:Line:** `installer/installer.cpp:75-95,137,217`; `build.bat:39-40`
- **Evidence:** `CreateToolhelp32Snapshot` + `TerminateProcess` по `pe.szExeFile`; `taskkill /f`.
- **Problem:** можно убить чужой одноимённый процесс; нет graceful shutdown.
- **Fix:** закрытие по собственному PID/path/window message; fallback kill только после timeout и проверки image path.

### F5. Data races на shared state

- **Severity:** High
- **Skills:** `concurrency-debugging`, `find-bugs`, `code-review`
- **File:Line:** `src/Hooks.hpp:20-24,32-33`; `src/MenuWindow.hpp:1046-1104`; `src/Config.hpp:109`; `src/AppIndexer.hpp:857,871`
- **Evidence:** `g_lastSearchItemName` (`std::wstring`) читается/пишется из hook/watcher/UI потоков без sync; `g_isIndexingComplete` — обычный bool.
- **Problem:** C++ data race = undefined behavior, возможны крэши/повреждение памяти.
- **Fix:** `std::atomic<bool>` для флагов; для name/tick — `std::mutex` + copy, или `std::atomic<std::shared_ptr<std::wstring>>`; не писать std::wstring из hook callback.

### F6. Detached thread storm / неконтролируемый lifecycle

- **Severity:** High
- **Skills:** `concurrency-debugging`, `code-review`, `find-bugs`
- **File:Line:** `main.cpp:190-192`; `MenuState.hpp:792,903`; `MenuWindow.hpp:1072,1079,1091,1104`; `AppIndexer.hpp:812,881`
- **Evidence:** `std::thread(...).detach()` на регистрацию, каждый поиск, mouse hook события, indexing.
- **Problem:** нет отмены, join, backpressure; shutdown может освободить ресурсы раньше завершения потоков.
- **Fix:** один worker thread/queue + generation token; для UIA — bounded queue; `jthread`/stop_token или явный shutdown.

### F7. Тяжёлая работа под `g_indexMutex`

- **Severity:** High
- **Skills:** `concurrency-debugging`, `code-review`
- **File:Line:** `src/MenuState.hpp:676-684`, `src/Config.hpp:789-838`
- **Evidence:** под lock: чтение INI секций, `GetFileAttributes*`, `ResolveAppPath`, `ExtractCleanIcon`.
- **Problem:** блокирует UI/поиск; icon extraction может тянуть COM/Shell; повышает latency и deadlock risk.
- **Fix:** lock только на snapshot swap/copy; IO/icon resolve вне lock.

### F8. Clipboard memory leak on `SetClipboardData` failure

- **Severity:** High
- **Skills:** `find-bugs`, `memory-safe-c-cpp`
- **File:Line:** `src/MenuInteraction.hpp:110-124`
- **Evidence:** `GlobalAlloc`/`GlobalLock`/`memcpy`/`GlobalUnlock`/`SetClipboardData`; при `SetClipboardData` failure нет `GlobalFree(hMem)`.
- **Problem:** утечка global memory при ошибке clipboard.
- **Fix:** `if (SetClipboardData(CF_UNICODETEXT, hMem) == NULL) GlobalFree(hMem);` учитывать, что после успеха владение у системы.

### F9. Stale theme GDI brushes / слабый resource lifecycle

- **Severity:** High
- **Skills:** `code-review`, `static-analysis`
- **File:Line:** `src/MenuWindow.hpp:150-159`
- **Evidence:** `static HBRUSH hbrDark/hbrLight` создаются один раз и никогда не обновляются/освобождаются.
- **Problem:** неправильные цвета после смены темы; грязный lifecycle.
- **Fix:** хранить brushes в state, пересоздавать при theme change, удалять в destroy.

### F10. Нет DPI awareness/manifest и фиксированный pixel layout

- **Severity:** High
- **Skills:** `msvc-cl` (Win32 app hygiene), `code-review`
- **File:Line:** `src/resource.rc`, layout constants in `MenuState.hpp:61-83`, rendering in `MenuRenderer.hpp`.
- **Evidence:** нет manifest; размеры/координаты хардкодом.
- **Problem:** blur/обрезание/hit-test ошибки на HiDPI.
- **Fix:** Per-Monitor V2 DPI manifest/API, DPI-scaled metrics, тест матрица DPI.

### F11. `SetProcessWorkingSetSize(-1,-1)` как memory hack

- **Severity:** High
- **Skills:** `code-review`, `static-analysis`
- **File:Line:** `src/MenuState.hpp:281,783`; `src/AppIndexer.hpp:874`
- **Evidence:** принудительный trim working set в UI/search/index paths.
- **Problem:** ухудшает responsiveness, маскирует реальные утечки/рост.
- **Fix:** удалить; профилировать реальные аллокации.

### F12. Агрессивная shell integration / registry side effects

- **Severity:** High
- **Skills:** `find-bugs`, `code-review`
- **File:Line:** `src/Config.hpp:351-442`; `main.cpp:190-192`
- **Evidence:** при старте detached thread регистрирует context menu; удаляет ключи по шаблону `perdanga11*`.
- **Problem:** лишние изменения HKCU, риск удалить похожие ключи, плохая диагностируемость.
- **Fix:** idempotent registration only when needed; удалять только известные ключи; явный install/repair flow.

### F13. Отсутствие проверок ошибок критических Win32/COM/GDI+ вызовов

- **Severity:** Medium
- **Skills:** `code-review`, `static-analysis`, `msvc-cl`
- **File:Line:** `main.cpp:184-214`; `MenuWindow.hpp:920-934`; `Hooks.hpp:555-556,603-607`
- **Evidence:** `CoInitializeEx`, `GdiplusStartup`, `RegisterClassExW`, `CreateWindowExW`, `SetWindowsHookExW`, `Shell_NotifyIconW` не все проверяются.
- **Problem:** приложение может работать в частично неинициализированном состоянии.
- **Fix:** проверять HRESULT/BOOL/HANDLE, логировать `GetLastError`, делать rollback.

### F14. Индексация всех fixed/removable drives без ограничений

- **Severity:** Medium
- **Skills:** `code-review`, `find-bugs` (DoS)
- **File:Line:** `src/AppIndexer.hpp:706-726`
- **Evidence:** scan всех fixed/removable drives, reserve 262k/32k, depth 32.
- **Problem:** CPU/IO/memory нагрузка, плохой first-run UX.
- **Fix:** allowlist locations, лимиты, incremental index, cancellation, низкий приоритет.

### F15. Build hardening и quality gates отсутствуют

- **Severity:** Medium
- **Skills:** `static-analysis`, `memory-safe-c-cpp`, `msvc-cl`
- **File:Line:** `build.bat:54`
- **Evidence:** `/O2 /Os /EHsc /std:c++17 /utf-8`; нет `/W4`, `/permissive-`, `/analyze`, `/guard:cf`, `/DYNAMICBASE`, `/NXCOMPAT`, `/CETCOMPAT` (где применимо), ASan, clang-tidy, cppcheck, CI.
- **Problem:** дефекты и security hardening gaps не ловятся автоматически.
- **Fix:** добавить профили сборки и CI:

```bat
:: пример направления, не финальная строка
cl /W4 /permissive- /analyze /guard:cf /EHsc /std:c++17 /DYNAMICBASE /NXCOMPAT ...
```

Также добавить `clang-tidy` (с `compile_commands.json` или clang-cl), `cppcheck`, CodeQL.

### F16. Неконтролируемая доверенная граница `FindWindowW` + `PostMessage`

- **Severity:** Medium
- **Skills:** `find-bugs`, `code-review`
- **File:Line:** `main.cpp:165-170,176-179`
- **Evidence:** ищется окно по class name, отправляются `WM_APP_*` без проверки PID/path.
- **Problem:** spoofing window class другим процессом.
- **Fix:** проверять `GetWindowThreadProcessId`, сверять image path; или использовать более строгий IPC.

## 3. Вывод по скиллам

| Скилл | Что дал | Ключевой вклад |
|---|---|---|
| `find-bugs` | security checklist, attack surface, pre-conclusion discipline | подтвердил command injection/execution surface, DoS/resource risks, clipboard leak, trust boundary gaps |
| `code-review` | design/runtime/perf/test/long-term review | подсветил отсутствие проверок ошибок, плохой lifecycle потоков, отсутствие тестов/CI, архитектурный монолит |
| `static-analysis` | toolchain quality gates | зафиксировал отсутствие clang-tidy/cppcheck/scan-build/compile_commands/CI и слабые warning flags |
| `concurrency-debugging` | races/deadlock/happens-before lens | подтвердил UB data races, detached thread storm, lock contention, unsafe hook-state |
| `memory-safe-c-cpp` | hardening mindset | усилил рекомендации по trust boundaries, runtime hardening, безопасным Win32/CRT паттернам, CI sanitizers/analyzers |

## 4. Приоритет фикса

1. **P0:** F1, F2, F3, F4, F5, F6 — безопасность, UB, контроль процессов/потоков.
2. **P1:** F7, F8, F9, F10, F11, F12 — стабильность, ресурсы, UX/DPI, shell side effects.
3. **P2:** F13, F14, F15, F16 — hardening, observability, quality gates, IPC trust.

## 5. Verification note (`verification-before-completion`)

Этот аудит-проход **не содержит runtime verification evidence** (сборка не запускалась, тесты отсутствуют, сканеры не запускались). Перед закрытием remediation по любому пункту нужно приложить свежие доказательства: лог сборки, результаты clang-tidy/cppcheck/ASan, воспроизведение/невоспроизведение бага, тест-кейсы.

## 6. Статус remediation (начато 2026-05-13)

| Finding | Статус | Что сделано | Осталось |
|---|---|---|---|
| F1 Arbitrary search execute | **Mitigated** | Убран неявный `ShellExecuteW` по поисковому query; при отсутствии результатов — `MessageBeep`, меню остаётся открытым (`src/MenuState.hpp`) | Решить, нужен ли явный run-mode (`> ...`) с allowlist |
| F2 Unvalidated target/runas | **Partially mitigated** | Добавлены `IsAllowedLaunchTarget`, проверка существования/допустимых схем (`shell:`, `ms-`, `http/https`, существующий путь), подтверждение для `runas` (`src/MenuInteraction.hpp`) | Ужесточить policy для http/https/handlers, логирование источника, sandbox/trust model |
| F3 Global Win key hook | **Partially mitigated** | `keybd_event` заменён на `SendInput` в `Hooks.hpp`; поведение hook сохранено | Нужен runtime-тест на Win11/IME/accessibility; рассмотреть failsafe/опцию отключения/менее инвазивную интеграцию |
| F4 TerminateProcess/taskkill | **Partially mitigated** | `build.bat`: graceful `taskkill` без `/f`, ожидание, затем fallback `/f`. `installer/installer.cpp`: graceful close по PID, ожидание, fallback `TerminateProcess` только после проверки scope; без expectedDir требуется resolvable image path; с expectedDir допускается точный exe или путь внутри install dir | Логировать fallback kill; рассмотреть signed installer/update channel |
| F5 Data races | **Partially mitigated** | `g_isIndexingComplete` -> `std::atomic<bool>` (`Config.hpp`); `g_lastSearchItemName/Tick` защищены `g_searchItemMutex` (`Hooks.hpp`, `MenuWindow.hpp`) | Аудит остальных shared полей/hooks state; формализовать thread ownership |
| F6 Detached thread storm | **Partially mitigated** | Поиск переведён на один worker thread + generation token (`MenuState.hpp`), добавлен `StopSearchWorker` на WM_DESTROY. UIA hook lookups ограничены одним активным потоком через `g_searchLookupInProgress` (`Hooks.hpp`, `MenuWindow.hpp`). Indexing переведён на joinable `g_indexThread` с `g_stopIndexing` и `StopAsyncIndexing()` на shutdown (`AppIndexer.hpp`, `Config.hpp`, `MenuWindow.hpp`); `RegisterShellContextMenu` больше не запускается в detached thread (`main.cpp`) | Оставшиеся detached UIA handlers всё ещё создают short-lived threads при lookup; нужен bounded queue/worker |
| F16 Untrusted FindWindowW IPC | **Partially mitigated** | `main.cpp`: проверка, что найденное окно `Perdanga11WindowClass` принадлежит процессу с тем же image path | Рассмотреть более строгий IPC (named pipe / WM_COPYDATA с верификацией) |
| F8 Clipboard leak | **Fixed in code** | Добавлены проверки `EmptyClipboard/GlobalLock/SetClipboardData`; `GlobalFree` при ошибке (`MenuInteraction.hpp`) | Нужна runtime-проверка |
| F9 Stale theme brushes | **Fixed in code** | Brushes пересоздаются при смене темы (`MenuWindow.hpp`) | Нужна runtime-проверка theme switch |
| F11 Working set trim | **Fixed in code** | Удалены `SetProcessWorkingSetSize(-1,-1)` из `MenuState.hpp` и `AppIndexer.hpp` | Проверить профилирование памяти после реальной нагрузки |
| F12 Shell integration side effects | **Partially mitigated** | `RegisterShellContextMenu` теперь idempotent (skip если команда уже указывает на текущий exe), удаляет только известные legacy keys вместо всех `perdanga11*`; вызов перенесён из detached thread в синхронный после `CoInitializeEx` (`Config.hpp`, `main.cpp`) | Добавить явный repair/install flow и логирование ошибок реестра |
| F13 Error handling | **Partially mitigated** | `main.cpp`: проверки `CoInitializeEx`, `GdiplusStartup`, `MenuWindow::Create`, `Shell_NotifyIconW` с fail-fast/rollback. `MenuWindow::Create`: проверка `RegisterClassExW`/`CreateWindowExW` | Системный logging/GetLastError, audit всех Win32/COM call sites |
| F14 Indexing limits / DoS | **Partially mitigated** | Добавлен cap `kMaxIndexedItems=200000` в `AppIndexer` scan loops; добавлен `g_stopIndexing` для отмены при shutdown | Нужны ограничения по времени/отмене, исключения путей, incremental indexing, low-priority/background strategy |
| F15 Build hardening / quality gates | **Partially mitigated** | `build.bat`: добавлены `/W4 /permissive- /guard:cf` и линкер `/DYNAMICBASE /NXCOMPAT /GUARD:CF`, убран конфликт `/O2 /Os` | Добавить CI, clang-tidy/cppcheck/CodeQL, ASan, manifest/DPI, smoke tests; прогнать сборку в x64 Native Tools prompt |
## 7. Remediation update 2 (2026-05-13, �����������)

- **F13**: ��������� �������� ������������� � Hooks::HookThreadProc (COM init result, guarded CoUninitialize); startup � main.cpp ��� fail-fast � rollback. ��������: ��������� audit Win32/COM call sites + logging.
- **F15**: �������� src/app.manifest (asInvoker, supportedOS Win10+, UTF-8 activeCodePage, longPathAware, SegmentHeap, Common Controls v6) � ��������� �� src/resource.rc. DPI awareness ��������� �� ������������� � ���� �������, ����� �� ������ ������������� pixel-layout; ��������� ��������� DPI-pass.
- **F3**: ������� �������� (���������� WH_KEYBOARD_LL + keybd_event). ������� runtime-�������� �� Win11, IME, accessibility; �� ������� � ���� ������� ��-�� ����� ���������.
- **Build verification**: �� ����������� (cl.exe/msbuild.exe ����������� � PATH). ����� ������ uild.bat � x64 Native Tools Command Prompt for VS � �������� ����.

## 8. Remediation update 3 (2026-05-13, �����������)

- **F13**: ��������� �������� ������ SetWindowsHookExW, CreateThread, SetWinEventHook � Hooks; ShellExecuteW � ExecuteApp �������� failure ����� OutputDebugStringW.
- **F6/lifecycle safety**: UIA background handler ��������� IsWindow(g_hTargetWnd) ����� PostMessageW, ������ ���� post-destroy ���������.
- **F3**: ��-�������� open; ������ keybd_event �� SendInput � failsafe ������� runtime-��������.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 9. Remediation update 4 (2026-05-13, �����������)

- **F14/F6 responsiveness**: ScanDirectoryForShortcuts � ScanAppsFolder ��������� g_stopIndexing � ������, ����� shutdown/join ����������� �� ������� �� ������� �������������.
- **F13**: ������� �������� ������ � hook/install path; ��������� debug-����.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 10. Remediation update 5 (2026-05-13, �����������)

- **F15**: �������� ������� CI workflow .github/workflows/build.yml (windows-latest, MSVC x64, uild.bat, artifact upload). uild.bat ������ ���������� ����-������ exe � ��������� exit /b 0 � CI (%CI%==true).
- **Verification**: CI/workflow �� ���������� ��������; ������ �� ����������� ��-�� ���������� cl.exe � PATH.

## 11. Remediation update 6 (2026-05-13, �����������)

- **F3 (��������)**: keybd_event ������� �� SendInput helper � src/Hooks.hpp (Win key suppress/reinject, overlay dismiss). ������������ ����������� WH_KEYBOARD_LL �������; ��������� runtime-�������� �� Win11/IME/accessibility � ��������� failsafe/opt-out.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 12. Remediation update 7 (2026-05-13, �����������)

- **F15**: �������� .clang-tidy (baseline checks ��� bugprone/performance/readability), �������� CI workflow optional cppcheck �����; artifact �������� cppcheck-report.txt.
- **Docs/hygiene**: �������� SECURITY.md � ������� ��������� ������ � security notes.
- **Verification**: ��������� ������/clang-tidy/cppcheck �� ����������� (toolchain ����������� � PATH); CI �� ����������.

## 13. Remediation update 8 (2026-05-13, �����������)

- **F3**: keybd_event ��������� ����� �� src/Hooks.hpp, ������� �� SendInput helper (������� DismissNativeShellOverlays). ��������� ����������� hook ��-�������� ���������; ����� runtime-����.
- **F13**: ��������� ����������� ������ RegCreateKeyExW ��� ����������� shell context menu.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 14. Remediation update 9 (2026-05-13, �����������)

- **F13**: ��������� �������� ���������� ShellExecuteW ��� power fallbacks, OpenItemLocation, settings/explorer/downloads/config open (debug logging on failure).
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 15. Remediation update 10 (2026-05-13, �����������)

- **F11**: ����� ���������� SetProcessWorkingSetSize(-1,-1) � src/MenuWindow.hpp (WM_APP_SEARCH_COMPLETE path). ��������� �������� grep: ������� ������ ���.
- **Robustness**: �������� WM_ENDSESSION handler � MenuWindow ��� ������� ������� ��� ���������� ������.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 16. Remediation update 11 (2026-05-13, �����������)

- **F13**: ��������� null-checks/����������� ��� �������� search edit control � font � WM_CREATE; ExecuteAsyncSearch ���������� early ��� ���������� g_hSearchEdit.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 17. Remediation update 12 (2026-05-13, �����������)

- **Hygiene/F15**: �������� .gitignore ��� build outputs/IDE/OS ���������� (������������ tracked artifacts �� ���������).
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 18. Remediation update 13 (2026-05-13, �����������)

- **F13/F6 hardening**: Hooks::Install ������ idempotent (guard ��� ��� ���������� threads) � �������� failure �������� start watcher thread.
- **F5**: g_startWatcherRunning �������� �� std::atomic<bool> (cross-thread flag).
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 19. Remediation update 14 (2026-05-13, �����������)

- **F13**: ��������� ��������/���� ��� CreateFontW � SetWindowSubclass � WM_CREATE.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 20. Remediation update 15 (2026-05-13, �����������)

- **Cleanup/F13**: WM_DESTROY ������� SearchEditSubclass ����� RemoveWindowSubclass, �������� g_hSearchEdit/g_hFontSearch ����� cleanup.
- **Verification**: ������/����� �� ����������� (cl.exe ����������� � PATH).

## 21. Build verification (2026-05-13)

- **Environment**: ������ C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat (MSVC 19.44.35226 x64).
- **Command**: uild.bat � CI=true ����� vcvars64 environment; ���: uild-audit.log.
- **Result**: **SUCCESS** (EXITCODE=0), ������ in\Perdanga11.exe (875008 bytes, 2026-05-13 02:51:39).
- **Warnings**: C4100/C4244 � src/MenuRenderer.hpp (pre-existing/�� �����������; ��. uild-audit.log tail).
- **Not run**: GUI smoke test, unit tests (�����������), clang-tidy/cppcheck/ASan, CI workflow.
- **Conclusion**: ��������� �������������; runtime-��������� � warning cleanup ������� ��������� ��������.

## 22. Build verification 2 (2026-05-13)

- **Command**: uild.bat � CI=true ����� vcvars64 (MSVC 19.44.35226 x64), ��� uild-audit.log.
- **Result**: **SUCCESS** (EXITCODE=0), in\Perdanga11.exe ������.
- **Warnings**: ������� pre-existing C4100/C4244 � src/MenuRenderer.hpp (unused params -> (void)..., alpha cast -> static_cast<BYTE>).
- **Remaining verification gap**: GUI smoke test, runtime behavior, clang-tidy/cppcheck/ASan, CI run.

## 23. Remediation update 16 (2026-05-13, �����������)

- **F7 (��������)**: MenuState::ReloadPinnedData() ������ �������� tabs snapshot ��� g_indexMutex, ��������� items/icons ��� lock, ����� ����������� �� id ��� lock. ������� contention � ���� ������ ������ ��� mutex.
- **Build verification 3**: ������ ������� ���� EXITCODE=2 ��-�� Config::TabDefinition (��� �������� � ���������� scope ��� TabDefinition); ����������, ��������� ������ uild.bat � CI=true ����� vcvars64 � **SUCCESS, EXITCODE=0**, ��� warnings.

## 24. Remediation update 17 (2026-05-13, �����������)

- **F15**: �������� .github/workflows/codeql.yml ��� C++ CodeQL analysis �� windows-latest (build ����� uild.bat, CI=true).
- **Verification**: workflow �� ����������; ��������� ������ ���� �� ������������� ���� ����������.

## 25. Remediation update 18 (2026-05-13, �����������)

- **F15**: � uild.yml �������� optional MSVC /analyze step (continue-on-error) ��� ������� ����������� ��������.
- **Verification**: CI �� ����������.

## 26. Remediation update 19 (2026-05-13, �����������)

- **F13**: Config::RegisterShellContextMenu �������� failure ������ command value � �������� command key.
- **Build verification 4**: uild.bat (CI=true, vcvars64, MSVC 19.44.35226) � **SUCCESS, EXITCODE=0**, ��� warnings.

## 27. Status note (2026-05-13)

- **F6 queue**: ����������� ������ detached UIA lookups �� bounded worker queue; �������� �� runtime-������������, ����� �� ������� ��������� � hook/UIA path. ������� ������ � g_searchLookupInProgress (1 active lookup) + IsWindow guard.
- **Build**: ��������� �������� ����� ������ �������������� queue refactor � **SUCCESS, EXITCODE=0**.

## 28. Remediation update 20 - F3 Option 3 (hybrid, 2026-05-13)

- **Config**: ��������� g_interceptWinKey (default alse), IsInterceptWinKeyEnabled(), SetInterceptWinKey(), ��������/���������� Settings\InterceptWinKey � config.ini.
- **Hooks**: WH_KEYBOARD_LL ��������������� ������ ���� InterceptWinKey �������; �������� WM_APP_HOOK_SET_WINKEY ��� dynamic enable/disable �� hook thread; ��� disable ��������� hook � ������������ Win-key state.
- **Failsafe**: time-based reset lone Win state ����� 5000ms (g_winKeyDownTick).
- **UI/UX**: tray menu ����� "Intercept Win key (experimental)" � ��������������� ��� ���������; fallback hotkey Ctrl+Alt+Space (RegisterHotKey) ������ ��������.
- **Safety default**: Win key interception ��������� �� ���������.
- **Build verification 5**: uild.bat (CI=true, vcvars64, MSVC 19.44.35226) � **SUCCESS, EXITCODE=0**, ��� warnings.
- **Runtime verification**: �� ����������� (����� smoke test �� Win11: Win key on/off, Win+combos, IME/accessibility, Ctrl+Alt+Space fallback).
