# Blink Control — C# WinForms v0.1

Второй клиент того же UART-протокола [Blink Control](../README.md). Прошивку не меняем. Python GUI и C# GUI не используют один и тот же COM-порт одновременно.

Среда: Windows 10/11, Windows PowerShell 5.1 (powershell.exe, STA), .NET Framework, встроенный C# компилятор Add-Type, System.IO.Ports. Без дополнительного .NET SDK, NuGet и Visual Studio. C# исходник отдельно от PowerShell-лаунчера. Интерфейс на английском, как Python GUI.

## Запуск

В PowerShell 7 откройте папку CSharp, затем:

```powershell
powershell.exe -STA -NoProfile -File .\Start-BlinkControl.ps1 -SelfTest
powershell.exe -STA -NoProfile -File .\Start-BlinkControl.ps1
```

Первая команда выполняет компиляцию C# и тест декодирования STATE, не открывает COM-порт. Вторая повторяет эту проверку и запускает окно. Если Windows запрещает сценарий, проверьте содержимое файла; для этого доверенного скрипта можно разрешить запуск только в отдельном процессе командой `powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File .\Start-BlinkControl.ps1`. Не требуется менять системную политику.

Выберите фактический COM-порт → Connect → Start blink. SET через поля ON/OFF и Apply. Stop blink выключает LED. Текущее состояние и интервалы подтверждаются ответом STATE, LED — сообщением контроллера. Дополнительно рассчитываются T/f/D, не выдаются за измеренные значения. GET периодически проверяет связь. Доступный диапазон 100–60000 мс. Разъединение оставляет программу контроллера работать, Stop blink перед закрытием для остановки.

## Проверка
- После запуска на Windows ожидается сообщение C# compile and protocol self-test PASS.
- Установить ON = 200, OFF = 800, Apply. Запустить мигание, получить T = 1000 ms, f = 1 Hz, D = 20%.
- ON = 1000, OFF = 1000: T = 2000 ms, f = 0.5 Hz, D = 50%.
- STOP: LED OFF. Закрыть GUI, Python GUI должен снова получить доступ к COM-порту Nano.
- Если Open failed, записать ошибку, не менять драйвер автоматически. Ранее Python GUI работал; реализация C# использует другой SerialPort API.

Статус: пользователь подтвердил, что C# GUI работает на Windows (22.12.2026) — GUI WORKS. Отдельные логи компиляции и результаты каждого критерия не предоставлены; точность интервалов не измерена.
