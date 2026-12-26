# NANO-P02 NIGHT/1 — Исходники GUI и тулчейны

Три независимых настольных клиента для `NANO_P02_NightSleep.ino` (`NIGHT/1`, `UART0 115200 8N1`):

- выбор режима (`SMART` / `AUTO` / `NIGHT` / `MANUAL`) и типа сна (`PWRDOWN` / `IDLE OC1A`), кнопка «Уснуть сейчас» (автоматически ставит на паузу автоопрос датчиков) и «Разбудить UART»;
- настройка участия часов `DS1307Z` и фоторезистора `RG1` (`POLICY AND / OR / LDR / RTC`) и ночного окна (`WINDOW`);
- синхронизация `DS1307Z` с текущим временем ПК в один клик (`RTC SET`) + управление 1 Гц выходом `SQW/OUT` (`LED6`);
- живая шкала `RAW ADC0 (0..1023, 0..5 В)` с калибровкой «Запомнить Светло / Темно → Рассчитать и применить пороги гистерезиса».

| Клиент | Папка | Запуск / сборка |
|---|---|---|
| **Python / Tkinter** | [`Python/`](Python/README.md) | `Start-NightGUI.cmd` или `python night_gui.py` |
| **C# WinForms** | [`CSharp/`](CSharp/README.md) | `Start-NightControl.cmd` (без SDK), `Build-CSharp-Exe.cmd` (`csc.exe`) или `NightControl.csproj` |
| **C++17 / Qt 5–6** | [`Qt/`](Qt/README.md) | `Build-NightControl-MSVC.cmd`, `CMakePresets.json`, `Qt Creator` |
