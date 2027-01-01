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
- Меню управляется с клавиатуры: **Tab** — переход между элементами, **стрелки** — изменение значений, **Enter/Space** — активация (SA-MP перехватывает курсор, поэтому кликать мышью может не получаться).
- Пока меню открыто, игровой ввод перехватывается (персонаж не идёт); когда меню закрыто — игра получает ввод как обычно.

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
- Папка `SFAPI` из SAMPFUNCS SDK 5.7.1 (`SAMPFUNCS_API.h`, `SFRender.h`, … и
  `SAMPFUNCS.lib`). По умолчанию скрипт ждёт её здесь:
  `..\SAMPFUNCS-SDK-5.7.1 (1)\cmake-sf-plugin\lib\SFAPI` — поправь `set SDK=`
  в `build_gcc.bat`, если layout другой.
- DirectX-хедеры (`d3dx9.h`, `d3dcompiler.h`) — есть в заголовках MinGW-w64,
  отдельный DirectX SDK не нужен.

## Сборка

```
build_gcc.bat
```

Сборка с `-fno-exceptions` (флаг уже прописан в bat): без C++-исключений
SJLJ-рантайм TDM-GCC не задействуется, иначе возможен краш при выходе из игры.

Итог: `build_gcc\SFTrueBlur.sf`.

## Установка

Скопируй `SFTrueBlur.sf` в папку `GTA San Andreas\SAMPFUNCS\` и запусти игру.

## Заметки

- Код не компилировался в песочнице — первая сборка может потребовать правок.
- Шимы `SFSAMP::getChat` и `stChatInfo::AddChatMessage` используют имена
  экспортS, выведенные по паттерну остальных (`?getChat@SFSAMP@@QAEPAUstChatInfo@@XZ`,
  `?AddChatMessage@stChatInfo@@QAAXIPBDZZ`). Если вывод в чат не работает,
  сверь имена с таблицей экспортS твоего `SAMPFUNCS.asi`
  (в `NexaOilBot-SF` это `asi_exports.txt`) и поправь `src/sf_shim.cpp`.
- Остальные шимы (initPlugin, Log, getSAMP, getRender, getGame, BeginRender/EndRender,
  getD3DDevice, registerD3DCallback, IsInitialized, registerChatCommand,
  registerWndProcCallback) взяты из рабочей связки `NexaOilBot-SF`.
- ImGui подключён по паттерну `NexaOilBot-SF` (CreateContext + impl Win32/DX9,
  InvalidateDeviceObjects на Reset); исходники ImGui лежат в `third_party/imgui` (MIT).
