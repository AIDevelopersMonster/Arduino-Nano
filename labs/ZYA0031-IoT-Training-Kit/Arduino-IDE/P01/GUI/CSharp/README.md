# NANO-P01 TRAFFIC/2 — C# WinForms GUI (Windows)

Нативный клиент WinForms для Windows 10/11. Выберите любой из трёх способов запуска или сборки — внешний SDK не обязателен.

## Способ 1. Мгновенный запуск без установки компилятора (PowerShell 5.1)

Двойной клик по `Start-TrafficControl.cmd` или команда в терминале:

```powershell
powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File .\Start-TrafficControl.ps1
```

Только самотест парсера без открытия окна:

```powershell
powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File .\Start-TrafficControl.ps1 -SelfTest
```

*(Требуется именно встроенный Windows PowerShell 5.1 `powershell.exe`, не `pwsh.exe`.)*

## Способ 2. Одиночный `.exe` встроенным компилятором Windows (`csc.exe`, без VS и .NET SDK)

Двойной клик по `Build-CSharp-Exe.cmd` — соберёт одиночный файл `dist\TrafficControl.exe` (~40 КБ), который запускается на любой Windows 10/11 без дополнительных DLL.

## Способ 3. Сборка через .NET SDK / Visual Studio / JetBrains Rider

Откройте `TrafficControl.csproj` в IDE или выполните в консоли:

```bash
dotnet build -c Release
```

Для публикации самодостаточного файла:

```bash
dotnet publish -c Release -r win-x64 --self-contained false
```

*(Каталоги `bin/`, `obj/` и `dist/` исключены через `.gitignore`.)*
