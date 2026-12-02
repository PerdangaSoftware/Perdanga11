# Аудит проекта Perdanga11

- **Дата:** 2026-05-13
- **Область:** полный аудит репозитория `PerdangaSoftware/Perdanga11` (локальная копия в рабочем пространстве)
- **Тип:** жёсткий критический технический аудит
- **Базис:** исходный код `src/`, `installer/`, `build.bat`, конфигурация, ресурсы, структура репозитория

## Краткий вердикт

Проект решает понятную пользовательскую задачу и имеет рабочий прототип с богатым UI. Но текущее состояние кода **не соответствует уровню безопасного и сопровождаемого desktop-приложения**, которое интегрируется в оболочку Windows, ставит глобальные хуки, читает/пишет реестр, индексирует файловую систему и запускает внешние цели.

Главные проблемы: небезопасная модель выполнения/интеграции с оболочкой, гонки данных и небезопасная многопоточность, утечки/некорректное управление ресурсами, хрупкая Win32/GDI+ реализация, отсутствие инженерных guardrails (тесты, CI, статический анализ, предупреждения компилятора, DPI/манифест, threat model).

**Рекомендация:** не считать текущую кодовую базу production-ready. Перед добавлением новых фич нужен цикл стабилизации: безопасность, корректность concurrency, управление ресурсами, архитектурное разделение, build/test hygiene.

## Масштаб проверки

Проверены файлы:

- `src/main.cpp` — вход, single-instance, tray, GDI+/COM init.
- `src/MenuWindow.hpp` — окно, message loop, UI events, drag/scroll/search, часть hook callbacks.
- `src/MenuState.hpp` — состояние, поиск, анимация, pin/unpin, индексные операции.
- `src/Config.hpp` — конфиг INI, язык/тема, автозапуск, shell integration, tabs, загрузка pinned items.
- `src/AppIndexer.hpp` — индексирование приложений/дисков, icon cache, scoring, shortcut resolution.
- `src/Hooks.hpp` — low-level keyboard/mouse hooks, UIA, watcher, taskbar/start detection.
- `src/MenuRenderer.hpp` — GDI+ отрисовка.
- `src/MenuInteraction.hpp` — контекстные меню, диалоги, power actions, shell execution.
- `build.bat`, `installer/installer.cpp`, `installer/setup.iss`, `src/resource.*`, `README.md`, `bin/config.ini`.

Проверка выполнялась статическим аудитом кода и точечными grep-проверками. Runtime-тесты/сборка/ASan/WinDbg не запускались в рамках этого аудита.

## Сводка по серьёзности

| Серьёзность | Кол-во | Суть |
|---:|---:|---|
| Critical | 4 | Выполнение произвольных команд/целей, глобальный перехват ввода, небезопасная shell integration, принудительное завершение процессов |
| High | 8 | Data races, detach-thread storm, утечки/невалидные GDI ресурсы, отсутствие DPI/manifest, опасная работа с реестром/файлами |
| Medium | 10 | Ошибки обработки ошибок, UX/доступность, производительность, хрупкая Win32 логика |
| Low | 7 | Поддерживаемость, стиль, build hygiene, документация |

---

## Критические находки

### C1. Произвольное выполнение пользовательского ввода через `ShellExecuteW`

**Серьёзность:** Critical  
**Доказательство:** `src/MenuState.hpp:597-603`

```cpp
wchar_t query[256];
GetWindowTextW(hWnd, query, 256);
if (query[0] != L'\0') {
    ShellExecuteW(nullptr, L"open", query, nullptr, nullptr, SW_SHOWNORMAL);
    CloseImmediately();
}
```

**Проблема:** если поиск не дал результатов, нажатие Enter запускает содержимое строки поиска как shell target. Это не "поиск", это execution surface. Пользователь/скрипт/вставленный текст может запустить команду, URL, путь, protocol handler, документ с опасным обработчиком.

**Риск:** неожиданный запуск произвольных целей; social engineering; опасные protocol handlers; сложная для пользователя модель доверия.

**Рекомендация:** убрать неявный execute-by-default. Если нужна функция "Run", сделать явный режим/префикс (`>`, `run:`), подтверждение или whitelist схем/типов. Никогда не выполнять произвольный текст молча.

### C2. Запуск pinned/app target без валидации и с произвольными arguments

**Серьёзность:** Critical  
**Доказательство:** `src/MenuInteraction.hpp:96-108`

```cpp
Hooks::DismissNativeShellOverlays();
ShellExecuteW(nullptr, asAdmin ? L"runas" : L"open", item.target.c_str(), item.arguments.c_str(), nullptr, SW_SHOWNORMAL);
```

**Проблема:** `target` и `arguments` приходят из конфигурации/пользовательского pin/shortcut resolution. Нет проверки схемы, существования, допустимого типа, workspace trust, ограничений на `runas`, предупреждения о небезопасных расширениях/handlers. `asAdmin` повышает ущерб.

**Риск:** выполнение нежелательных программ; escalation prompts; persistence через модификацию `config.ini`; abuse через shell extensions/контекстное меню.

**Рекомендация:** ввести модель доверия для launch targets: разрешённые типы (exe/lnk/folder/known shell URI), нормализация, проверка существования, отдельное подтверждение для `runas`, запрет опасных/неожиданных схем, логирование источника pin.

### C3. Глобальный low-level keyboard hook перехватывает Win key и инжектирует ввод

**Серьёзность:** Critical  
**Доказательство:** `src/Hooks.hpp:343-386`

**Проблема:** приложение ставит `WH_KEYBOARD_LL` и перехватывает `VK_LWIN/VK_RWIN`, подавляет оригинальное событие, затем синтезирует `keybd_event`. Это системно-инвазивное поведение:

- влияет на все приложения, не только на taskbar/start;
- может конфликтовать с accessibility, IME, gaming overlays, security software, remote sessions;
- использует устаревший `keybd_event` вместо `SendInput`;
- может ломать сочетания Win+X при ошибках тайминга/состояния;
- создаёт риск "залипания" состояния `g_winKeyDown/g_winCombinationPressed`.

**Риск:** деградация UX всей системы, ложные срабатывания AV/EDR, непредсказуемое поведение клавиатуры, трудные для воспроизведения баги.

**Рекомендация:** минимизировать перехват: использовать менее инвазивные механизмы там, где возможно; если hook неизбежен, документировать, ограничить область, добавить watchdog/failsafe, переключиться на `SendInput`, покрыть teardown/failure scenarios, сделать опцию отключения.

### C4. Инсталлятор/апп используют принудительное завершение процесса

**Серьёзность:** Critical  
**Доказательство:** `installer/installer.cpp:75-95,137,217`; `build.bat:39-40`

**Проблема:** `TerminateExistingProcess` обходит все процессы с совпадающим именем и делает `TerminateProcess`. `build.bat` делает `taskkill /f /im Perdanga11.exe`. Нет проверки владельца, пути, PID, graceful shutdown, сохранения состояния.

**Риск:** завершение чужого процесса с тем же именем; потеря данных; порча config/кэша; нестабильное обновление.

**Рекомендация:** graceful shutdown по window message/named event; проверять путь бинаря процесса; использовать installer mutex/upgrade code; `TerminateProcess` только как последний fallback с явным предупреждением.

---

## Высокие находки

### H1. Гонки данных в hook/watcher/shared state

**Серьёзность:** High  
**Доказательства:** `src/Hooks.hpp:20-24,35-38`; `src/Hooks.hpp:1066-1106` (MenuWindow.hpp), `src/Hooks.hpp:1028-1060`.

**Проблема:** `g_lastSearchItemName` (`std::wstring`) и `g_lastSearchItemTick` пишутся/читаются из разных потоков без синхронизации: low-level mouse hook, watcher thread, UI thread. Это data race/UB по C++ memory model.

Также `g_isIndexingComplete` в `Config` — обычный `bool` с межпоточным доступом (`Config.hpp:109`, запись в `AppIndexer.hpp:857,871`).

**Рекомендация:** сделать shared flags `std::atomic<bool>`; строки/структуры защищать mutex или использовать lock-free snapshot/atomic shared_ptr + copy.

### H2. Потоковый storm: `std::thread(...).detach()` на каждое событие

**Серьёзность:** High  
**Доказательства:** `src/main.cpp:190-192`; `src/MenuState.hpp:903`; `src/MenuWindow.hpp:1072,1091`; `src/AppIndexer.hpp:881`.

**Проблема:** поиск запускает detached thread на каждый debounced запрос. Mouse hook создаёт detached threads на WM_RBUTTONUP/WM_LBUTTONUP в search/start UIA path. Detached threads нельзя контролировать, отменять, ограничивать, ждать при shutdown.

**Риск:** взрыв числа потоков при быстром вводе/кликах; гонки на shutdown; использование освобождённых ресурсов; сложные крэши.

**Рекомендация:** единый background worker/queue с generation token; UIA операции — через ограниченную очередь; на shutdown — join/cancel.

### H3. Тяжёлая работа под `g_indexMutex`, включая Shell/Icon extraction

**Серьёзность:** High  
**Доказательства:** `src/MenuState.hpp:676-684`; `src/Config.hpp:789-838`; `src/AppIndexer.hpp:287-335`.

**Проблема:** `ReloadPinnedData()` берёт `Config::g_indexMutex` и внутри загружает tab items, вызывает `GetFileAttributesExW`, `ResolveAppPath`, `ExtractCleanIcon`, Shell/COM-related icon extraction. Это блокирует UI/поиск и создаёт риск deadlock/priority inversion при COM STA.

**Рекомендация:** под lock только копировать/подменять snapshot; IO/icon resolve делать вне lock; кэшировать метаданные; обновлять UI по готовому snapshot.

### H4. Некорректное управление clipboard memory

**Серьёзность:** High  
**Доказательство:** `src/MenuInteraction.hpp:110-124`

**Проблема:** при успехе `SetClipboardData` владельцем памяти становится система, освобождать `GlobalFree` нельзя. Но если `SetClipboardData` вернул NULL, код не освобождает `hMem` — утечка. Также нет проверки `GlobalUnlock`/ошибок `EmptyClipboard`.

**Рекомендация:** стандартный паттерн: lock/copy/unlock; `if (!SetClipboardData(...)) GlobalFree(hMem);`.

### H5. Theme brushes в `WM_CTLCOLOREDIT/CTLCOLORSTATIC` создаются один раз и не обновляются

**Серьёзность:** High  
**Доказательство:** `src/MenuWindow.hpp:150-159`

```cpp
static HBRUSH hbrDark = CreateSolidBrush(RGB(34, 34, 34));
static HBRUSH hbrLight = CreateSolidBrush(RGB(255, 255, 255));
return (LRESULT)(isDark ? hbrDark : hbrLight);
```

**Проблема:** кисти статические, не пересоздаются при смене темы. Цвета могут разойтись с текущей темой; объектный lifecycle не управляется. Мелкая GDI утечка на процесс допустима, но визуальная некорректность и грязное владение — нет.

**Рекомендация:** пересоздавать при theme change или хранить в state и освобождать в WM_DESTROY.

### H6. DPI/manifest отсутствуют — layout почти весь в пикселях

**Серьёзность:** High  
**Доказательства:** фиксированные размеры/координаты по всему `MenuWindow.hpp`, `MenuState.hpp`, `MenuRenderer.hpp`; нет manifest в `src/resource.rc`, нет `SetProcessDpiAwarenessContext`.

**Проблема:** UI рассчитан на фиксированные пиксели (740x720, 32px icons, хардкод rect). На 125/150/200% DPI возможны размытие, обрезание, неверные hit-test области, некорректное позиционирование возле taskbar.

**Рекомендация:** включить Per-Monitor DPI awareness (manifest или API), перевести layout на DPI-scaled metrics, тестировать 100/125/150/200%.

### H7. `SetProcessWorkingSetSize(-1,-1)` как "оптимизация памяти"

**Серьёзность:** High  
**Доказательства:** `src/MenuState.hpp:281`, `src/MenuState.hpp:783`, `src/AppIndexer.hpp:874`.

**Проблема:** принудительный trim working set выбрасывает страницы процесса, вызывая page faults при следующем использовании. Это не освобождение памяти "правильно", а ухудшение отзывчивости и маскировка реального потребления.

**Рекомендация:** удалить. Если есть реальная проблема памяти — профилировать аллокации, icon cache, индекс, GDI objects, lifecycle snapshots.

### H8. Shell integration пишет в HKCU и удаляет ключи по шаблону

**Серьёзность:** High  
**Доказательства:** `src/Config.hpp:351-442`, `installer/installer.cpp:164-190`.

**Проблема:** `RegisterShellContextMenu()` при каждом старте (`main.cpp:190-192`) сканирует shell keys и удаляет subtree по паттерну `perdanga11*` / `pintoperdanga11`. Это агрессивно и может затронуть чужие/будущие ключи с похожим префиксом. Ошибки реестра игнорируются.

**Риск:** повреждение пользовательских shell extensions; лишние записи в реестр на каждый запуск; трудно диагностировать.

**Рекомендация:** удалять только явно известные ключи; не запускать регистрацию при каждом старте без проверки версии/состояния; логировать ошибки; иметь idempotent install/repair/uninstall.

---

## Средние находки

### M1. Отсутствует проверка ошибок COM/GDI+/Win32 во многих критических путях

**Серьёзность:** Medium  
**Доказательства:** `main.cpp:184-188,194-214`; `MenuRenderer.hpp:19-97`; `Hooks.hpp`.

**Проблема:** `CoInitializeEx`, `GdiplusStartup`, `CreateWindowExW`, `RegisterClassExW`, `Shell_NotifyIconW`, `SetWindowsHookExW` проверяются частично или не проверяются. При сбое приложение может продолжить в полусломанном состоянии.

**Рекомендация:** централизованный startup/shutdown с проверками и rollback.

### M2. `FindWindowW` + `PostMessage` для single-instance/pin не проверяют владельца окна

**Серьёзность:** Medium  
**Доказательство:** `main.cpp:165-170,176-179`.

**Проблема:** любое окно с классом `Perdanga11WindowClass` может получить сообщения. Это слабая доверенная граница; другой процесс может подменить окно.

**Рекомендация:** проверять PID/процесс, использовать named pipe/WM_COPYDATA с проверкой, или signed IPC.

### M3. Индексация всех дисков без ограничений и без backpressure

**Серьёзность:** Medium  
**Доказательство:** `src/AppIndexer.hpp:706-726,576-704`.

**Проблема:** `ScanAllDrivesAndUserFiles` обходит фиксированные/съёмные диски, резервирует 262k элементов, рекурсирует до глубины 32. Нет лимита по времени, числу файлов, размеру памяти, исключений, отмены, уважения к сетевым/медленным носителям, noindex attributes.

**Риск:** высокий CPU/IO, рост памяти, долгий первый запуск, плохой UX на больших дисках.

**Рекомендация:** индексировать по allowlist/known locations; лимиты; incremental indexing; отмена; фоновые приоритеты; persistent index.

### M4. Поиск создаёт лишние аллокации и сортирует полный массив результатов

**Серьёзность:** Medium  
**Доказательство:** `src/MenuState.hpp:748-904`, `src/AppIndexer.hpp:926-1097`.

**Проблема:** при каждом поиске копируются pinned/installed данные, создаются строки, результаты сортируются целиком. Для больших индексов это будет дорого. Debounce 15ms слишком агрессивен.

**Рекомендация:** top-K heap, нормализация строк заранее, debounce 50-150ms, отменяемый worker, ограничение результата.

### M5. `Config` пишет INI через `WritePrivateProfileStringW` на каждое изменение

**Серьёзность:** Medium  
**Доказательство:** `src/Config.hpp:227-232,324-563,688-756`.

**Проблема:** INI API удобен, но медленен, имеет legacy semantics, плохо подходит для частых обновлений и атомарности. `SaveAllTabItemsOrder` удаляет секцию и записывает все элементы — при сбое/краше возможна потеря секции.

**Рекомендация:** сериализовать в JSON/TOML с atomic write (temp + replace), или хотя бы писать через буфер и backup.

### M6. Отсутствие манифеста, Common Controls v6, DPI, ASLR/CFG явной конфигурации

**Серьёзность:** Medium  
**Доказательства:** `src/resource.rc`, `build.bat:54`.

**Проблема:** нет side-by-side manifest. Нет явных `/guard:cf`, `/DYNAMICBASE`, `/NXCOMPAT`, `/HIGHENTROPYVA` настроек в build script (часть может быть дефолтом линкера, но это не зафиксировано). Нет DPI awareness.

**Рекомендация:** добавить manifest; зафиксировать security linker flags; включить `/W4 /permissive- /external:W0` по возможности.

### M7. UIA/COM логика в hook контекстах хрупкая

**Серьёзность:** Medium  
**Доказательства:** `src/Hooks.hpp:461-544,209-342`.

**Проблема:** UI Automation вызывается из hook-related/thread contexts. `SetThreadDesktop` в `GetSearchElementAtPoint` меняет desktop потока; UIA объекты создаются/освобождаются ad hoc; ошибки COM часто игнорируются. Hook callbacks должны быть максимально лёгкими.

**Рекомендация:** выносить UIA в отдельный STA worker с очередью; hook callback только ставит событие.

### M8. Неполная обработка ошибок при работе с файлами/реестром/окнами

**Серьёзность:** Medium  
**Доказательства:** повсеместно: `RegOpenKeyExW`, `WritePrivateProfileStringW`, `ShellExecuteW`, `CreateWindowExW`, `SetWindowLongPtrW`.

**Проблема:** большинство возвратов не проверяется. Пользователь не получает диагностику, а приложение молча деградирует.

**Рекомендация:** минимальный logging layer (OutputDebugString/ETW/file log) и проверка критических API.

### M9. Локализация и строки захардкожены hex-escape литералами

**Серьёзность:** Medium  
**Доказательства:** `main.cpp`, `MenuWindow.hpp`, `MenuState.hpp`, `MenuInteraction.hpp`, и др.

**Проблема:** строки вида `L"\x041F..."` нечитаемы, трудно ревьюить, легко ошибиться, трудно расширять на другие языки.

**Рекомендация:** вынести строки в ресурсы/таблицу локализации; использовать UTF-8/Unicode literals в читаемом виде.

### M10. Отсутствуют тесты, CI, статический анализ, форматирование, sanitizers

**Серьёзность:** Medium  
**Доказательства:** структура репозитория, отсутствие `.github/workflows`, тестов, clang-tidy/cppcheck конфигов.

**Проблема:** регрессии в таком типе приложения неизбежны. Нет минимального quality gate.

**Рекомендация:** добавить CI (build x64, warnings, clang-tidy, cppcheck, CodeQL, unit tests для config/search/indexer logic).

---

## Низкие/архитектурные находки

### L1. Монолитная header-only архитектура со статическим глобальным состоянием

**Серьёзность:** Low/Architectural  
**Доказательства:** все классы в `src/*.hpp` со `static inline` состоянием.

**Проблема:** сложно тестировать, мокать, контролировать lifetime, изолировать ошибки. Любая новая фича повышает связность.

**Рекомендация:** выделить слои: `Core` (config/index/search), `ShellIntegration` (hooks/registry/start), `UI` (Win32/GDI), `Platform` (COM/WinAPI wrappers).

### L2. Циклические зависимости и "include в конце файла"

**Серьёзность:** Low  
**Доказательство:** `Config.hpp:775-789` включает `AppIndexer.hpp` внизу и определяет методы после.

**Проблема:** признак хрупкой компоновки заголовков.

**Рекомендация:** разнести декларации/определения, ввести явные интерфейсы.

### L3. Дублирование логики форматирования/разрешения путей

**Серьёзность:** Low  
**Доказательства:** форматирование размера/даты в `Config.hpp`, `MenuState.hpp`, `MenuRenderer.hpp`.

**Проблема:** дублирование увеличивает риск расхождений.

**Рекомендация:** единый utility слой.

### L4. `build.bat` использует конфликтующие флаги и авто-запуск результата

**Серьёзность:** Low  
**Доказательства:** `build.bat:54,113`.

**Проблема:** `/O2 /Os` противоречивы; после сборки автоматически запускается `bin\Perdanga11.exe`, что неудобно для CI/автоматизации.

**Рекомендация:** явный профиль Debug/Release, убрать автозапуск по умолчанию или сделать флаг.

### L5. В репозитории лежат артефакты сборки/бинарники

**Серьёзность:** Low  
**Доказательства:** `bin/`, `build/`, `assets/logo/*.bmp` генерируемые, возможно бинарные payloads.

**Проблема:** шум в git, риск устаревших артефактов, сложнее ревью.

**Рекомендация:** перенести артефакты в release assets; добавить `.gitignore` для build outputs, если не нужны намеренно.

### L6. Нет threat model для shell-integration приложения

**Серьёзность:** Low/Process  
**Проблема:** приложение фактически модифицирует поведение оболочки Windows (hooks, start menu interception, context menu, autostart). Для такого класса нужен явный security model.

**Рекомендация:** описать trust boundaries, attack surface, supported scenarios, rollback strategy.

### L7. Нет лицензий/атрибуции для сторонних ожидаемых инструментов и ограничений Windows API

**Серьёзность:** Low  
**Проблема:** README описывает продукт, но нет SECURITY.md, CONTRIBUTING.md, threat model, privacy note (индексация файлов, чтение реестра, hooks).

**Рекомендация:** добавить базовые документы: `SECURITY.md`, `CONTRIBUTING.md`, `docs/architecture.md`, privacy note.

---

## Положительные наблюдения

Чтобы аудит был честным, важно зафиксировать и сильные стороны:

- Нет сторонних runtime-зависимостей; простой deployment.
- Есть попытка оптимизировать поиск (snapshot, generation token, compact file items).
- Есть базовая поддержка dark/light theme и локализации RU/EN.
- Используются `swprintf_s`, `wcscpy_s`, `memcpy` с размером в некоторых местах — лучше, чем небезопасные C-функции.
- Есть debounce для поиска и таймеры для hover/animation.

Это не компенсирует критические проблемы, но даёт основу для стабилизации.

## Приоритизированный план remediation

### Фаза 0 — немедленно (без новых фич)

1. Убрать/ограничить `ShellExecuteW` на произвольном поисковом запросе.
2. Ввести безопасную политику launch targets и подтверждение для `runas`.
3. Убрать `TerminateProcess`/`taskkill /f` из нормального потока; добавить graceful shutdown.
4. Исправить data races: `std::atomic`, mutex/queue для shared strings.
5. Заменить detach-thread storm на worker queue.

### Фаза 1 — стабилизация

1. Вынести тяжёлую работу из `g_indexMutex`.
2. Исправить clipboard/GDI/theme resource management.
3. Добавить DPI awareness + manifest.
4. Удалить `SetProcessWorkingSetSize(-1,-1)`.
5. Нормализовать обработку ошибок и логирование.

### Фаза 2 — инженерная гигиена

1. Включить `/W4 /permissive-` (или разумный набор предупреждений), `/guard:cf`, фиксированные linker security flags.
2. Добавить clang-tidy/cppcheck/CodeQL.
3. Добавить smoke tests, unit tests для pure logic, CI build.
4. Разбить монолитные headers на модули.

### Фаза 3 — архитектура

1. Разделить ShellIntegration/UI/Core.
2. Перейти на atomic config writes/structured config.
3. Пересмотреть indexing scope и сделать incremental/cancellable indexer.
4. Документировать threat model и privacy.

## Предлагаемая структура директории аудитов

```text
audits/
  README.md
  2026-05-13-full-audit.md
  YYYY-MM-DD-<topic>-audit.md
  templates/
    audit-template.md
```

Рекомендуется добавлять в каждый следующий аудит: дату, область, метод, findings, evidence, статус remediation.

## Ограничения аудита

- Статический обзор, без динамической верификации.
- Не проверялись реальные поведение на разных сборках Windows 11, DPI, multi-monitor, RTL, accessibility, antivirus.
- Не проводился fuzzing, ASan/UBSan, WinDbg crash analysis, threat modeling workshop.
- Некоторые выводы по безопасности основаны на кодовых паттернах и требуют runtime-подтверждения перед эксплуатационной оценкой.