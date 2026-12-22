# Blink Control — C++ / Qt v0.1

Третий клиент [общего UART-протокола](../README.md). Прошивка ATmega328PB не изменяется. Закройте Python GUI/C# GUI и последовательный монитор перед открытием COM4.

## Среда
C++17, Qt Widgets и Qt Serial Port, Qt 5.15 / Qt 6 (исходники рассчитаны на обе ветки, сборка обеих не проверена). Установите совместимый kit Qt с модулем Serial Port и компилятором MinGW либо MSVC. [Документация Qt Serial Port](https://doc.qt.io/qt-6/qtserialport-index.html).

- Qt Creator: открыть BlinkControl.pro или CMakeLists.txt, выбрать доступный kit с Qt Serial Port, Run.
- CLI: использовать терминал соответствующего Qt kit (в PATH должны быть qmake и компилятор). Для MinGW на Windows из этой папки:

```powershell
qmake .\BlinkControl.pro "CONFIG+=release" "CONFIG-=debug"
mingw32-make
.\release\BlinkControl.exe
```

MSVC: используйте подходящую Developer Command Prompt и nmake вместо mingw32-make. Не смешивайте Qt для MSVC с MinGW.

CMake (из терминала с настроенным Qt kit и генератором, например Ninja):

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Для запуска найдите BlinkControl.exe в build или build/Release, в зависимости от генератора. При отсутствии Qt в путях используйте Qt Creator или укажите CMAKE_PREFIX_PATH на каталог выбранного Qt kit. Для распространения EXE за пределами Qt kit нужны соответствующие DLL и плагины (windeployqt), не копируйте DLL от несовместимых версий.

## Управление
COM4 → Connect, ON/OFF (100–60000 мс), Apply, Start blink, Stop blink. GUI использует только ответы MCU (STATE, LED ON/OFF); значения T/f/D вычисляются по подтверждённым интервалам, не измеряются. GET — периодическая проверка связи. При ошибке или таймауте индикатор становится неизвестным. Отсоединение не останавливает прошивку; нажмите Stop blink прежде, если нужно отключить LED.

Контроль: 200/800 → 1000 ms, 1 Hz, 20%; 1000/1000 → 2000 ms, 0.5 Hz, 50%; STOP → LED OFF. При открытии порта Nano может перезапуститься. Если порт не открывается, сначала зафиксируйте сообщение; не меняйте драйвер автоматически.

## Проверка
Независимый тест парсера:
```bash
g++ -std=c++17 -Wall -Wextra -pedantic protocol_test.cpp -o protocol_test
./protocol_test
```
PASS на настольном g++ (валидные и невалидные STATE, крайние значения и неизменность состояния при ошибке).
Qt GUI build и аппаратная проверка — NOT RUN: полный Qt kit недоступен в среде разработки. Python и C# GUI подтверждены пользователем отдельно; новая реализация пока ожидает проверки на Windows.
