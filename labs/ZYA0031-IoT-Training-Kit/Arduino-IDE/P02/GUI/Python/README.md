# NANO-P02 NIGHT/1 — Python / Tkinter GUI

Кросс-платформенный клиент (Windows / Linux / macOS) для настройки режимов сна (`PWRDOWN` / `IDLE`), политики участия часов `DS1307Z` и фоторезистора `RG1`, синхронизации времени с ПК и живой калибровки порогов АЦП.

## Запуск
```bash
pip install -r requirements.txt
python night_gui.py
```
На Windows — двойной клик по `Start-NightGUI.cmd`.

## Юнит-тест
```bash
python -m unittest discover -s tests -v
```
