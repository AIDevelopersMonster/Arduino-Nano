# NANO-P01 TRAFFIC/2 — Python / Tkinter GUI

Кросс-платформенный клиент (Windows / Linux / macOS) на Python 3.8+ и стандартном `tkinter`.

## 1. Установка зависимостей

```bash
pip install -r requirements.txt
```

На Linux дополнительно установите `tkinter` (если не входит в базовый пакет Python) и добавьте пользователя в группу доступа к UART:

```bash
sudo apt install python3-tk python3-serial
sudo usermod -aG dialout "$USER"
```

*(Вкладка «Прошивка и инструменты» запускается даже без установленного `pyserial`.)*

## 2. Запуск

* **Windows:** двойной клик по `Start-TrafficGUI.cmd` или `python traffic_gui.py` (либо `py -3 traffic_gui.py`).
* **Linux / macOS:**
  ```bash
  python3 traffic_gui.py
  ```

## 3. Автотест парсера протокола `TRAFFIC/2`

```bash
python -m unittest discover -s tests -v
```

## 4. Сборка автономного `.exe` / бинарника (опционально)

```bash
pip install pyinstaller pyserial
pyinstaller --onefile --windowed --name TrafficControl traffic_gui.py
```

Готовый файл появится в `dist/TrafficControl.exe` (каталоги `build/` и `dist/` в Git не коммитятся).
