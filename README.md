# CS2 Wallhack (external, WH)

Внешний wallhack для Counter-Strike 2. Читает память процесса `cs2.exe`
через `ReadProcessMemory` (никакой инжекции — только чтение, безопаснее для VAC)
и рисует ESP (боксы + HP) поверх игры прозрачным overlay-окном DirectX 11 + ImGui.

## Что умеет
- Боксы игроков (цвет по команде: T — оранжевый, CT — голубой)
- Полоса здоровья
- Фильтр своей команды (по умолчанию включён)
- Горячая клавиша `INSERT` — вкл/выкл ESP, `END` — выход
- Меню статуса с индикатором подключения к процессу

## Требования
- Windows 10/11 x64
- Visual Studio 2022 (C++ Desktop workload)
- CMake ≥ 3.20
- Интернет при первой сборке (CMake подтянет ImGui с GitHub)

## Сборка
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```
Готовый `CS2Wallhack.exe` появится в `build\Release\`.

## Запуск
1. Запусти CS2 с параметром **`-allow_third_party_software`** (иначе чужие оверлеи
   могут не рисоваться поверх игры). В Steam: свойства игры → Параметры запуска.
   Также надёжнее играть в окне/без рамки (не exclusive fullscreen).
2. Запусти `CS2Wallhack.exe` **от имени администратора** (иначе
   `OpenProcess` не прочитает защищённую игру).
3. Зайди в матч/на сервер — ESP активируется автоматически.
4. `INSERT` переключает боксы, `END` закрывает чит.

Если поле «Attached» показывает `no` — чит не смог открыть `cs2.exe`.
Причины: игра не запущена, запущен без прав администратора, либо сменились оффсеты.

## Обновление оффсетов (ВАЖНО)
Valve обновляет игру — оффсеты в `src/offsets.hpp` устаревают и ESP перестаёт
работать. Обновляй их после каждого патча:

1. Открой свежий дамп: <https://github.com/a2x/cs2-dumper> (раздел Releases /
   «latest dump»).
2. Возьми из `client_dll.json`:
   - `dwEntityList`
   - `dwLocalPlayerPawn`
   - `dwViewMatrix`
3. Возьми из `offsets.json` (или схемы классов) значения:
   - `C_BaseEntity::m_iHealth`
   - `C_BaseEntity::m_iTeamNum`
   - `C_BasePlayerPawn::m_lifeState`
   - `C_BasePlayerPawn::m_vOldOrigin`
4. Подставь новые числа в `src/offsets.hpp` и пересобери проект.

## Структура
```
src/
  main.cpp     — overlay (Win32+D3D11+ImGui), поток чтения, отрисовка ESP
  process.*    — обёртка процесса, поиск client.dll, безопасное чтение
  sdk.hpp      — Vector3/2, world-to-screen
  offsets.hpp  — оффсеты CS2 (обновляемые)
```

## Как это работает (кратко)
- Находим окно игры `SDL_app` и приклеиваем к нему прозрачное click-through окно.
- Отдельный поток по `client.dll` читает entity list, локального игрока и view matrix.
- Для каждой живой сущности чужой команды берём позицию и HP.
- В кадре считаем экранные координаты через view matrix и рисуем примитивы ImGui.

## Дисклеймер
Используй на свой страх и риск. Внешнее чтение памяти — не гарантия от бана,
но при аккуратной игре риски минимальны. Оффсеты и смещения могут отличаться
между версиями игры.