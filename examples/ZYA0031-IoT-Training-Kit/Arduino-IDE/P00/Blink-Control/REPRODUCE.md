# NANO-P00.4 — как полностью повторить работу на своём ПК

[Видео с демонстрацией трёх GUI](https://youtu.be/ofwgdxQf_5w) · [Протокол и архитектура](README.md) · [Фактические результаты](RESULTS.md).

Одна Arduino Nano ATmega328PB с Urboot, три независимых настольных клиента. Ни один GUI не компилирует и не перепрошивает контроллер сам. Начальный Blink нужен для проверки сборки/UART; затем одна прошивка Blink Control используется всеми тремя GUI.

## 1. Получить проект

В GitHub можно скачать архив репозитория (Code → Download ZIP), распаковать его в выбранный каталог и перейти к `examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P00/Blink-Control`.

Если установлен Git, из **любого выбранного рабочего каталога** можно получить только нужную часть репозитория:

```powershell
git clone --filter=blob:none --sparse https://github.com/AIDevelopersMonster/Arduino-Nano.git
Set-Location Arduino-Nano
git sparse-checkout set examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P00/Blink-Control
Set-Location examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P00/Blink-Control
```

Все дальнейшие команды выполняются из этой папки, если не указано иначе. Не требуется путь Desktop, конкретное имя пользователя или диск. Путь Qt задаётся отдельно. При закрытии PowerShell переменные следует задать снова.

## 2. Аппаратная часть и подготовка

- Nano именно с ATmega328PB, рабочим USB–UART (например CH340) и загрузчиком Urboot UART0. Сигнатура 1E9516. Для этой лаборатории стенд ZYA0031 не обязателен: достаточно Nano и встроенного LED D13.
- Не подавать дополнительное внешнее питание на отдельно подключённую Nano. Если загрузчик уже работает, ISP и повторная прошивка фьюзов не нужны.
- Для неподготовленного экземпляра: [веб-программатор чистого Urboot](https://aidevelopersmonster.github.io/Arduino-Nano/labs/AVR-11-Factory/urboot-only.html), [полная прошивка Urboot + InfoBlink](https://aidevelopersmonster.github.io/Arduino-Nano/labs/AVR-11-Factory/avr11b.html), [документация AVR-11B](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/main/labs/AVR-11-Factory/AVR-11B-README.md). Использовать только профиль соответствующей платы; не стирать неизвестное содержимое без согласия на потерю данных.
- Подключить USB, закрыть другие программы, использующие COM-порт.

## 3. Arduino CLI и MiniCore

[Arduino CLI](https://arduino.github.io/arduino-cli/) · [MiniCore](https://github.com/MCUdude/MiniCore).

```powershell
arduino-cli version
arduino-cli core list
arduino-cli board list
[System.IO.Ports.SerialPort]::GetPortNames()
Get-PnpDevice -Class Ports -PresentOnly | Format-Table Status,FriendlyName
```

Если MiniCore 3.1.3 отсутствует, установить его:

```powershell
$index = "https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json"
arduino-cli core update-index --additional-urls $index
arduino-cli core install MiniCore:avr@3.1.3 --additional-urls $index
```

Выберите именно COM-порт Nano (номер может быть любым). COM4 в видео и стартовых полях GUI — пример, не требование. Для проверки номера можно отсоединить USB, посмотреть список, снова подключить и сравнить.

```powershell
$port = Read-Host "COM port of Nano (for example COM4)"
$fqbn = "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200"
arduino-cli board details -b $fqbn
```

Этот FQBN соответствует проверенному профилю 16 MHz, BOD 2.7 V, EEPROM retain, UART0. Не используйте его вслепую на других вариантах/частотах. Опциональная проверка загрузчика при установленном avrdude:

```powershell
avrdude -c urclock -p m328pb -P $port -b 115200 -v -n
```

## 4. Первый опыт: Blink и UART

```powershell
arduino-cli compile --fqbn $fqbn .\NANO_P00_4_Blink
arduino-cli upload -p $port --fqbn $fqbn .\NANO_P00_4_Blink --verbose
arduino-cli monitor -p $port --config baudrate=115200
```

Ожидается мигание LED и чередование LED ON/LED OFF. Ctrl+C закрывает монитор. Вывод READY можно пропустить при подключении после старта. В Arduino IDE можно открыть тот же .ino, указать профиль MiniCore выше, выбранный COM и выполнить обычную загрузку (не Burn Bootloader). Наблюдавшийся сбой автообнаружения CLI не мешал явному указанию порта.

## 5. Прошивка, общая для трёх GUI

Внимание: upload заменяет текущий скетч; Urboot и фьюзы повторно не записываются при штатной загрузке.

```powershell
arduino-cli compile --fqbn $fqbn .\NANO_P00_4_BlinkControl
arduino-cli upload -p $port --fqbn $fqbn .\NANO_P00_4_BlinkControl --verbose
arduino-cli monitor -p $port --config baudrate=115200
```

При наличии режима отправки строк в терминале можно послать GET, SET 200 800, RUN, STOP, завершив каждую команду LF. Если конкретная версия монитора не принимает ввод, проверка выполняется из любого GUI ниже. Закройте монитор до запуска GUI. Ожидается STATE STOP 500 500 OFF после сброса, затем STATE/LED в ответ на команды и переключения.

## 6. Python

[Python](https://www.python.org/downloads/windows/). Для Windows нужен Python 3 с Tkinter; pyserial указан в requirements.txt. Из корня Blink-Control:

```powershell
python --version
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe blink_gui.py
```

Выбрать обнаруженный COM-порт, Connect, Apply, Start/Stop. Закрыть GUI перед следующим клиентом.

## 7. C# WinForms

Windows PowerShell 5.1 (powershell.exe) и .NET Framework; не требуется отдельный .NET SDK. Запуск из корня:

```powershell
powershell.exe -STA -NoProfile -File .\CSharp\Start-BlinkControl.ps1 -SelfTest
powershell.exe -STA -NoProfile -File .\CSharp\Start-BlinkControl.ps1
```

Компиляция C# и самотест выполняются при запуске. [C# подробнее](CSharp/README.md). Освободить COM-порт после теста.

## 8. C++ Qt: воспроизведение проверенного маршрута MSVC x64

[Visual Studio / Build Tools](https://visualstudio.microsoft.com/downloads/) с компонентом Desktop development with C++ (MSVC, Windows SDK, CMake) и Qt 6.8.3 MSVC 2022 x64 + Qt Serial Port. Qt Creator/Designer и MinGW для этого маршрута не требуются. Qt можно получить официальным установщиком или через сторонний aqtinstall.

В любом Developer PowerShell x64, либо активировать имеющуюся VS 2022 по фактическому пути:

```powershell
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio 2022 C++ tools not found" }
& (Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
cl
cmake --version
```

Qt уже установлен? Задайте его реальный каталог. Если нет, например можно использовать пользовательский каталог (не обязательный путь):

```powershell
python -m pip install aqtinstall
python -m aqt list-qt windows desktop --arch 6.8.3
python -m aqt list-qt windows desktop --modules 6.8.3 win64_msvc2022_64
$qtRoot = Join-Path $HOME 'Qt'
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -m qtserialport -O $qtRoot
$qt = Join-Path $qtRoot '6.8.3\msvc2022_64'
```

Если комплект расположен в другом месте, задайте `$qt = Read-Host "Qt MSVC x64 kit directory"` и впишите путь к корню комплекта с подпапками bin/lib/include.

```powershell
Test-Path "$qt\lib\cmake\Qt6\Qt6Config.cmake"
Test-Path "$qt\lib\cmake\Qt6SerialPort\Qt6SerialPortConfig.cmake"
Push-Location Qt
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build-msvc --config Release --parallel
ctest --test-dir build-msvc -C Release --output-on-failure
$env:PATH = "$qt\bin;$env:PATH"
.\build-msvc\Release\BlinkControl.exe
Pop-Location
```

Обе проверки Test-Path должны дать True. При смене Qt kit используйте новый каталог сборки. [Альтернативные варианты qmake/MinGW и Qt Creator](Qt/README.md) предусмотрены, но в этой лаборатории не испытывались.

## 9. Переносимый Qt GUI для Windows x64

Из корня Blink-Control и того же Developer PowerShell (после успешной Release-сборки):

```powershell
.\Qt\Make-Portable.ps1 -QtDir $qt
Get-ChildItem .\Qt\dist
```

Скрипт находит EXE относительно своего файла, собирает DLL/плагины, локальный MSVC CRT из окружения и ZIP с контрольной суммой. Параметры -QtDir, -Exe, -Dist позволяют подставить любое расположение совместимых файлов. На целевом ПК распаковать весь ZIP, запускать BlinkControl.exe рядом с DLL/плагинами. Нужен Windows 10/11 x64 и рабочий USB–UART; Qt SDK, Visual Studio, Python не требуются. Перед публикацией бинарного архива — проверка лицензий и состава материалов, перед заявлением полной переносимости — запуск на чистом ПК.

## 10. Единые контрольные опыты

| Действие | Ожидаемый результат |
|---|---|
| Connect | STATE от MCU; текущее состояние известно |
| SET 200 800 + RUN | 1 с, 1 Гц, 20% |
| SET 1000 1000 + RUN | 2 с, 0,5 Гц, 50% |
| STOP | LED выключен |
| Попытка задать 99 мс | Отказ GUI/прошивки |
| Разъединение | GUI не показывает прежнее состояние как актуальное; MCU может продолжить мигание |

Интервалы в миллисекундах, диапазон 100–60000 для каждого. T/f/D — расчёт, не измерение. Аппаратная диаграмма измеряется отдельно Saleae на D13 и GND. Сравнить три реализации на одинаковой прошивке, не подключать их одновременно к COM-порту. Не вынимать/переустанавливать драйвер без необходимости; сначала закрыть другие клиенты и проверить порт.

[Зафиксированные результаты](RESULTS.md).
