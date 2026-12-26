# NANO-P01 TRAFFIC/2 — C++17 / Qt GUI (`TrafficControl`)

Кросс-платформенный нативный клиент на **C++17** и **Qt 5.15 / Qt 6** (модули `Widgets` и `SerialPort`).
В папке лежат только исходники и файлы тулчейнов (`CMakeLists.txt`, `CMakePresets.json`, `TrafficControl.pro`, вспомогательные скрипты MSVC). Собрать приложение можно любым стандартным компилятором — привязки к окружению автора нет.

## 1. Qt Creator (Windows / Linux / macOS — самый простой путь)

1. Откройте `CMakeLists.txt` (рекомендуется) или `TrafficControl.pro`.
2. Выберите установленный Kit (MSVC, MinGW, GCC или Clang) с модулем **Qt SerialPort**.
3. Соберите конфигурацию **Release** и запустите.

## 2. Windows — CMake + MSVC 2022 x64 (с автоматической упаковкой DLL)

Укажите путь к вашему Qt-киту через переменную `QT_DIR` или аргумент командного файла:

```bat
Build-TrafficControl-MSVC.cmd "C:\Qt\6.8.3\msvc2022_64"
```

Скрипт сам инициализирует окружение VS 2022 x64 (`vcvars64.bat`), выполнит `cmake`, прогонит юнит-тест `ctest` и вызовет `Package-TrafficControl.ps1`, создав готовый автономный пакет в `dist\TrafficControl-win64-*\` (с `windeployqt`, локальным Microsoft VC143 CRT, `qt.conf`, `THIRD-PARTY-NOTICES.txt`, `.zip` и `.sha256.txt`).

Либо вручную через `CMakePresets.json`:

```powershell
$env:QT_DIR = "C:\Qt\6.8.3\msvc2022_64"
cmake --preset msvc-x64
cmake --build --preset msvc-x64-release
ctest --preset msvc-x64-release
```

## 3. Windows — CMake + MinGW (без Visual Studio)

Из терминала с настроенным MinGW + Qt:

```bat
set QT_DIR=C:\Qt\6.8.3\mingw_64
cmake --preset mingw-release
cmake --build --preset mingw-release
ctest --preset mingw-release
"%QT_DIR%\bin\windeployqt.exe" --release --no-translations build-mingw\TrafficControl.exe
```

## 4. Linux — CMake + GCC / Clang

Установите пакеты Qt 6 (или Qt 5) и добавьте пользователя в группу `dialout`:

```bash
# Ubuntu / Debian (Qt 6)
sudo apt install build-essential cmake qt6-base-dev libqt6serialport6-dev
sudo usermod -aG dialout "$USER"

cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
./build-linux/TrafficControl
```

*(Для Qt 5 замените пакеты на `qtbase5-dev libqt5serialport5-dev` — `CMakeLists.txt` поддерживает обе ветки автоматически.)*

## 5. macOS — CMake + Homebrew Qt

```bash
brew install cmake qt
export QT_DIR="$(brew --prefix qt)"
cmake --preset macos-release
cmake --build --preset macos-release
ctest --preset macos-release
./build-macos/TrafficControl
```

## 6. Сборка через `qmake` (альтернатива CMake)

```bash
qmake TrafficControl.pro "CONFIG+=release"
# затем make / mingw32-make / nmake — в зависимости от ОС и компилятора
```

## 7. Автономный тест парсера без Qt

Файл `protocol.h` не зависит от Qt — его можно проверить любым компилятором C++17:

```bash
# GCC / Clang / MinGW
g++ -std=c++17 -Wall -Wextra protocol_test.cpp -o protocol_test && ./protocol_test

# MSVC (Developer Command Prompt)
cl /std:c++17 /EHsc /W4 protocol_test.cpp && protocol_test.exe
```

## 8. Примечание по публикации бинарного дистрибутива

Готовый архив `dist/TrafficControl-win64-*.zip` + `.sha256.txt` не хранится в Git (исключён в `.gitignore`) — выкладывайте его в **GitHub Releases**. При распространении динамически слинкованных библиотек Qt (LGPLv3) сохраняйте файлы `THIRD-PARTY-NOTICES.txt` и каталог `Qt-LICENSES/` внутри архива.
