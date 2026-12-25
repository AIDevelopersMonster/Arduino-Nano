using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Ports;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace Kontakts.NanoP02
{
    public sealed class NightState
    {
        public string OpMode = "SMART";
        public string RunState = "DAY_AUTO";
        public string Phase = "UNKNOWN";
        public string Bits = "000";
        public string SleepType = "PWRDOWN";
        public string Policy = "AND";
        public bool IsNight = false;
        public bool IsDark = false;
        public bool RtcNight = false;
        public int RawLdr = 0;
        public int LdrVal = 0;
        public int SimLdr = -1;
        public int ThDark = 300;
        public int ThLight = 450;
        public string RtcStatus = "UNKNOWN";
        public string RtcDate = "----";
        public string RtcStr = "----";
        public int SimHour = -1;
        public int WinStart = 22;
        public int WinEnd = 6;
        public int CycDone = 0;
        public int CycTarget = 2;
        public int BaseMs = 1000;
        public bool BeepEn = false;
        public long WdtCnt = 0;
        public long WakesCnt = 0;
        public long TMs = 0;
        public bool Sleeping = false;
    }

    public static class NightProtocol
    {
        private static readonly Regex StateRe = new Regex(
            @"^STATE\s+(SMART|AUTO|NIGHT|MANUAL)\s+(DAY_AUTO|WAKE_AUTO|NIGHT_SLEEP|MANUAL)\s+(\S+)\s+([01]{3})\s+" +
            @"SLP=(PWRDOWN|IDLE)\s+POL=(AND|OR|LDR|RTC)\s+NIGHT=([01])\s+DARK=([01])\s+RTCN=([01])\s+LDR=(\d+)\s+" +
            @"TH=(\d+)/(\d+)\s+RTC=(\S+)\s+WIN=(\d+)-(\d+)\s+CYC=(\d+)/(\d+)\s+BASE=(\d+)\s+BEEP=([01])\s+WDT=(\d+)\s+WAKES=(\d+)\s+T=(\d+)$");

        private static readonly Regex SensorRe = new Regex(
            @"^SENSOR\s+RAW=(\d+)\s+LDR=(\d+)\s+SIMLDR=(-?\d+)\s+DARK=([01])\s+TH=(\d+)/(\d+)\s+" +
            @"RTC=(OK|HALTED|ABSENT)\s+(\d{4}-\d{2}-\d{2})\s+(\d{2}:\d{2}:\d{2})\s+SIMH=(-?\d+)\s+RTCN=([01])\s+" +
            @"WIN=(\d+)-(\d+)\s+POL=(AND|OR|LDR|RTC)\s+NIGHT=([01])\s+T=(\d+)$");

        private static readonly Regex EvPhaseRe = new Regex(@"^EV\s+(\S+)\s+([01]{3})\s+STEP=(\d+)/(\d+)\s+T=(\d+)$");
        private static readonly Regex EvSleepRe = new Regex(@"^EV\s+SLEEP_ENTER\s+(PWRDOWN|IDLE)\s+LDR=(\d+)\s+NIGHT=([01])\s+T=(\d+)$");

        public static string NormalizePort(string value)
        {
            if (value == null) return "";
            string s = value.Trim();
            if (s.Length == 0) return "";
            if (Regex.IsMatch(s, @"^\d+$")) return "COM" + s;
            Match m = Regex.Match(s, @"^com(\d+)$", RegexOptions.IgnoreCase);
            if (m.Success) return "COM" + m.Groups[1].Value;
            return s;
        }

        public static bool CalcLdrThresholds(int darkSample, int lightSample, out int thDark, out int thLight, out string msg)
        {
            thDark = 300; thLight = 450;
            if (darkSample < 0 || darkSample > 1023 || lightSample < 0 || lightSample > 1023)
            {
                msg = "Значения АЦП должны быть в диапазоне 0..1023";
                return false;
            }
            if (lightSample - darkSample < 20)
            {
                msg = string.Format("Слишком малая разница между «Темно» ({0}) и «Светло» ({1}): нужно >= 20", darkSample, lightSample);
                return false;
            }
            double span = lightSample - darkSample;
            thDark = Math.Max(0, Math.Min(1022, (int)Math.Round(darkSample + span * 0.35)));
            thLight = Math.Max(thDark + 1, Math.Min(1023, (int)Math.Round(darkSample + span * 0.65)));
            msg = string.Format("Пороги гистерезиса: DARK <= {0}, LIGHT >= {1}", thDark, thLight);
            return true;
        }

        public static bool TryParseState(string line, NightState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = StateRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Sleeping = false;
            st.OpMode = m.Groups[1].Value;
            st.RunState = m.Groups[2].Value;
            st.Phase = m.Groups[3].Value;
            st.Bits = m.Groups[4].Value;
            st.SleepType = m.Groups[5].Value;
            st.Policy = m.Groups[6].Value;
            st.IsNight = m.Groups[7].Value == "1";
            st.IsDark = m.Groups[8].Value == "1";
            st.RtcNight = m.Groups[9].Value == "1";
            st.LdrVal = int.Parse(m.Groups[10].Value);
            if (st.RawLdr == 0) st.RawLdr = st.LdrVal;
            st.ThDark = int.Parse(m.Groups[11].Value);
            st.ThLight = int.Parse(m.Groups[12].Value);
            st.RtcStr = m.Groups[13].Value;
            st.WinStart = int.Parse(m.Groups[14].Value);
            st.WinEnd = int.Parse(m.Groups[15].Value);
            st.CycDone = int.Parse(m.Groups[16].Value);
            st.CycTarget = int.Parse(m.Groups[17].Value);
            st.BaseMs = int.Parse(m.Groups[18].Value);
            st.BeepEn = m.Groups[19].Value == "1";
            st.WdtCnt = long.Parse(m.Groups[20].Value);
            st.WakesCnt = long.Parse(m.Groups[21].Value);
            st.TMs = long.Parse(m.Groups[22].Value);
            return true;
        }

        public static bool TryParseSensor(string line, NightState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = SensorRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Sleeping = false;
            st.RawLdr = int.Parse(m.Groups[1].Value);
            st.LdrVal = int.Parse(m.Groups[2].Value);
            st.SimLdr = int.Parse(m.Groups[3].Value);
            st.IsDark = m.Groups[4].Value == "1";
            st.ThDark = int.Parse(m.Groups[5].Value);
            st.ThLight = int.Parse(m.Groups[6].Value);
            st.RtcStatus = m.Groups[7].Value;
            st.RtcDate = m.Groups[8].Value;
            st.RtcStr = m.Groups[9].Value;
            st.SimHour = int.Parse(m.Groups[10].Value);
            st.RtcNight = m.Groups[11].Value == "1";
            st.WinStart = int.Parse(m.Groups[12].Value);
            st.WinEnd = int.Parse(m.Groups[13].Value);
            st.Policy = m.Groups[14].Value;
            st.IsNight = m.Groups[15].Value == "1";
            st.TMs = long.Parse(m.Groups[16].Value);
            return true;
        }

        public static bool TryParseEvPhase(string line, NightState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = EvPhaseRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Sleeping = false;
            st.Phase = m.Groups[1].Value;
            st.Bits = m.Groups[2].Value;
            st.TMs = long.Parse(m.Groups[5].Value);
            return true;
        }

        public static bool TryParseSleepEnter(string line, NightState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = EvSleepRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Sleeping = true;
            st.RunState = "NIGHT_SLEEP";
            st.SleepType = m.Groups[1].Value;
            st.Phase = "NIGHT_ON";
            st.Bits = "010";
            st.LdrVal = int.Parse(m.Groups[2].Value);
            st.IsNight = m.Groups[3].Value == "1";
            st.TMs = long.Parse(m.Groups[4].Value);
            return true;
        }
    }

    public sealed class NightForm : Form
    {
        private SerialPort _sp;
        private readonly object _rxLock = new object();
        private readonly Queue<string> _rxLines = new Queue<string>();
        private readonly NightState _st = new NightState();
        private readonly System.Windows.Forms.Timer _uiTimer;
        private readonly System.Windows.Forms.Timer _pollTimer;
        private int _calLight = -1, _calDark = -1;
        private bool _updatingChecks = false;

        private ComboBox _cbPort;
        private TextBox _tbBaud, _tbCycles, _tbBase, _tbHold, _tbThDark, _tbThLight, _tbSimLdr, _tbWin1, _tbWin2, _tbSimH, _tbRaw, _workLog;
        private Button _btnConnect;
        private Label _lblStatus, _lblOp, _lblRun, _lblPhase, _lblSlp, _lblNight, _lblCyc, _lblWdt, _lblLdr, _lblCal, _lblRtc, _lblRegs;
        private RadioButton _rbPwd, _rbIdle, _rbAnd, _rbOr, _rbLdr, _rbRtc;
        private CheckBox _chkBlink, _chkBeep, _chkAutoPoll;
        private Panel _lampPanel, _ldrPanel;

        public NightForm(string baseDir)
        {
            Text = "KONTAKTS | NANO-P02 NIGHT/1 (C# WinForms)";
            Size = new Size(1160, 790);
            MinimumSize = new Size(980, 700);
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Segoe UI", 9f);

            Panel hdr = new Panel() { Dock = DockStyle.Top, Height = 54, BackColor = Color.FromArgb(16, 42, 67) };
            hdr.Controls.Add(new Label() { Text = "KONTAKTS  |  NANO-P02 NIGHT/1", ForeColor = Color.White, Font = new Font("Segoe UI", 13f, FontStyle.Bold), Left = 14, Top = 7, AutoSize = true });
            hdr.Controls.Add(new Label() { Text = "ZYA0031 · ATmega328PB (16 МГц) · Sleep (PWR_DOWN / IDLE OC1A) + WDT + ADC RG1 + I2C DS1307Z · C# WinForms", ForeColor = Color.FromArgb(188, 204, 220), Left = 14, Top = 31, AutoSize = true });

            Panel main = new Panel() { Dock = DockStyle.Fill, Padding = new Padding(8) };
            BuildMain(main);

            Controls.Add(main);
            Controls.Add(hdr);

            RefreshPorts();

            _uiTimer = new System.Windows.Forms.Timer() { Interval = 60 };
            _uiTimer.Tick += delegate { PollRx(); };
            _uiTimer.Start();

            _pollTimer = new System.Windows.Forms.Timer() { Interval = 500 };
            _pollTimer.Tick += delegate { if (_sp != null && _sp.IsOpen && _chkAutoPoll.Checked && !_st.Sleeping) SendCmd("SENSOR", true); };
            _pollTimer.Start();

            FormClosing += delegate { _uiTimer.Stop(); _pollTimer.Stop(); Disconnect(); };
        }

        private void BuildMain(Panel root)
        {
            GroupBox gbConn = new GroupBox() { Text = "Подключение UART0 (115200 8N1)", Dock = DockStyle.Top, Height = 54 };
            gbConn.Controls.Add(new Label() { Text = "Порт:", Left = 10, Top = 23, AutoSize = true });
            _cbPort = new ComboBox() { Left = 52, Top = 19, Width = 86 };
            Button bRef = new Button() { Text = "Обновить", Left = 144, Top = 18, Width = 78, Height = 26 };
            bRef.Click += delegate { RefreshPorts(); };
            gbConn.Controls.Add(new Label() { Text = "Baud:", Left = 230, Top = 23, AutoSize = true });
            _tbBaud = new TextBox() { Text = "115200", Left = 270, Top = 19, Width = 68 };
            _btnConnect = new Button() { Text = "Подключить", Left = 346, Top = 18, Width = 96, Height = 26 };
            _btnConnect.Click += delegate { if (_sp != null && _sp.IsOpen) Disconnect(); else Connect(); };
            Button bWake = new Button() { Text = "Разбудить UART", Left = 448, Top = 18, Width = 112, Height = 26 };
            bWake.Click += delegate { WakeUart(); };
            Button bDtr = new Button() { Text = "Сброс DTR", Left = 566, Top = 18, Width = 84, Height = 26 };
            bDtr.Click += delegate { DtrReset(); };
            _lblStatus = new Label() { Text = "Отключено", Left = 666, Top = 23, AutoSize = true, Font = new Font("Consolas", 9.5f, FontStyle.Bold) };
            gbConn.Controls.AddRange(new Control[] { _cbPort, bRef, _tbBaud, _btnConnect, bWake, bDtr, _lblStatus });

            TableLayoutPanel split = new TableLayoutPanel() { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1 };
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 395f));
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));

            Panel left = new Panel() { Dock = DockStyle.Fill, AutoScroll = true };
            Panel right = new Panel() { Dock = DockStyle.Fill };

            // 1. Состояние + мнемосхема
            GroupBox gbSt = new GroupBox() { Text = "Состояние контроллера (ATmega328PB)", Left = 2, Top = 4, Width = 382, Height = 186 };
            _lampPanel = new Panel() { Left = 10, Top = 18, Width = 62, Height = 158, BackColor = Color.FromArgb(31, 41, 51) };
            _lampPanel.Paint += PaintLamps;
            gbSt.Controls.Add(_lampPanel);
            int y = 20;
            _lblOp = AddKv(gbSt, "Режим:", 82, y); y += 22;
            _lblRun = AddKv(gbSt, "Состояние:", 82, y); y += 22;
            _lblPhase = AddKv(gbSt, "Фаза:", 82, y); y += 22;
            _lblSlp = AddKv(gbSt, "Сон:", 82, y); y += 22;
            _lblNight = AddKv(gbSt, "День/Ночь:", 82, y); y += 22;
            _lblCyc = AddKv(gbSt, "Циклы:", 82, y); y += 23;
            _lblWdt = new Label() { Left = 82, Top = y, Width = 290, Height = 20, Font = new Font("Consolas", 8.5f), Text = "WDT=0  WAKES=0  T=0 мс" };
            gbSt.Controls.Add(_lblWdt);

            // 2. Режим и сон
            GroupBox gbMode = new GroupBox() { Text = "Режим работы и энергосбережение", Left = 2, Top = 196, Width = 382, Height = 114 };
            string[] modes = new string[] { "SMART", "AUTO", "NIGHT", "MANUAL" };
            for (int i = 0; i < modes.Length; i++)
            {
                string m = modes[i];
                Button bm = new Button() { Text = m, Left = 10 + i * 91, Top = 20, Width = 86, Height = 26 };
                bm.Click += delegate { SendCmd("MODE " + m); };
                gbMode.Controls.Add(bm);
            }
            _rbPwd = new RadioButton() { Text = "PWRDOWN (WDT 500 мс)", Left = 10, Top = 52, Width = 175, Checked = true };
            _rbIdle = new RadioButton() { Text = "IDLE (OC1A D9)", Left = 192, Top = 52, Width = 175 };
            _rbPwd.Click += delegate { if (!_updatingChecks) SendCmd("SLEEP PWRDOWN"); };
            _rbIdle.Click += delegate { if (!_updatingChecks) SendCmd("SLEEP IDLE"); };
            gbMode.Controls.Add(_rbPwd); gbMode.Controls.Add(_rbIdle);
            Button bSlpNow = new Button() { Text = "Уснуть сейчас", Left = 10, Top = 80, Width = 106, Height = 25 };
            bSlpNow.Click += delegate { _chkAutoPoll.Checked = false; SendCmd("SLEEP NOW"); };
            gbMode.Controls.Add(bSlpNow);
            AddSmallCmd(gbMode, "BTN", 120, 80, 48, "BTN");
            AddSmallCmd(gbMode, "NEXT", 172, 80, 50, "NEXT");
            AddSmallCmd(gbMode, "GET", 226, 80, 44, "GET");
            AddSmallCmd(gbMode, "REGS", 274, 80, 50, "REGS");
            AddSmallCmd(gbMode, "RST", 328, 80, 44, "RESETCNT");

            // 3. Политика участия часов и фоторезистора
            GroupBox gbPol = new GroupBox() { Text = "Участие часов DS1307Z и фоторезистора RG1 (POLICY)", Left = 2, Top = 316, Width = 382, Height = 114 };
            _rbAnd = new RadioButton() { Text = "AND — Часы И Свет (ночь только когда темно и окно)", Left = 10, Top = 20, Width = 362, Checked = true };
            _rbOr  = new RadioButton() { Text = "OR — Часы ИЛИ Свет (достаточно любого условия)", Left = 10, Top = 42, Width = 362 };
            _rbLdr = new RadioButton() { Text = "LDR — Только фоторезистор RG1 (без часов)", Left = 10, Top = 64, Width = 362 };
            _rbRtc = new RadioButton() { Text = "RTC — Только часы DS1307Z (без фоторезистора)", Left = 10, Top = 86, Width = 362 };
            _rbAnd.Click += delegate { if (!_updatingChecks) SendCmd("POLICY AND"); };
            _rbOr.Click  += delegate { if (!_updatingChecks) SendCmd("POLICY OR"); };
            _rbLdr.Click += delegate { if (!_updatingChecks) SendCmd("POLICY LDR"); };
            _rbRtc.Click += delegate { if (!_updatingChecks) SendCmd("POLICY RTC"); };
            gbPol.Controls.AddRange(new Control[] { _rbAnd, _rbOr, _rbLdr, _rbRtc });

            // 4. Параметры циклов
            GroupBox gbCyc = new GroupBox() { Text = "Параметры циклов после пробуждения", Left = 2, Top = 436, Width = 382, Height = 86 };
            gbCyc.Controls.Add(new Label() { Text = "CYCLES:", Left = 10, Top = 24, AutoSize = true });
            _tbCycles = new TextBox() { Text = "2", Left = 66, Top = 21, Width = 36 };
            gbCyc.Controls.Add(new Label() { Text = "BASE:", Left = 114, Top = 24, AutoSize = true });
            _tbBase = new TextBox() { Text = "1000", Left = 154, Top = 21, Width = 54 };
            gbCyc.Controls.Add(new Label() { Text = "HOLD:", Left = 220, Top = 24, AutoSize = true });
            _tbHold = new TextBox() { Text = "5000", Left = 264, Top = 21, Width = 58 };
            _chkBlink = new CheckBox() { Text = "BLINK", Left = 10, Top = 54, Width = 70, Checked = true };
            _chkBeep = new CheckBox() { Text = "BEEP (JP7)", Left = 86, Top = 54, Width = 92 };
            Button bApCyc = new Button() { Text = "Применить", Left = 278, Top = 50, Width = 94, Height = 26 };
            bApCyc.Click += delegate
            {
                SendCmd("CYCLES " + _tbCycles.Text.Trim());
                SendCmd("BASE " + _tbBase.Text.Trim());
                SendCmd("HOLD " + _tbHold.Text.Trim());
                SendCmd(_chkBlink.Checked ? "BLINK 1" : "BLINK 0");
                SendCmd(_chkBeep.Checked ? "BEEP 1" : "BEEP 0");
            };
            gbCyc.Controls.AddRange(new Control[] { _tbCycles, _tbBase, _tbHold, _chkBlink, _chkBeep, bApCyc });

            left.Controls.AddRange(new Control[] { gbSt, gbMode, gbPol, gbCyc });

            // Правая сторона: Фоторезистор, Часы, Журнал
            GroupBox gbLdr = new GroupBox() { Text = "Проверка и калибровка фоторезистора RG1 (ADC0 / A0)", Dock = DockStyle.Top, Height = 166 };
            _lblLdr = new Label() { Text = "RAW ADC0: —", Left = 10, Top = 22, Width = 420, Font = new Font("Consolas", 9f, FontStyle.Bold) };
            Button bSens = new Button() { Text = "Опросить", Left = 440, Top = 18, Width = 84, Height = 25 };
            bSens.Click += delegate { SendCmd("SENSOR"); };
            _chkAutoPoll = new CheckBox() { Text = "Автоопрос (500 мс)", Left = 532, Top = 22, AutoSize = true };
            _ldrPanel = new Panel() { Left = 10, Top = 48, Width = 680, Height = 44, BackColor = Color.FromArgb(248, 250, 252), Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top };
            _ldrPanel.Paint += PaintLdrBar;

            Button bMarkL = new Button() { Text = "1. Запомнить «Светло»", Left = 10, Top = 98, Width = 152, Height = 25 };
            Button bMarkD = new Button() { Text = "2. Запомнить «Темно»", Left = 168, Top = 98, Width = 152, Height = 25 };
            Button bCalc = new Button() { Text = "3. Рассчитать и применить", Left = 326, Top = 98, Width = 176, Height = 25 };
            _lblCal = new Label() { Text = "Светло: — | Темно: —", Left = 510, Top = 102, AutoSize = true, Font = new Font("Consolas", 8.5f) };
            bMarkL.Click += delegate { _calLight = _st.RawLdr > 0 ? _st.RawLdr : _st.LdrVal; UpdateCalLabel(); };
            bMarkD.Click += delegate { _calDark = _st.RawLdr > 0 ? _st.RawLdr : _st.LdrVal; UpdateCalLabel(); };
            bCalc.Click += delegate { ApplyCalibrated(); };

            gbLdr.Controls.Add(new Label() { Text = "DARK:", Left = 10, Top = 135, AutoSize = true });
            _tbThDark = new TextBox() { Text = "300", Left = 52, Top = 131, Width = 46 };
            gbLdr.Controls.Add(new Label() { Text = "LIGHT:", Left = 106, Top = 135, AutoSize = true });
            _tbThLight = new TextBox() { Text = "450", Left = 152, Top = 131, Width = 46 };
            Button bTh = new Button() { Text = "Задать THRESH", Left = 204, Top = 130, Width = 106, Height = 25 };
            bTh.Click += delegate { SendCmd("THRESH " + _tbThDark.Text.Trim() + " " + _tbThLight.Text.Trim()); };
            gbLdr.Controls.Add(new Label() { Text = "| SIM LDR:", Left = 322, Top = 135, AutoSize = true });
            _tbSimLdr = new TextBox() { Text = "150", Left = 390, Top = 131, Width = 46 };
            Button bSimL = new Button() { Text = "Применить", Left = 442, Top = 130, Width = 80, Height = 25 };
            bSimL.Click += delegate { SendCmd("SIM LDR " + _tbSimLdr.Text.Trim()); };
            Button bSimLOff = new Button() { Text = "OFF", Left = 526, Top = 130, Width = 46, Height = 25 };
            bSimLOff.Click += delegate { SendCmd("SIM LDR OFF"); };
            gbLdr.Controls.AddRange(new Control[] { _lblLdr, bSens, _chkAutoPoll, _ldrPanel, bMarkL, bMarkD, bCalc, _lblCal, _tbThDark, _tbThLight, bTh, _tbSimLdr, bSimL, bSimLOff });

            GroupBox gbRtc = new GroupBox() { Text = "Часы реального времени DS1307Z (I2C A4/A5, 0x68)", Dock = DockStyle.Top, Height = 92 };
            _lblRtc = new Label() { Text = "RTC: —", Left = 10, Top = 23, Width = 360, Font = new Font("Consolas", 9f, FontStyle.Bold) };
            Button bRtcGet = new Button() { Text = "RTC GET", Left = 376, Top = 19, Width = 72, Height = 25 };
            Button bRtcSync = new Button() { Text = "Синхр. с ПК", Left = 452, Top = 19, Width = 96, Height = 25 };
            Button bSqw1 = new Button() { Text = "SQW 1Гц ON", Left = 552, Top = 19, Width = 86, Height = 25 };
            Button bSqw0 = new Button() { Text = "OFF", Left = 642, Top = 19, Width = 44, Height = 25 };
            bRtcGet.Click += delegate { SendCmd("RTC GET"); };
            bRtcSync.Click += delegate
            {
                DateTime n = DateTime.Now;
                SendCmd(string.Format("RTC SET {0} {1} {2} {3} {4} {5}", n.Year, n.Month, n.Day, n.Hour, n.Minute, n.Second));
                SendCmd("RTC GET");
            };
            bSqw1.Click += delegate { SendCmd("RTC SQW 1"); };
            bSqw0.Click += delegate { SendCmd("RTC SQW 0"); };

            gbRtc.Controls.Add(new Label() { Text = "Ночное окно (ч):", Left = 10, Top = 58, AutoSize = true });
            _tbWin1 = new TextBox() { Text = "22", Left = 114, Top = 54, Width = 36 };
            gbRtc.Controls.Add(new Label() { Text = "до", Left = 154, Top = 58, AutoSize = true });
            _tbWin2 = new TextBox() { Text = "6", Left = 176, Top = 54, Width = 36 };
            Button bWin = new Button() { Text = "WINDOW", Left = 218, Top = 53, Width = 74, Height = 25 };
            bWin.Click += delegate { SendCmd("WINDOW " + _tbWin1.Text.Trim() + " " + _tbWin2.Text.Trim()); };
            gbRtc.Controls.Add(new Label() { Text = "| SIM час:", Left = 304, Top = 58, AutoSize = true });
            _tbSimH = new TextBox() { Text = "23", Left = 370, Top = 54, Width = 36 };
            Button bSimH = new Button() { Text = "SIM HOUR", Left = 412, Top = 53, Width = 78, Height = 25 };
            bSimH.Click += delegate { SendCmd("SIM HOUR " + _tbSimH.Text.Trim()); };
            Button bSimHOff = new Button() { Text = "OFF", Left = 494, Top = 53, Width = 46, Height = 25 };
            bSimHOff.Click += delegate { SendCmd("SIM HOUR OFF"); };
            gbRtc.Controls.AddRange(new Control[] { _lblRtc, bRtcGet, bRtcSync, bSqw1, bSqw0, _tbWin1, _tbWin2, bWin, _tbSimH, bSimH, bSimHOff });

            GroupBox gbLog = new GroupBox() { Text = "Журнал UART0 (NIGHT/1)", Dock = DockStyle.Fill };
            _lblRegs = new Label() { Dock = DockStyle.Top, Height = 22, Font = new Font("Consolas", 8f), ForeColor = Color.FromArgb(51, 78, 104), Text = "REGS: —" };
            _workLog = new TextBox() { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, WordWrap = false, Font = new Font("Consolas", 9f), BackColor = Color.FromArgb(15, 23, 42), ForeColor = Color.FromArgb(226, 232, 240) };
            Panel rawBar = new Panel() { Dock = DockStyle.Bottom, Height = 34 };
            Label lc = new Label() { Text = "Команда:", Left = 4, Top = 9, AutoSize = true };
            _tbRaw = new TextBox() { Left = 68, Top = 6, Width = 360 };
            _tbRaw.KeyDown += delegate(object s, KeyEventArgs e) { if (e.KeyCode == Keys.Enter) { e.SuppressKeyPress = true; SendRaw(); } };
            Button bSend = new Button() { Text = "Отправить", Left = 436, Top = 5, Width = 84, Height = 25 };
            bSend.Click += delegate { SendRaw(); };
            Button bClr = new Button() { Text = "Очистить", Left = 524, Top = 5, Width = 78, Height = 25 };
            bClr.Click += delegate { _workLog.Clear(); };
            rawBar.Resize += delegate
            {
                int rw = rawBar.ClientSize.Width;
                bClr.Left = rw - 82;
                bSend.Left = bClr.Left - 88;
                _tbRaw.Width = Math.Max(80, bSend.Left - _tbRaw.Left - 6);
            };
            rawBar.Controls.AddRange(new Control[] { lc, _tbRaw, bSend, bClr });
            gbLog.Controls.Add(_workLog);
            gbLog.Controls.Add(_lblRegs);
            gbLog.Controls.Add(rawBar);

            right.Controls.Add(gbLog);
            right.Controls.Add(gbRtc);
            right.Controls.Add(gbLdr);

            split.Controls.Add(left, 0, 0);
            split.Controls.Add(right, 1, 0);
            root.Controls.Add(split);
            root.Controls.Add(gbConn);
        }

        private Label AddKv(Control p, string k, int x, int y)
        {
            p.Controls.Add(new Label() { Text = k, Left = x, Top = y, Width = 76 });
            Label v = new Label() { Text = "—", Left = x + 78, Top = y, Width = 216, Font = new Font("Consolas", 9f, FontStyle.Bold) };
            p.Controls.Add(v);
            return v;
        }

        private void AddSmallCmd(Control p, string t, int x, int y, int w, string cmd)
        {
            Button b = new Button() { Text = t, Left = x, Top = y, Width = w, Height = 25 };
            b.Click += delegate { SendCmd(cmd); };
            p.Controls.Add(b);
        }

        private void RefreshPorts()
        {
            string[] ports = SerialPort.GetPortNames();
            Array.Sort(ports);
            string cur = _cbPort.Text;
            _cbPort.Items.Clear();
            foreach (string p in ports) _cbPort.Items.Add(p);
            if (ports.Length > 0) _cbPort.Text = string.IsNullOrEmpty(cur) ? ports[0] : cur;
            else if (string.IsNullOrEmpty(cur)) _cbPort.Text = "COM4";
        }

        private void Connect()
        {
            string port = NightProtocol.NormalizePort(_cbPort.Text);
            int baud;
            if (string.IsNullOrEmpty(port) || !int.TryParse(_tbBaud.Text.Trim(), out baud)) { MessageBox.Show("Укажите корректный порт и baud."); return; }
            _cbPort.Text = port;
            try
            {
                SerialPort sp = new SerialPort(port, baud, Parity.None, 8, StopBits.One);
                sp.NewLine = "\n"; sp.DtrEnable = true; sp.RtsEnable = true; sp.Encoding = Encoding.ASCII;
                sp.DataReceived += OnSerialData;
                sp.Open();
                _sp = sp;
                _btnConnect.Text = "Отключить";
                _lblStatus.Text = "Подключено: " + port;
                AppendLog("# Подключено к " + port);
            }
            catch (Exception ex) { MessageBox.Show("Ошибка открытия " + port + ":\n" + ex.Message); }
        }

        private void Disconnect()
        {
            _chkAutoPoll.Checked = false;
            if (_sp != null)
            {
                try { _sp.DataReceived -= OnSerialData; if (_sp.IsOpen) _sp.Close(); _sp.Dispose(); } catch { }
                _sp = null;
                _btnConnect.Text = "Подключить";
                _lblStatus.Text = "Отключено";
                AppendLog("# Отключено");
            }
        }

        private void OnSerialData(object sender, SerialDataReceivedEventArgs e)
        {
            SerialPort sp = _sp;
            if (sp == null || !sp.IsOpen) return;
            try
            {
                while (sp.IsOpen && sp.BytesToRead > 0)
                {
                    string ln = sp.ReadLine().TrimEnd('\r', '\n');
                    if (ln.Length > 0) lock (_rxLock) { _rxLines.Enqueue(ln); }
                }
            }
            catch { }
        }

        private void SendBreakPulse(int ms = 25)
        {
            if (_sp == null || !_sp.IsOpen) return;
            _sp.BreakState = true;
            Thread.Sleep(ms);
            _sp.BreakState = false;
            AppendLog("> <UART_BREAK " + ms + "ms>");
        }

        private void WakeUart()
        {
            if (_sp == null || !_sp.IsOpen) return;
            try { SendBreakPulse(25); _st.Sleeping = false; Thread.Sleep(90); SendCmd("SENSOR"); }
            catch (Exception ex) { AppendLog("# Ошибка WAKE: " + ex.Message); }
        }

        private void DtrReset()
        {
            if (_sp == null || !_sp.IsOpen) return;
            try { _sp.DtrEnable = false; Thread.Sleep(120); _sp.DtrEnable = true; AppendLog("# DTR сброс"); }
            catch { }
        }

        private void SendCmd(string cmd, bool quiet = false)
        {
            if (_sp == null || !_sp.IsOpen) { if (!quiet) MessageBox.Show("Сначала подключитесь."); return; }
            try
            {
                if (_st.Sleeping && _st.SleepType == "PWRDOWN")
                {
                    SendBreakPulse(25);
                    _st.Sleeping = false;
                    Thread.Sleep(90);
                }
                _sp.WriteLine(cmd.Trim());
                if (!quiet) AppendLog("> " + cmd.Trim());
            }
            catch (Exception ex) { AppendLog("# Ошибка записи: " + ex.Message); }
        }

        private void SendRaw() { string c = _tbRaw.Text.Trim(); if (c.Length > 0) { SendCmd(c); _tbRaw.Text = ""; } }

        private void UpdateCalLabel()
        {
            _lblCal.Text = string.Format("Светло: {0} | Темно: {1}", _calLight >= 0 ? _calLight.ToString() : "—", _calDark >= 0 ? _calDark.ToString() : "—");
        }

        private void ApplyCalibrated()
        {
            if (_calLight < 0 || _calDark < 0) { MessageBox.Show("Сначала запомните «Светло» и «Темно»."); return; }
            int td, tl; string msg;
            if (!NightProtocol.CalcLdrThresholds(_calDark, _calLight, out td, out tl, out msg)) { MessageBox.Show(msg); return; }
            _tbThDark.Text = td.ToString(); _tbThLight.Text = tl.ToString();
            SendCmd(string.Format("THRESH {0} {1}", td, tl));
            AppendLog("# Калибровка: " + msg);
        }

        private void AppendLog(string s)
        {
            if (_workLog.TextLength > 80000) _workLog.Text = _workLog.Text.Substring(40000);
            _workLog.AppendText(s + Environment.NewLine);
        }

        private void PollRx()
        {
            while (true)
            {
                string ln = null;
                lock (_rxLock) { if (_rxLines.Count > 0) ln = _rxLines.Dequeue(); }
                if (ln == null) break;
                bool isSensor = ln.StartsWith("SENSOR ");
                if (!(isSensor && _chkAutoPoll.Checked)) AppendLog("< " + ln);
                if (NightProtocol.TryParseState(ln, _st) || NightProtocol.TryParseSensor(ln, _st) || NightProtocol.TryParseEvPhase(ln, _st))
                {
                    SyncUi();
                }
                else if (NightProtocol.TryParseSleepEnter(ln, _st))
                {
                    _chkAutoPoll.Checked = false;
                    SyncUi();
                }
                else if (ln.StartsWith("EV WAKE "))
                {
                    _st.Sleeping = false; SyncUi();
                }
                else if (ln.StartsWith("REGS "))
                {
                    _lblRegs.Text = ln;
                }
            }
        }

        private void SyncUi()
        {
            _lblOp.Text = _st.OpMode + " (POL=" + _st.Policy + ")";
            _lblRun.Text = _st.RunState + (_st.Sleeping ? " [СПИТ]" : " [АКТИВЕН]");
            _lblPhase.Text = _st.Phase;
            _lblSlp.Text = _st.SleepType;
            _lblNight.Text = string.Format("{0} (DARK={1}, RTCN={2})", _st.IsNight ? "НОЧЬ" : "ДЕНЬ", _st.IsDark ? 1 : 0, _st.RtcNight ? 1 : 0);
            _lblCyc.Text = string.Format("{0}/{1} (BASE {2} мс)", _st.CycDone, _st.CycTarget, _st.BaseMs);
            _lblWdt.Text = string.Format("WDT={0}  WAKES={1}  T={2} мс", _st.WdtCnt, _st.WakesCnt, _st.TMs);
            double v = _st.RawLdr * 5.0 / 1023.0;
            _lblLdr.Text = string.Format("RAW ADC0: {0} ({1:0.00} В) | {2}/{3} | {4}", _st.RawLdr, v, _st.ThDark, _st.ThLight, _st.IsDark ? "ТЕМНО" : "СВЕТЛО");
            _lblRtc.Text = string.Format("RTC ({0}): {1} {2} | {3}-{4} | {5}", _st.RtcStatus, _st.RtcDate, _st.RtcStr, _st.WinStart, _st.WinEnd, _st.RtcNight ? "НОЧЬ" : "ДЕНЬ");

            _updatingChecks = true;
            _rbPwd.Checked = (_st.SleepType == "PWRDOWN"); _rbIdle.Checked = (_st.SleepType == "IDLE");
            _rbAnd.Checked = (_st.Policy == "AND"); _rbOr.Checked = (_st.Policy == "OR");
            _rbLdr.Checked = (_st.Policy == "LDR"); _rbRtc.Checked = (_st.Policy == "RTC");
            _updatingChecks = false;

            _lampPanel.Invalidate();
            _ldrPanel.Invalidate();
        }

        private void PaintLamps(object sender, PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            string b = _st.Bits ?? "000";
            bool rOn = b.Length == 3 && b[0] == '1';
            bool yOn = b.Length == 3 && b[1] == '1';
            bool gOn = b.Length == 3 && b[2] == '1';
            using (Brush brR = new SolidBrush(rOn ? Color.FromArgb(239, 68, 68) : Color.FromArgb(64, 16, 16)))
            using (Brush brY = new SolidBrush(yOn ? Color.FromArgb(250, 204, 21) : Color.FromArgb(64, 56, 16)))
            using (Brush brG = new SolidBrush(gOn ? Color.FromArgb(34, 197, 94) : Color.FromArgb(16, 56, 24)))
            using (Pen pen = new Pen(Color.FromArgb(100, 116, 139), 1.5f))
            {
                g.FillEllipse(brR, 10, 8, 42, 42); g.DrawEllipse(pen, 10, 8, 42, 42);
                g.FillEllipse(brY, 10, 58, 42, 42); g.DrawEllipse(pen, 10, 58, 42, 42);
                g.FillEllipse(brG, 10, 108, 42, 42); g.DrawEllipse(pen, 10, 108, 42, 42);
            }
        }

        private void PaintLdrBar(object sender, PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = Math.Max(200, _ldrPanel.ClientSize.Width);
            int h = Math.Max(36, _ldrPanel.ClientSize.Height);
            int pad = 12;
            float pw = Math.Max(20f, w - 2 * pad);
            float xd = pad + (Math.Max(0, Math.Min(1023, _st.ThDark)) / 1023f) * pw;
            float xl = pad + (Math.Max(0, Math.Min(1023, _st.ThLight)) / 1023f) * pw;
            float xr = pad + (Math.Max(0, Math.Min(1023, _st.RawLdr)) / 1023f) * pw;

            using (Brush bDark = new SolidBrush(Color.FromArgb(254, 202, 202)))
            using (Brush bHyst = new SolidBrush(Color.FromArgb(254, 240, 138)))
            using (Brush bLight = new SolidBrush(Color.FromArgb(187, 247, 208)))
            {
                g.FillRectangle(bDark, pad, 6, Math.Max(0, xd - pad), h - 20);
                g.FillRectangle(bHyst, xd, 6, Math.Max(0, xl - xd), h - 20);
                g.FillRectangle(bLight, xl, 6, Math.Max(0, (w - pad) - xl), h - 20);
            }
            g.DrawRectangle(Pens.SlateGray, pad, 6, pw, h - 20);
            using (Pen pd = new Pen(Color.Firebrick, 2f)) g.DrawLine(pd, xd, 4, xd, h - 12);
            using (Pen pl = new Pen(Color.ForestGreen, 2f)) g.DrawLine(pl, xl, 4, xl, h - 12);
            using (Pen pr = new Pen(Color.FromArgb(15, 23, 42), 3f)) g.DrawLine(pr, xr, 4, xr, h - 14);
            g.FillEllipse(Brushes.DeepSkyBlue, xr - 5, 11, 10, 10);
            g.DrawEllipse(Pens.Black, xr - 5, 11, 10, 10);
        }
    }

    public static class NightApp
    {
        public static void SelfTest()
        {
            if (NightProtocol.NormalizePort("4") != "COM4") throw new Exception("NormalizePort failed");
            NightState st = new NightState();
            if (!NightProtocol.TryParseState("STATE SMART DAY_AUTO GREEN 001 SLP=PWRDOWN POL=AND NIGHT=0 DARK=0 RTCN=1 LDR=864 TH=300/450 RTC=22:52:52 WIN=22-6 CYC=0/2 BASE=1000 BEEP=0 WDT=0 WAKES=0 T=1", st))
                throw new Exception("TryParseState failed");
            if (!NightProtocol.TryParseSensor("SENSOR RAW=865 LDR=150 SIMLDR=150 DARK=1 TH=300/450 RTC=OK 2026-12-25 05:30:00 SIMH=-1 RTCN=1 WIN=22-6 POL=AND NIGHT=1 T=4200", st))
                throw new Exception("TryParseSensor failed");
            int td, tl; string msg;
            if (!NightProtocol.CalcLdrThresholds(200, 860, out td, out tl, out msg) || td != 431 || tl != 629)
                throw new Exception("CalcLdrThresholds failed");
        }

        [STAThread]
        public static void Run(string baseDir)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new NightForm(baseDir));
        }
    }
}
