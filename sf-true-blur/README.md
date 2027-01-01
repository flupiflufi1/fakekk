# SFTrueBlur — SAMPFUNCS плагин (`.sf`)

Нативный порт Lua-скрипта **SF True Blur** (MoonLoader/ImGui, DirectX9 true-blur)
в SAMPFUNCS-плагин на C++. Сборка — как в `NexaOilBot-SF`: TDM-GCC (`g++ -m32`)
плюс шимы SF API в `src/sf_shim.cpp` (резолв реальных экспортS `SAMPFUNCS.asi`
через `GetProcAddress`, без MSVC).

## Что умеет

- Даунсемплинг backbuffer + сепарабельный гауссов blur пиксельным шейдером
  (компилируется рантайм через `D3DXCompileShader` / `D3DCompile`, `ps_2_0`).
- Композиция размывания обратно в заданную область экрана с альфа-смешиванием.
- Обработка потери/сброса устройства (Reset).

От Lua-версии не перенесено: скругление/пайдинг панели, тинт стекла.
ImGui-меню с настройками добавлено (открывается Insert или `/sfblur_menu`).

## Меню

ImGui-меню (версия из `third_party/imgui`, MIT):
- **Insert** — открыть/закрыть меню, **Escape** — закрыть (или команда `/sfblur_menu`).
- Настройки: Enabled, Glass overlay, Downsample, Iterations, Alpha, Blur pixels, Radius, Depth, Fade steps, Edge alpha, Glass color, область blur (X/Y/W/H + Fullscreen), статус.
- Меню управляется с клавиатуры: **Tab** — переход между элементами, **стрелки** — изменение значений, **Enter/Space** — активация; мышь также опрашивается.
- Ввод игры никогда не блокируется плагином: ходить можно всегда, в том числе с открытым меню. WndProc-хук не используется — ввод опрашивается через `GetAsyncKeyState`/`GetCursorPos`.

## Команды чата

| Команда | Описание |
|---|---|
| `/sfblur` | включить/выключить blur |
| `/sfblurinfo` | статус (enabled, initialized, downsample, iterations, alpha, region, error) |
| `/sfblur_region <x> <y> <w> <h>` | область blur; `0 0 0 0` = весь экран |
| `/sfblur_params <downsample 2-8> <iterations 1-4> <alpha 0.05-1>` | настройки качества |
| `/sfblur_menu` | открыть/закрыть ImGui-меню |

## Требования для сборки

- `C:\TDM-GCC-64\bin\g++.exe` (tdm64, поддерживает `-m32`).
- SAMPFUNCS SDK **не нужен**: минимальные объявления API лежат в
  `src/sf_api.h` (C-строки вместо `std::string`), реальные вызовы идут через
  шимы `src/sf_shim.cpp`.
- DirectX-хедеры (`d3dx9.h`, `d3dcompiler.h`) — есть в заголовках MinGW-w64,
  отдельный DirectX SDK не нужен.

## Сборка

```
build_gcc.bat
```

Сборка без libstdc++: линковка с `-nodefaultlibs` (флаг уже прописан в bat),
свои `operator new/delete` и `__cxa_guard_*` — в `src/cxx_runtime.cpp`.
Благодаря этому в `.sf` не попадает SJLJ-рантайм исключений TDM-GCC
(`eh_alloc.cc`/`eh_globals.cc`), чьи деструкторы при выходе из игры вызывали
краш в `__Unwind_SjLj_Register`. Проверено разбором бинарника: символов
`__Unwind_*`, `___tcf_*` и libstdc++ в нём нет, статических деструкторов
тоже нет.

Итог: `build_gcc\SFTrueBlur.sf`.

## Установка

Скопируй `SFTrueBlur.sf` в папку `GTA San Andreas\SAMPFUNCS\` и запусти игру.

## Заметки

- Все исходники компилировались и линковались в песочнице (MinGW-w64 GCC 14,
  те же флаги, что в `build_gcc.bat`); финальная сборка выполняется TDM-GCC
  на твоей машине.
- Шимы `SFSAMP::getChat` и `stChatInfo::AddChatMessage` используют имена
  экспортS, выведенные по паттерну остальных (`?getChat@SFSAMP@@QAEPAUstChatInfo@@XZ`,
  `?AddChatMessage@stChatInfo@@QAAXIPBDZZ`). Если вывод в чат не работает,
  сверь имена с таблицей экспортS твоего `SAMPFUNCS.asi`
  (в `NexaOilBot-SF` это `asi_exports.txt`) и поправь `src/sf_shim.cpp`.
- Остальные шимы (initPlugin, Log, getSAMP, getRender, BeginRender/EndRender,
  getD3DDevice, registerD3DCallback, IsInitialized, registerChatCommand)
  взяты из рабочей связки `NexaOilBot-SF`.
- ImGui подключён по паттерну `NexaOilBot-SF` (CreateContext + impl Win32/DX9,
  InvalidateDeviceObjects на Reset); исходники ImGui лежат в `third_party/imgui` (MIT).
