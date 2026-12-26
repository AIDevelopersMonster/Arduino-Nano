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

namespace Kontakts.NanoP01
{
    public sealed class DeviceState
    {
        public string Engine = "TICK";
        public string Mode = "AUTO";
        public string Phase = "UNKNOWN";
        public string Bits = "000";
        public int CntCur = 0;
        public int CntTgt = 0;
        public int Ocr1A = 0;
        public int BaseMs = 1000;
        public int RG = 4, RY = 2, RR = 2, RRY = 1;
        public int BlinkPairs = 3, BlinkMs = 400;
        public string InputMode = "IRQ";
        public long Raw = 0, Ign = 0, Acc = 0, Drop = 0, TMs = 0;
    }

    public sealed class HistoryPoint
    {
        public long TMs;
        public string Bits;
        public string Phase;
        public HistoryPoint(long t, string b, string p) { TMs = t; Bits = b; Phase = p; }
    }

    public static class TrafficProtocol
    {
        private static readonly Regex StateRe = new Regex(
            @"^STATE\s+(TICK|DIRECT)\s+(AUTO|MANUAL|NIGHT|FAULT)\s+(\S+)\s+([01]{3})\s+CNT=(\d+)/(\d+)\s+OCR1A=(\d+)\s+BASE=(\d+)\s+R=(\d+):(\d+):(\d+):(\d+)\s+BLINK=(\d+)x(\d+)\s+(IRQ|POLL)\s+RAW=(\d+)\s+IGN=(\d+)\s+ACC=(\d+)\s+DROP=(\d+)\s+T=(\d+)$");
        private static readonly Regex EvRe = new Regex(
            @"^EV\s+(\S+)\s+([01]{3})\s+STEP=(\d+)/(\d+)\s+OCR1A=(\d+)\s+T=(\d+)$");
        private static readonly Regex TickRe = new Regex(
            @"^TICK\s+(\S+)\s+(\d+)/(\d+)\s+OCR1A=(\d+)\s+T=(\d+)$");
        private static readonly Regex BtnAccRe = new Regex(@"^BTN\s+ACC\s+(\d+)\s+(\d+)$");
        private static readonly Regex BounceRe = new Regex(@"^BOUNCE\s+RAW=(\d+)\s+IGN=(\d+)\s+DT=(\d+)MS\s+T=(\d+)$");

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

        public static bool TryParseState(string line, DeviceState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = StateRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Engine = m.Groups[1].Value;
            st.Mode = m.Groups[2].Value;
            st.Phase = m.Groups[3].Value;
            st.Bits = m.Groups[4].Value;
            st.CntCur = int.Parse(m.Groups[5].Value);
            st.CntTgt = int.Parse(m.Groups[6].Value);
            st.Ocr1A = int.Parse(m.Groups[7].Value);
            st.BaseMs = int.Parse(m.Groups[8].Value);
            st.RG = int.Parse(m.Groups[9].Value);
            st.RY = int.Parse(m.Groups[10].Value);
            st.RR = int.Parse(m.Groups[11].Value);
            st.RRY = int.Parse(m.Groups[12].Value);
            st.BlinkPairs = int.Parse(m.Groups[13].Value);
            st.BlinkMs = int.Parse(m.Groups[14].Value);
            st.InputMode = m.Groups[15].Value;
            st.Raw = long.Parse(m.Groups[16].Value);
            st.Ign = long.Parse(m.Groups[17].Value);
            st.Acc = long.Parse(m.Groups[18].Value);
            st.Drop = long.Parse(m.Groups[19].Value);
            st.TMs = long.Parse(m.Groups[20].Value);
            return true;
        }

        public static bool TryParseEv(string line, DeviceState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = EvRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Phase = m.Groups[1].Value;
            st.Bits = m.Groups[2].Value;
            st.CntCur = int.Parse(m.Groups[3].Value);
            st.CntTgt = int.Parse(m.Groups[4].Value);
            st.Ocr1A = int.Parse(m.Groups[5].Value);
            st.TMs = long.Parse(m.Groups[6].Value);
            return true;
        }

        public static bool TryParseTick(string line, DeviceState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = TickRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Phase = m.Groups[1].Value;
            st.CntCur = int.Parse(m.Groups[2].Value);
            st.CntTgt = int.Parse(m.Groups[3].Value);
            st.Ocr1A = int.Parse(m.Groups[4].Value);
            st.TMs = long.Parse(m.Groups[5].Value);
            return true;
        }

        public static bool TryParseBtnAcc(string line, DeviceState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = BtnAccRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Acc = long.Parse(m.Groups[1].Value);
            st.TMs = long.Parse(m.Groups[2].Value);
            return true;
        }

        public static bool TryParseBounce(string line, DeviceState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = BounceRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Raw = long.Parse(m.Groups[1].Value);
            st.Ign = long.Parse(m.Groups[2].Value);
            return true;
        }

        public static bool CalcPreview(string engine, int baseMs, int g, int y, int r, int ry, out string text)
        {
            if (baseMs < 10 || baseMs > 1000) { text = "BASE должен быть 10..1000 мс"; return false; }
            int[] arr = new int[] { g, y, r, ry };
            string[] names = new string[] { "G", "Y", "R", "RY" };
            for (int i = 0; i < 4; i++)
            {
                if (arr[i] < 1 || arr[i] > 255) { text = "RATIO должен быть 1..255"; return false; }
            }
            if (engine == "TICK")
            {
                long ticks = (62500L * baseMs + 500L) / 1000L;
                long ocr = ticks - 1L;
                long sum = (long)(g + y + r + ry) * baseMs;
                text = string.Format("TICK /256 · OCR1A={0} · G={1}, Y={2}, R={3}, RY={4} мс · сумма={5} мс",
                    ocr, g * baseMs, y * baseMs, r * baseMs, ry * baseMs, sum);
                return true;
            }
            StringBuilder sb = new StringBuilder();
            sb.Append("DIRECT /1024 · ");
            long total = 0;
            for (int i = 0; i < 4; i++)
            {
                long ms = (long)arr[i] * baseMs;
                if (ms > 4194L)
                {
                    text = string.Format("DIRECT переполнение: {0}={1} мс > 4194 мс", names[i], ms);
                    return false;
                }
                long tk = (15625L * ms + 500L) / 1000L;
                total += ms;
                if (i > 0) sb.Append(", ");
                sb.AppendFormat("{0}={1} мс (OCR1A={2})", names[i], ms, tk - 1L);
            }
            sb.AppendFormat(" · сумма={0} мс", total);
            text = sb.ToString();
            return true;
        }
    }

    public sealed class ToolInfo
    {
        public bool Found;
        public string Path = "";
        public string Info = "";
        public string Conf = "";
    }

    public static class ToolDetector
    {
        public static string FindInPath(string[] names)
        {
            string envPath = Environment.GetEnvironmentVariable("PATH") ?? "";
            string[] dirs = envPath.Split(new char[] { ';' }, StringSplitOptions.RemoveEmptyEntries);
            foreach (string rawDir in dirs)
            {
                string dir = rawDir.Trim().Trim('"');
                foreach (string name in names)
                {
                    try
                    {
                        string cand = Path.Combine(dir, name);
                        if (File.Exists(cand)) return cand;
                    }
                    catch { }
                }
            }
            return "";
        }

        public static string FindAvrdudeConf(string exePath)
        {
            if (string.IsNullOrEmpty(exePath)) return "";
            try
            {
                string d = Path.GetDirectoryName(exePath);
                string[] cands = new string[]
                {
                    Path.Combine(d, "avrdude.conf"),
                    Path.Combine(d, "..", "etc", "avrdude.conf"),
                    Path.Combine(d, "..", "avrdude.conf")
                };
                foreach (string c in cands)
                {
                    string full = Path.GetFullPath(c);
                    if (File.Exists(full)) return full;
                }
            }
            catch { }
            return "";
        }

        public static string FindSketchDir(string startDir)
        {
            try
            {
                string cur = Path.GetFullPath(startDir);
                for (int i = 0; i < 5; i++)
                {
                    string c1 = Path.Combine(cur, "NANO_P01_TrafficUnified", "NANO_P01_TrafficUnified.ino");
                    if (File.Exists(c1)) return Path.GetDirectoryName(c1);
                    string ctl = Path.Combine(cur, "Traffic-Light", "NANO_P01_TrafficUnified", "NANO_P01_TrafficUnified.ino");
                    if (File.Exists(ctl)) return Path.GetDirectoryName(ctl);
                    string c2 = Path.Combine(cur, "NANO_P01_TrafficUnified.ino");
                    if (File.Exists(c2)) return cur;
                    DirectoryInfo parent = Directory.GetParent(cur);
                    if (parent == null) break;
                    cur = parent.FullName;
                }
            }
            catch { }
            return "";
        }

        private static string FindGlobAvrdude(string packagesRoot, string pkgName)
        {
            try
            {
                string root = Path.Combine(packagesRoot, pkgName, "tools", "avrdude");
                if (!Directory.Exists(root)) return "";
                string[] vers = Directory.GetDirectories(root);
                Array.Sort(vers);
                Array.Reverse(vers);
                foreach (string v in vers)
                {
                    string p1 = Path.Combine(v, "bin", "avrdude.exe");
                    if (File.Exists(p1)) return p1;
                    string p2 = Path.Combine(v, "avrdude.exe");
                    if (File.Exists(p2)) return p2;
                }
            }
            catch { }
            return "";
        }

        private static string ProbeFirstLine(string exe, string args)
        {
            if (string.IsNullOrEmpty(exe) || !File.Exists(exe)) return "";
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(exe, args);
                psi.UseShellExecute = false;
                psi.CreateNoWindow = true;
                psi.RedirectStandardOutput = true;
                psi.RedirectStandardError = true;
                psi.StandardOutputEncoding = Encoding.UTF8;
                psi.StandardErrorEncoding = Encoding.UTF8;
                using (Process p = Process.Start(psi))
                {
                    if (!p.WaitForExit(3500))
                    {
                        try { p.Kill(); } catch { }
                        return "(timeout)";
                    }
                    string text = (p.StandardOutput.ReadToEnd() + "\n" + p.StandardError.ReadToEnd()).Trim();
                    string[] lines = text.Split(new char[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries);
                    if (lines.Length > 0) return lines[0].Length > 120 ? lines[0].Substring(0, 120) : lines[0];
                    return "exit=" + p.ExitCode;
                }
            }
            catch (Exception ex) { return "(" + ex.Message + ")"; }
        }

        private static string FirstExisting(string[] candidates)
        {
            foreach (string c in candidates)
            {
                if (!string.IsNullOrEmpty(c) && File.Exists(c)) return c;
            }
            return "";
        }

        public static void Detect(out ToolInfo cli, out ToolInfo ide, out ToolInfo dude)
        {
            string pf = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            string pf86 = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86);
            string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            string a15 = Path.Combine(local, "Arduino15", "packages");

            cli = new ToolInfo();
            cli.Path = FirstExisting(new string[]
            {
                FindInPath(new string[] { "arduino-cli.exe", "arduino-cli.bat", "arduino-cli.cmd" }),
                @"C:\Tools\arduino-cli\arduino-cli.exe",
                Path.Combine(local, "Programs", "Arduino CLI", "arduino-cli.exe"),
                Path.Combine(pf, "Arduino CLI", "arduino-cli.exe"),
                Path.Combine(pf, "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe"),
                Path.Combine(local, "Programs", "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe")
            });
            cli.Found = !string.IsNullOrEmpty(cli.Path);
            if (cli.Found) cli.Info = ProbeFirstLine(cli.Path, "version");

            ide = new ToolInfo();
            ide.Path = FirstExisting(new string[]
            {
                FindInPath(new string[] { "Arduino IDE.exe", "arduino-ide.exe", "arduino.exe" }),
                Path.Combine(pf, "Arduino IDE", "Arduino IDE.exe"),
                Path.Combine(local, "Programs", "Arduino IDE", "Arduino IDE.exe"),
                Path.Combine(pf86, "Arduino", "arduino.exe"),
                Path.Combine(pf, "Arduino", "arduino.exe")
            });
            ide.Found = !string.IsNullOrEmpty(ide.Path);
            if (ide.Found)
            {
                string bundled = Path.Combine(Path.GetDirectoryName(ide.Path), "resources", "app", "lib", "backend", "resources", "arduino-cli.exe");
                ide.Info = File.Exists(bundled) ? "встроенный arduino-cli найден" : "графическая IDE";
            }

            dude = new ToolInfo();
            dude.Path = FirstExisting(new string[]
            {
                FindInPath(new string[] { "avrdude.exe" }),
                @"C:\Tools\avrdude\avrdude.exe",
                @"C:\avrdude\avrdude.exe",
                Path.Combine(pf, "avrdude", "avrdude.exe"),
                Path.Combine(pf, "AVRDUDESS", "avrdude.exe"),
                Path.Combine(pf86, "AVRDUDESS", "avrdude.exe"),
                FindGlobAvrdude(a15, "MiniCore"),
                FindGlobAvrdude(a15, "arduino")
            });
            dude.Found = !string.IsNullOrEmpty(dude.Path);
            if (dude.Found)
            {
                dude.Conf = FindAvrdudeConf(dude.Path);
                dude.Info = ProbeFirstLine(dude.Path, "--version");
            }
        }
    }

    public sealed class TrafficForm : Form
    {
        private const string DefaultFqbn =
            "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200";

        private SerialPort _sp;
        private readonly object _rxLock = new object();
        private readonly Queue<string> _rxLines = new Queue<string>();
        private readonly object _flLock = new object();
        private readonly Queue<string> _flLines = new Queue<string>();
        private volatile bool _flashRunning = false;
        private volatile bool _reconnectAfter = false;
        private Process _flashProc = null;

        private readonly DeviceState _state = new DeviceState();
        private readonly List<HistoryPoint> _history = new List<HistoryPoint>();
        private readonly System.Windows.Forms.Timer _uiTimer;

        // Вкладка Работа
        private ComboBox _cbPort, _cbFlashPort;
        private TextBox _tbBaud, _tbBase, _tbG, _tbY, _tbR, _tbRY, _tbBlinkPairs, _tbBlinkMs, _tbStall, _tbRaw;
        private TextBox _workLog, _flashLog;
        private RadioButton _rbTick, _rbDirect;
        private CheckBox _chkBlink, _chkTrace, _chkReconnect;
        private Button _btnConnect;
        private Label _lblStatus, _lblMode, _lblEng, _lblPhase, _lblCnt, _lblOcr, _lblT, _lblStats, _lblRegs, _lblPreview;
        private Panel _lampPanel, _chartPanel;

        // Вкладка Прошивка
        private Label _lblCliSt, _lblIdeSt, _lblDudeSt;
        private TextBox _tbCli, _tbIde, _tbDude, _tbDudeConf, _tbSketch, _tbHex, _tbFqbn;

        public TrafficForm(string baseDir)
        {
            Text = "KONTAKTS | NANO-P01 TRAFFIC/2 (C# WinForms)";
            Size = new Size(1100, 770);
            MinimumSize = new Size(940, 680);
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Segoe UI", 9f);

            Panel header = new Panel();
            header.Dock = DockStyle.Top;
            header.Height = 56;
            header.BackColor = Color.FromArgb(16, 42, 67);
            Label hTitle = new Label();
            hTitle.Text = "KONTAKTS  |  NANO-P01 TRAFFIC/2";
            hTitle.ForeColor = Color.White;
            hTitle.Font = new Font("Segoe UI", 13f, FontStyle.Bold);
            hTitle.Location = new Point(14, 8);
            hTitle.AutoSize = true;
            Label hSub = new Label();
            hSub.Text = "ZYA0031 IoT Training Kit · ATmega328PB (16 МГц) · Timer1 + Timer2 + INT0 · C# WinForms";
            hSub.ForeColor = Color.FromArgb(188, 204, 220);
            hSub.Location = new Point(14, 32);
            hSub.AutoSize = true;
            header.Controls.Add(hTitle);
            header.Controls.Add(hSub);

            TabControl tabs = new TabControl();
            tabs.Dock = DockStyle.Fill;
            TabPage tabWork = new TabPage("  Работа (TRAFFIC/2)  ");
            TabPage tabFlash = new TabPage("  Прошивка и инструменты  ");
            tabs.TabPages.Add(tabWork);
            tabs.TabPages.Add(tabFlash);

            BuildWorkTab(tabWork);
            BuildFlashTab(tabFlash, baseDir);

            Controls.Add(tabs);
            Controls.Add(header);

            RefreshPorts();
            UpdatePreview();
            ScanTools();

            _uiTimer = new System.Windows.Forms.Timer();
            _uiTimer.Interval = 60;
            _uiTimer.Tick += delegate { PollQueues(); };
            _uiTimer.Start();

            FormClosing += delegate
            {
                _uiTimer.Stop();
                StopFlash();
                Disconnect();
            };
        }

        private void BuildWorkTab(TabPage page)
        {
            page.Padding = new Padding(8);

            // Подключение
            GroupBox gbConn = new GroupBox();
            gbConn.Text = "Подключение UART";
            gbConn.Dock = DockStyle.Top;
            gbConn.Height = 56;
            Label lP = new Label() { Text = "Порт:", Left = 10, Top = 24, AutoSize = true };
            _cbPort = new ComboBox() { Left = 52, Top = 20, Width = 90 };
            Button bRef = new Button() { Text = "Обновить", Left = 148, Top = 19, Width = 80, Height = 26 };
            bRef.Click += delegate { RefreshPorts(); };
            Label lB = new Label() { Text = "Baud:", Left = 240, Top = 24, AutoSize = true };
            _tbBaud = new TextBox() { Text = "115200", Left = 280, Top = 20, Width = 70 };
            _btnConnect = new Button() { Text = "Подключить", Left = 362, Top = 19, Width = 100, Height = 26 };
            _btnConnect.Click += delegate { ToggleConnect(); };
            Button bDtr = new Button() { Text = "Сброс DTR", Left = 468, Top = 19, Width = 85, Height = 26 };
            bDtr.Click += delegate { DtrReset(); };
            _lblStatus = new Label() { Text = "Отключено", Left = 570, Top = 24, AutoSize = true, Font = new Font("Consolas", 9.5f, FontStyle.Bold) };
            gbConn.Controls.AddRange(new Control[] { lP, _cbPort, bRef, lB, _tbBaud, _btnConnect, bDtr, _lblStatus });

            TableLayoutPanel split = new TableLayoutPanel();
            split.Dock = DockStyle.Fill;
            split.ColumnCount = 2;
            split.RowCount = 1;
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 365f));
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));

            Panel left = new Panel() { Dock = DockStyle.Fill, AutoScroll = true };
            Panel right = new Panel() { Dock = DockStyle.Fill };

            // Мнемосхема
            GroupBox gbLamp = new GroupBox() { Text = "Состояние устройства (из UART)", Left = 2, Top = 4, Width = 352, Height = 190 };
            _lampPanel = new Panel() { Left = 10, Top = 20, Width = 68, Height = 160, BackColor = Color.FromArgb(31, 41, 51) };
            _lampPanel.Paint += PaintLamps;
            gbLamp.Controls.Add(_lampPanel);

            int ry = 22;
            _lblMode = AddKv(gbLamp, "Режим:", 88, ry); ry += 22;
            _lblEng = AddKv(gbLamp, "Движок:", 88, ry); ry += 22;
            _lblPhase = AddKv(gbLamp, "Фаза:", 88, ry); ry += 22;
            _lblCnt = AddKv(gbLamp, "Счёт/Шаг:", 88, ry); ry += 22;
            _lblOcr = AddKv(gbLamp, "OCR1A:", 88, ry); ry += 22;
            _lblT = AddKv(gbLamp, "T (Timer2):", 88, ry); ry += 24;
            _lblStats = new Label() { Left = 88, Top = ry, Width = 256, Height = 20, Font = new Font("Consolas", 8.5f), Text = "RAW=0 IGN=0 ACC=0 DROP=0" };
            gbLamp.Controls.Add(_lblStats);

            // Таймер 1
            GroupBox gbEng = new GroupBox() { Text = "Таймер 1: движок и соотношение (G:Y:R:RY)", Left = 2, Top = 200, Width = 352, Height = 152 };
            _rbTick = new RadioButton() { Text = "TICK (/256 + счётчик)", Left = 10, Top = 20, Width = 160, Checked = true };
            _rbDirect = new RadioButton() { Text = "DIRECT (/1024 OCR1A)", Left = 175, Top = 20, Width = 165 };
            _rbTick.CheckedChanged += delegate { UpdatePreview(); };
            _rbDirect.CheckedChanged += delegate { UpdatePreview(); };
            gbEng.Controls.Add(_rbTick);
            gbEng.Controls.Add(_rbDirect);

            gbEng.Controls.Add(new Label() { Text = "BASE:", Left = 10, Top = 49, AutoSize = true });
            _tbBase = new TextBox() { Text = "1000", Left = 50, Top = 46, Width = 50 };
            gbEng.Controls.Add(new Label() { Text = "G:", Left = 110, Top = 49, AutoSize = true });
            _tbG = new TextBox() { Text = "4", Left = 128, Top = 46, Width = 32 };
            gbEng.Controls.Add(new Label() { Text = "Y:", Left = 166, Top = 49, AutoSize = true });
            _tbY = new TextBox() { Text = "2", Left = 182, Top = 46, Width = 32 };
            gbEng.Controls.Add(new Label() { Text = "R:", Left = 220, Top = 49, AutoSize = true });
            _tbR = new TextBox() { Text = "2", Left = 236, Top = 46, Width = 32 };
            gbEng.Controls.Add(new Label() { Text = "RY:", Left = 274, Top = 49, AutoSize = true });
            _tbRY = new TextBox() { Text = "1", Left = 298, Top = 46, Width = 32 };
            EventHandler prevH = delegate { UpdatePreview(); };
            _tbBase.TextChanged += prevH; _tbG.TextChanged += prevH; _tbY.TextChanged += prevH; _tbR.TextChanged += prevH; _tbRY.TextChanged += prevH;

            _lblPreview = new Label() { Left = 10, Top = 74, Width = 332, Height = 36, Font = new Font("Consolas", 7.8f), ForeColor = Color.FromArgb(51, 78, 104) };
            Button bApplyEng = new Button() { Text = "Применить ENGINE/BASE/RATIO", Left = 10, Top = 114, Width = 198, Height = 26 };
            bApplyEng.Click += delegate { ApplyTiming(); };
            Button bP1 = new Button() { Text = "4:2:2:1", Left = 214, Top = 114, Width = 62, Height = 26 };
            bP1.Click += delegate { _tbG.Text = "4"; _tbY.Text = "2"; _tbR.Text = "2"; _tbRY.Text = "1"; };
            Button bP2 = new Button() { Text = "2:1:4:1", Left = 280, Top = 114, Width = 62, Height = 26 };
            bP2.Click += delegate { _tbG.Text = "2"; _tbY.Text = "1"; _tbR.Text = "4"; _tbRY.Text = "1"; };
            gbEng.Controls.AddRange(new Control[] { _tbBase, _tbG, _tbY, _tbR, _tbRY, _lblPreview, bApplyEng, bP1, bP2 });

            // Мигание зелёного
            GroupBox gbBl = new GroupBox() { Text = "ГОСТ-мигание зелёного (GREEN_BLINK)", Left = 2, Top = 358, Width = 352, Height = 58 };
            _chkBlink = new CheckBox() { Text = "Вкл", Left = 10, Top = 24, Width = 50, Checked = true };
            gbBl.Controls.Add(new Label() { Text = "Пар:", Left = 68, Top = 26, AutoSize = true });
            _tbBlinkPairs = new TextBox() { Text = "3", Left = 100, Top = 23, Width = 36 };
            gbBl.Controls.Add(new Label() { Text = "мс:", Left = 148, Top = 26, AutoSize = true });
            _tbBlinkMs = new TextBox() { Text = "400", Left = 175, Top = 23, Width = 48 };
            Button bBl = new Button() { Text = "Применить", Left = 246, Top = 21, Width = 94, Height = 26 };
            bBl.Click += delegate { ApplyBlink(); };
            gbBl.Controls.AddRange(new Control[] { _chkBlink, _tbBlinkPairs, _tbBlinkMs, bBl });

            // Режимы
            GroupBox gbMode = new GroupBox() { Text = "Режимы, кнопка и автономность", Left = 2, Top = 422, Width = 352, Height = 128 };
            string[] modes = new string[] { "AUTO", "MANUAL", "NIGHT", "FAULT" };
            for (int i = 0; i < modes.Length; i++)
            {
                string m = modes[i];
                Button bm = new Button() { Text = m, Left = 10 + i * 84, Top = 22, Width = 80, Height = 26 };
                bm.Click += delegate { SendCmd("MODE " + m); };
                gbMode.Controls.Add(bm);
            }
            AddCmdBtn(gbMode, "NEXT", 10, 56, 62, "NEXT");
            AddCmdBtn(gbMode, "BTN", 76, 56, 54, "BTN");
            AddCmdBtn(gbMode, "RESETCNT", 134, 56, 78, "RESETCNT");
            AddCmdBtn(gbMode, "GET", 216, 56, 56, "GET");
            AddCmdBtn(gbMode, "REGS", 276, 56, 66, "REGS");

            AddCmdBtn(gbMode, "IRQ", 10, 90, 56, "INPUT IRQ");
            AddCmdBtn(gbMode, "POLL", 70, 90, 56, "INPUT POLL");
            _chkTrace = new CheckBox() { Text = "TRACE", Left = 136, Top = 94, Width = 66 };
            _chkTrace.CheckedChanged += delegate { if (_sp != null && _sp.IsOpen) SendCmd(_chkTrace.Checked ? "TRACE 1" : "TRACE 0"); };
            gbMode.Controls.Add(_chkTrace);
            gbMode.Controls.Add(new Label() { Text = "STALL:", Left = 204, Top = 95, AutoSize = true });
            _tbStall = new TextBox() { Text = "3000", Left = 248, Top = 91, Width = 46 };
            Button bStall = new Button() { Text = "мс", Left = 298, Top = 90, Width = 44, Height = 26 };
            bStall.Click += delegate { SendCmd("STALL " + _tbStall.Text.Trim()); };
            gbMode.Controls.Add(_tbStall);
            gbMode.Controls.Add(bStall);

            left.Controls.AddRange(new Control[] { gbLamp, gbEng, gbBl, gbMode });

            // Правая сторона: график UART + журнал
            GroupBox gbChart = new GroupBox() { Text = "Временная диаграмма UART-событий (не измерение Saleae!)", Dock = DockStyle.Top, Height = 152 };
            _chartPanel = new Panel() { Dock = DockStyle.Fill, BackColor = Color.FromArgb(248, 250, 252) };
            _chartPanel.Paint += PaintChart;
            gbChart.Controls.Add(_chartPanel);

            GroupBox gbLog = new GroupBox() { Text = "Журнал UART0 (TRAFFIC/2)", Dock = DockStyle.Fill };
            _lblRegs = new Label() { Dock = DockStyle.Top, Height = 20, Font = new Font("Consolas", 8f), ForeColor = Color.FromArgb(51, 78, 104), Text = "REGS: (нет данных)" };
            _workLog = new TextBox() { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, WordWrap = false, Font = new Font("Consolas", 9f), BackColor = Color.FromArgb(15, 23, 42), ForeColor = Color.FromArgb(226, 232, 240) };
            Panel rawBar = new Panel() { Dock = DockStyle.Bottom, Height = 34 };
            Label lCmd = new Label() { Text = "Команда:", Left = 4, Top = 9, AutoSize = true };
            _tbRaw = new TextBox() { Left = 68, Top = 6, Width = 340, Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top };
            _tbRaw.KeyDown += delegate(object s, KeyEventArgs e) { if (e.KeyCode == Keys.Enter) { e.SuppressKeyPress = true; SendRaw(); } };
            Button bSend = new Button() { Text = "Отправить", Left = 416, Top = 5, Width = 84, Height = 25, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bSend.Click += delegate { SendRaw(); };
            Button bSave = new Button() { Text = "Сохранить", Left = 504, Top = 5, Width = 84, Height = 25, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bSave.Click += delegate { SaveLog(_workLog, "p01_uart.log"); };
            Button bClr = new Button() { Text = "Очистить", Left = 592, Top = 5, Width = 78, Height = 25, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bClr.Click += delegate { _workLog.Clear(); };
            rawBar.Resize += delegate
            {
                int rw = rawBar.ClientSize.Width;
                bClr.Left = rw - 82;
                bSave.Left = bClr.Left - 88;
                bSend.Left = bSave.Left - 88;
                _tbRaw.Width = Math.Max(80, bSend.Left - _tbRaw.Left - 6);
            };
            rawBar.Controls.AddRange(new Control[] { lCmd, _tbRaw, bSend, bSave, bClr });
            gbLog.Controls.Add(_workLog);
            gbLog.Controls.Add(_lblRegs);
            gbLog.Controls.Add(rawBar);

            right.Controls.Add(gbLog);
            right.Controls.Add(gbChart);

            split.Controls.Add(left, 0, 0);
            split.Controls.Add(right, 1, 0);
            page.Controls.Add(split);
            page.Controls.Add(gbConn);
        }

        private void BuildFlashTab(TabPage page, string baseDir)
        {
            page.Padding = new Padding(8);

            // Детектор инструментов
            GroupBox gbTools = new GroupBox() { Text = "Обнаруженные инструменты (arduino-cli / Arduino IDE / avrdude)", Dock = DockStyle.Top, Height = 148 };
            _lblCliSt = AddToolRow(gbTools, "arduino-cli:", 24, out _tbCli, delegate { BrowseExe(_tbCli, _lblCliSt, false); });
            _lblIdeSt = AddToolRow(gbTools, "Arduino IDE:", 54, out _tbIde, delegate { BrowseExe(_tbIde, _lblIdeSt, false); });
            _lblDudeSt = AddToolRow(gbTools, "avrdude:", 84, out _tbDude, delegate { BrowseExe(_tbDude, _lblDudeSt, true); });
            Label lConf = new Label() { Text = "avrdude.conf:", Left = 10, Top = 117, Width = 86 };
            _tbDudeConf = new TextBox() { Left = 200, Top = 113, Width = 680, Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top };
            Button bRescan = new Button() { Text = "Пересканировать", Left = 890, Top = 112, Width = 130, Height = 24, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bRescan.Click += delegate { ScanTools(); };
            gbTools.Controls.AddRange(new Control[] { lConf, _tbDudeConf, bRescan });

            // Проект и порт
            GroupBox gbCfg = new GroupBox() { Text = "Проект, профиль и порт", Dock = DockStyle.Top, Height = 142 };
            gbCfg.Controls.Add(new Label() { Text = "Папка скетча:", Left = 10, Top = 26, AutoSize = true });
            _tbSketch = new TextBox() { Left = 165, Top = 22, Width = 755, Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top, Text = ToolDetector.FindSketchDir(baseDir) };
            Button bSk = new Button() { Text = "Обзор...", Left = 928, Top = 21, Width = 92, Height = 24, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bSk.Click += delegate
            {
                using (FolderBrowserDialog fbd = new FolderBrowserDialog())
                {
                    if (fbd.ShowDialog() == DialogResult.OK) _tbSketch.Text = fbd.SelectedPath;
                }
            };
            gbCfg.Controls.Add(new Label() { Text = "Файл .hex (avrdude):", Left = 10, Top = 56, AutoSize = true });
            _tbHex = new TextBox() { Left = 165, Top = 52, Width = 755, Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top };
            Button bHx = new Button() { Text = "Обзор...", Left = 928, Top = 51, Width = 92, Height = 24, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bHx.Click += delegate
            {
                using (OpenFileDialog ofd = new OpenFileDialog())
                {
                    ofd.Filter = "Intel HEX (*.hex)|*.hex|All files (*.*)|*.*";
                    if (ofd.ShowDialog() == DialogResult.OK) _tbHex.Text = ofd.FileName;
                }
            };
            gbCfg.Controls.Add(new Label() { Text = "FQBN (MiniCore):", Left = 10, Top = 86, AutoSize = true });
            _tbFqbn = new TextBox() { Left = 165, Top = 82, Width = 855, Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top, Text = DefaultFqbn };
            gbCfg.Controls.Add(new Label() { Text = "COM-порт:", Left = 10, Top = 115, AutoSize = true });
            _cbFlashPort = new ComboBox() { Left = 85, Top = 111, Width = 90 };
            Button bRef2 = new Button() { Text = "Обновить порты", Left = 182, Top = 110, Width = 120, Height = 24 };
            bRef2.Click += delegate { RefreshPorts(); };
            _chkReconnect = new CheckBox() { Text = "Автоподключать вкладку «Работа» после успешной загрузки", Left = 322, Top = 114, AutoSize = true, Checked = true };
            gbCfg.Controls.AddRange(new Control[] { _tbSketch, bSk, _tbHex, bHx, _tbFqbn, _cbFlashPort, bRef2, _chkReconnect });

            // Действия
            GroupBox gbAct = new GroupBox() { Text = "Действия (COM-порт вкладки «Работа» освобождается автоматически)", Dock = DockStyle.Top, Height = 118 };
            gbAct.Controls.Add(new Label() { Text = "arduino-cli:", Left = 10, Top = 26, Width = 90 });
            AddActionBtn(gbAct, "Проверить MiniCore", 104, 21, 140, delegate { CliCheckCore(); });
            AddActionBtn(gbAct, "Собрать (Compile)", 250, 21, 140, delegate { CliRun(false, false); });
            AddActionBtn(gbAct, "Собрать и прошить", 396, 21, 145, delegate { CliRun(true, false); });
            AddActionBtn(gbAct, "Только прошить", 547, 21, 130, delegate { CliRun(true, true); });

            gbAct.Controls.Add(new Label() { Text = "Arduino IDE:", Left = 10, Top = 56, Width = 90 });
            AddActionBtn(gbAct, "Открыть скетч в Arduino IDE", 104, 51, 220, delegate { LaunchIde(); });

            gbAct.Controls.Add(new Label() { Text = "avrdude:", Left = 10, Top = 86, Width = 90 });
            AddActionBtn(gbAct, "Тест UART (Urclock -n)", 104, 81, 165, delegate { DudeCheck("urclock"); });
            AddActionBtn(gbAct, "Тест USBasp (-n)", 275, 81, 140, delegate { DudeCheck("usbasp"); });
            AddActionBtn(gbAct, "Прошить .hex (Urclock)", 421, 81, 165, delegate { DudeFlashHex(); });
            Button bStop = new Button() { Text = "Стоп", Left = 928, Top = 81, Width = 92, Height = 26, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bStop.Click += delegate { StopFlash(); };
            gbAct.Controls.Add(bStop);

            // Консоль
            GroupBox gbOut = new GroupBox() { Text = "Консоль инструментов", Dock = DockStyle.Fill };
            _flashLog = new TextBox() { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, WordWrap = true, Font = new Font("Consolas", 9f), BackColor = Color.FromArgb(15, 23, 42), ForeColor = Color.FromArgb(226, 232, 240) };
            Panel fBot = new Panel() { Dock = DockStyle.Bottom, Height = 32 };
            Button bfSave = new Button() { Text = "Сохранить лог", Left = 820, Top = 4, Width = 105, Height = 24, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bfSave.Click += delegate { SaveLog(_flashLog, "p01_flash.log"); };
            Button bfClr = new Button() { Text = "Очистить", Left = 930, Top = 4, Width = 90, Height = 24, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            bfClr.Click += delegate { _flashLog.Clear(); };
            fBot.Controls.AddRange(new Control[] { bfSave, bfClr });
            gbOut.Controls.Add(_flashLog);
            gbOut.Controls.Add(fBot);

            page.Controls.Add(gbOut);
            page.Controls.Add(gbAct);
            page.Controls.Add(gbCfg);
            page.Controls.Add(gbTools);
        }

        private Label AddKv(Control parent, string key, int x, int y)
        {
            parent.Controls.Add(new Label() { Text = key, Left = x, Top = y, Width = 80 });
            Label v = new Label() { Text = "—", Left = x + 84, Top = y, Width = 172, Font = new Font("Consolas", 9.5f, FontStyle.Bold) };
            parent.Controls.Add(v);
            return v;
        }

        private void AddCmdBtn(Control parent, string text, int x, int y, int w, string cmd)
        {
            Button b = new Button() { Text = text, Left = x, Top = y, Width = w, Height = 26 };
            b.Click += delegate { SendCmd(cmd); };
            parent.Controls.Add(b);
        }

        private void AddActionBtn(Control parent, string text, int x, int y, int w, EventHandler handler)
        {
            Button b = new Button() { Text = text, Left = x, Top = y, Width = w, Height = 26 };
            b.Click += handler;
            parent.Controls.Add(b);
        }

        private Label AddToolRow(GroupBox gb, string title, int y, out TextBox tbPath, EventHandler onBrowse)
        {
            gb.Controls.Add(new Label() { Text = title, Left = 10, Top = y + 3, Width = 86, Font = new Font("Segoe UI", 9f, FontStyle.Bold) });
            Label st = new Label() { Text = "...", Left = 100, Top = y + 3, Width = 92, Font = new Font("Segoe UI", 9f, FontStyle.Bold) };
            tbPath = new TextBox() { Left = 200, Top = y, Width = 680, Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top };
            Button br = new Button() { Text = "Обзор...", Left = 890, Top = y - 1, Width = 130, Height = 24, Anchor = AnchorStyles.Right | AnchorStyles.Top };
            br.Click += onBrowse;
            gb.Controls.AddRange(new Control[] { st, tbPath, br });
            return st;
        }

        private void BrowseExe(TextBox target, Label statusLbl, bool isDude)
        {
            using (OpenFileDialog ofd = new OpenFileDialog())
            {
                if (ofd.ShowDialog() == DialogResult.OK)
                {
                    target.Text = ofd.FileName;
                    statusLbl.Text = "ВЫБРАН";
                    statusLbl.ForeColor = Color.FromArgb(27, 127, 55);
                    if (isDude) _tbDudeConf.Text = ToolDetector.FindAvrdudeConf(ofd.FileName);
                }
            }
        }

        private void RefreshPorts()
        {
            string[] ports = SerialPort.GetPortNames();
            Array.Sort(ports);
            string cur1 = _cbPort.Text;
            string cur2 = _cbFlashPort.Text;
            _cbPort.Items.Clear();
            _cbFlashPort.Items.Clear();
            foreach (string p in ports)
            {
                _cbPort.Items.Add(p);
                _cbFlashPort.Items.Add(p);
            }
            if (ports.Length > 0)
            {
                _cbPort.Text = string.IsNullOrEmpty(cur1) ? ports[0] : cur1;
                _cbFlashPort.Text = string.IsNullOrEmpty(cur2) ? ports[0] : cur2;
            }
            else
            {
                if (string.IsNullOrEmpty(cur1)) _cbPort.Text = "COM4";
                if (string.IsNullOrEmpty(cur2)) _cbFlashPort.Text = "COM4";
            }
        }

        private void UpdatePreview()
        {
            int b, g, y, r, ry;
            if (!int.TryParse(_tbBase.Text.Trim(), out b) ||
                !int.TryParse(_tbG.Text.Trim(), out g) ||
                !int.TryParse(_tbY.Text.Trim(), out y) ||
                !int.TryParse(_tbR.Text.Trim(), out r) ||
                !int.TryParse(_tbRY.Text.Trim(), out ry))
            {
                _lblPreview.Text = "Введите целые числа для BASE и RATIO.";
                return;
            }
            string msg;
            bool ok = TrafficProtocol.CalcPreview(_rbTick.Checked ? "TICK" : "DIRECT", b, g, y, r, ry, out msg);
            _lblPreview.Text = (ok ? "OK: " : "ОШИБКА: ") + msg;
        }

        private void PaintLamps(object sender, PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            string b = _state.Bits ?? "000";
            bool rOn = b.Length == 3 && b[0] == '1';
            bool yOn = b.Length == 3 && b[1] == '1';
            bool gOn = b.Length == 3 && b[2] == '1';
            using (Brush brR = new SolidBrush(rOn ? Color.FromArgb(239, 68, 68) : Color.FromArgb(64, 16, 16)))
            using (Brush brY = new SolidBrush(yOn ? Color.FromArgb(250, 204, 21) : Color.FromArgb(64, 56, 16)))
            using (Brush brG = new SolidBrush(gOn ? Color.FromArgb(34, 197, 94) : Color.FromArgb(16, 56, 24)))
            using (Pen pen = new Pen(Color.FromArgb(100, 116, 139), 1.5f))
            {
                g.FillEllipse(brR, 12, 10, 44, 44); g.DrawEllipse(pen, 12, 10, 44, 44);
                g.FillEllipse(brY, 12, 58, 44, 44); g.DrawEllipse(pen, 12, 58, 44, 44);
                g.FillEllipse(brG, 12, 106, 44, 44); g.DrawEllipse(pen, 12, 106, 44, 44);
            }
        }

        private void PaintChart(object sender, PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = Math.Max(100, _chartPanel.ClientSize.Width);
            int h = Math.Max(80, _chartPanel.ClientSize.Height);
            string[] names = new string[] { "R (D8)", "Y (D7)", "G (D4)" };
            Color[] cols = new Color[] { Color.FromArgb(220, 38, 38), Color.FromArgb(202, 138, 4), Color.FromArgb(22, 163, 74) };
            float lp = 56f, rp = 10f;
            float pw = Math.Max(10f, w - lp - rp);
            float lh = (h - 22f) / 3f;

            using (Font f = new Font("Consolas", 8f, FontStyle.Bold))
            using (Pen dash = new Pen(Color.FromArgb(203, 213, 225), 1f))
            {
                dash.DashStyle = System.Drawing.Drawing2D.DashStyle.Dot;
                for (int i = 0; i < 3; i++)
                {
                    float yLow = 6f + i * lh + lh - 5f;
                    using (Brush br = new SolidBrush(cols[i]))
                        g.DrawString(names[i], f, br, 6f, yLow - lh / 2f - 4f);
                    g.DrawLine(dash, lp, yLow, w - rp, yLow);
                }
            }

            if (_history.Count < 2)
            {
                g.DrawString("Ожидание UART-событий EV / STATE...", Font, Brushes.SlateGray, lp + 20, h / 2f - 8);
                return;
            }
            long t0 = _history[0].TMs;
            long t1 = Math.Max(t0 + 1, _history[_history.Count - 1].TMs);
            float span = (float)(t1 - t0);
            for (int lane = 0; lane < 3; lane++)
            {
                float yLow = 6f + lane * lh + lh - 5f;
                float yHi = 6f + lane * lh + 5f;
                using (Pen p = new Pen(cols[lane], 2f))
                {
                    for (int i = 1; i < _history.Count; i++)
                    {
                        float x0 = lp + ((_history[i - 1].TMs - t0) / span) * pw;
                        float x1 = lp + ((_history[i].TMs - t0) / span) * pw;
                        float y0 = (_history[i - 1].Bits[lane] == '1') ? yHi : yLow;
                        float y1 = (_history[i].Bits[lane] == '1') ? yHi : yLow;
                        g.DrawLine(p, x0, y0, x1, y0);
                        g.DrawLine(p, x1, y0, x1, y1);
                    }
                }
            }
            using (Font ft = new Font("Consolas", 8f))
            {
                g.DrawString(t0 + " мс", ft, Brushes.DarkSlateGray, lp, h - 16);
                string endS = t1 + " мс (UART)";
                SizeF sz = g.MeasureString(endS, ft);
                g.DrawString(endS, ft, Brushes.DarkSlateGray, w - rp - sz.Width, h - 16);
            }
        }

        private void AppendLog(TextBox tb, string line)
        {
            if (tb.TextLength > 80000) tb.Text = tb.Text.Substring(40000);
            tb.AppendText(line + Environment.NewLine);
        }

        private void SaveLog(TextBox tb, string defName)
        {
            using (SaveFileDialog sfd = new SaveFileDialog())
            {
                sfd.FileName = defName;
                sfd.Filter = "Log files (*.log;*.txt)|*.log;*.txt|All files (*.*)|*.*";
                if (sfd.ShowDialog() == DialogResult.OK)
                    File.WriteAllText(sfd.FileName, tb.Text, new UTF8Encoding(false));
            }
        }

        private void ToggleConnect()
        {
            if (_sp != null && _sp.IsOpen) Disconnect();
            else Connect();
        }

        private void Connect()
        {
            string port = TrafficProtocol.NormalizePort(_cbPort.Text);
            if (string.IsNullOrEmpty(port)) { MessageBox.Show("Укажите COM-порт."); return; }
            int baud;
            if (!int.TryParse(_tbBaud.Text.Trim(), out baud)) { MessageBox.Show("Некорректный baud."); return; }
            _cbPort.Text = port;
            _cbFlashPort.Text = port;
            try
            {
                SerialPort sp = new SerialPort(port, baud, Parity.None, 8, StopBits.One);
                sp.Handshake = Handshake.None;
                sp.NewLine = "\n";
                sp.DtrEnable = true;
                sp.RtsEnable = true;
                sp.Encoding = Encoding.ASCII;
                sp.DataReceived += OnSerialData;
                sp.Open();
                _sp = sp;
                _btnConnect.Text = "Отключить";
                _lblStatus.Text = "Подключено: " + port;
                AppendLog(_workLog, "# Подключено к " + port + " @ " + baud + " 8N1");
            }
            catch (Exception ex)
            {
                MessageBox.Show("Не удалось открыть " + port + ":\n" + ex.Message);
            }
        }

        private void Disconnect()
        {
            if (_sp != null)
            {
                try { _sp.DataReceived -= OnSerialData; } catch { }
                try { if (_sp.IsOpen) _sp.Close(); } catch { }
                try { _sp.Dispose(); } catch { }
                _sp = null;
                _btnConnect.Text = "Подключить";
                _lblStatus.Text = "Отключено";
                AppendLog(_workLog, "# Отключено");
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
                    if (ln.Length > 0)
                    {
                        lock (_rxLock) { _rxLines.Enqueue(ln); }
                    }
                }
            }
            catch { }
        }

        private void DtrReset()
        {
            if (_sp == null || !_sp.IsOpen) return;
            try
            {
                _sp.DtrEnable = false;
                Thread.Sleep(120);
                _sp.DtrEnable = true;
                AppendLog(_workLog, "# Импульс DTR отправлен");
            }
            catch (Exception ex) { AppendLog(_workLog, "# Ошибка DTR: " + ex.Message); }
        }

        private void SendCmd(string cmd)
        {
            if (_sp == null || !_sp.IsOpen)
            {
                MessageBox.Show("Сначала подключитесь к COM-порту.");
                return;
            }
            try
            {
                _sp.WriteLine(cmd.Trim());
                AppendLog(_workLog, "> " + cmd.Trim());
            }
            catch (Exception ex) { AppendLog(_workLog, "# Ошибка записи: " + ex.Message); }
        }

        private void SendRaw()
        {
            string c = _tbRaw.Text.Trim();
            if (c.Length > 0) { SendCmd(c); _tbRaw.Text = ""; }
        }

        private void ApplyTiming()
        {
            string eng = _rbTick.Checked ? "TICK" : "DIRECT";
            int b, g, y, r, ry;
            if (!int.TryParse(_tbBase.Text.Trim(), out b) ||
                !int.TryParse(_tbG.Text.Trim(), out g) ||
                !int.TryParse(_tbY.Text.Trim(), out y) ||
                !int.TryParse(_tbR.Text.Trim(), out r) ||
                !int.TryParse(_tbRY.Text.Trim(), out ry))
            {
                MessageBox.Show("BASE и RATIO должны быть целыми числами.");
                return;
            }
            string msg;
            if (!TrafficProtocol.CalcPreview(eng, b, g, y, r, ry, out msg))
            {
                MessageBox.Show(msg, "Ограничение");
                return;
            }
            SendCmd("ENGINE " + eng);
            SendCmd("BASE " + b);
            SendCmd(string.Format("RATIO {0} {1} {2} {3}", g, y, r, ry));
        }

        private void ApplyBlink()
        {
            int en = _chkBlink.Checked ? 1 : 0;
            SendCmd(string.Format("BLINK {0} {1} {2}", en, _tbBlinkPairs.Text.Trim(), _tbBlinkMs.Text.Trim()));
        }

        private void SyncUi()
        {
            _lblMode.Text = _state.Mode + " (" + _state.InputMode + ")";
            _lblEng.Text = _state.Engine + " (BASE " + _state.BaseMs + " мс)";
            _lblPhase.Text = _state.Phase;
            _lblCnt.Text = _state.CntCur + "/" + _state.CntTgt;
            _lblOcr.Text = string.Format("{0} (0x{0:X4})", _state.Ocr1A);
            _lblT.Text = _state.TMs + " мс";
            _lblStats.Text = string.Format("RAW={0} IGN={1} ACC={2} DROP={3}", _state.Raw, _state.Ign, _state.Acc, _state.Drop);
            _lampPanel.Invalidate();
            _chartPanel.Invalidate();
        }

        private void PushHistory(long tMs, string bits, string phase)
        {
            if (_history.Count > 0 && _history[_history.Count - 1].TMs > tMs) _history.Clear();
            _history.Add(new HistoryPoint(tMs, bits, phase));
            if (_history.Count > 120) _history.RemoveRange(0, _history.Count - 120);
        }

        private void PollQueues()
        {
            while (true)
            {
                string ln = null;
                lock (_rxLock) { if (_rxLines.Count > 0) ln = _rxLines.Dequeue(); }
                if (ln == null) break;
                AppendLog(_workLog, "< " + ln);
                if (TrafficProtocol.TryParseState(ln, _state) || TrafficProtocol.TryParseEv(ln, _state))
                {
                    PushHistory(_state.TMs, _state.Bits, _state.Phase);
                    SyncUi();
                }
                else if (TrafficProtocol.TryParseTick(ln, _state) || TrafficProtocol.TryParseBtnAcc(ln, _state) || TrafficProtocol.TryParseBounce(ln, _state))
                {
                    SyncUi();
                }
                else if (ln.StartsWith("REGS "))
                {
                    _lblRegs.Text = ln;
                }
            }

            while (true)
            {
                string fl = null;
                lock (_flLock) { if (_flLines.Count > 0) fl = _flLines.Dequeue(); }
                if (fl == null) break;
                if (fl == "__DONE_OK_RECONNECT__")
                {
                    _cbPort.Text = _cbFlashPort.Text;
                    Connect();
                }
                else
                {
                    AppendLog(_flashLog, fl);
                }
            }
        }

        private void ScanTools()
        {
            AppendLog(_flashLog, "# Поиск arduino-cli, Arduino IDE и avrdude...");
            ToolInfo cli, ide, dude;
            ToolDetector.Detect(out cli, out ide, out dude);

            if (cli.Found) { _tbCli.Text = cli.Path; _lblCliSt.Text = "НАЙДЕН"; _lblCliSt.ForeColor = Color.FromArgb(27, 127, 55); AppendLog(_flashLog, "[OK] arduino-cli: " + cli.Path + " | " + cli.Info); }
            else { _lblCliSt.Text = "НЕ НАЙДЕН"; _lblCliSt.ForeColor = Color.FromArgb(180, 35, 24); AppendLog(_flashLog, "[--] arduino-cli не обнаружен"); }

            if (ide.Found) { _tbIde.Text = ide.Path; _lblIdeSt.Text = "НАЙДЕНА"; _lblIdeSt.ForeColor = Color.FromArgb(27, 127, 55); AppendLog(_flashLog, "[OK] Arduino IDE: " + ide.Path + " | " + ide.Info); }
            else { _lblIdeSt.Text = "НЕ НАЙДЕНА"; _lblIdeSt.ForeColor = Color.FromArgb(180, 35, 24); AppendLog(_flashLog, "[--] Arduino IDE не обнаружена"); }

            if (dude.Found) { _tbDude.Text = dude.Path; _tbDudeConf.Text = dude.Conf; _lblDudeSt.Text = "НАЙДЕН"; _lblDudeSt.ForeColor = Color.FromArgb(27, 127, 55); AppendLog(_flashLog, "[OK] avrdude: " + dude.Path + " | " + dude.Info); }
            else { _lblDudeSt.Text = "НЕ НАЙДЕН"; _lblDudeSt.ForeColor = Color.FromArgb(180, 35, 24); AppendLog(_flashLog, "[--] avrdude не обнаружен"); }
        }

        private static string QuoteArg(string a)
        {
            if (a.IndexOf(' ') >= 0 && !a.StartsWith("\"")) return "\"" + a + "\"";
            return a;
        }

        private void RunProcess(string exe, string[] args, bool releasePort, bool reconnect)
        {
            if (_flashRunning) { MessageBox.Show("Дождитесь завершения текущего процесса."); return; }
            if (string.IsNullOrEmpty(exe) || !File.Exists(exe)) { MessageBox.Show("Файл инструмента не найден: " + exe); return; }
            if (releasePort && _sp != null && _sp.IsOpen) { AppendLog(_flashLog, "# Освобождение COM-порта вкладки «Работа»..."); Disconnect(); }

            StringBuilder argStr = new StringBuilder();
            for (int i = 0; i < args.Length; i++)
            {
                if (i > 0) argStr.Append(' ');
                argStr.Append(QuoteArg(args[i]));
            }
            string fullArgs = argStr.ToString();
            AppendLog(_flashLog, "\r\n>> " + QuoteArg(exe) + " " + fullArgs);

            _flashRunning = true;
            _reconnectAfter = reconnect;
            ThreadPool.QueueUserWorkItem(delegate
            {
                int rc = -1;
                try
                {
                    ProcessStartInfo psi = new ProcessStartInfo(exe, fullArgs);
                    psi.UseShellExecute = false;
                    psi.CreateNoWindow = true;
                    psi.RedirectStandardOutput = true;
                    psi.RedirectStandardError = true;
                    psi.StandardOutputEncoding = Encoding.UTF8;
                    psi.StandardErrorEncoding = Encoding.UTF8;
                    using (Process p = new Process())
                    {
                        p.StartInfo = psi;
                        p.OutputDataReceived += delegate(object s, DataReceivedEventArgs ev) { if (ev.Data != null) lock (_flLock) { _flLines.Enqueue(ev.Data); } };
                        p.ErrorDataReceived += delegate(object s, DataReceivedEventArgs ev) { if (ev.Data != null) lock (_flLock) { _flLines.Enqueue(ev.Data); } };
                        _flashProc = p;
                        p.Start();
                        p.BeginOutputReadLine();
                        p.BeginErrorReadLine();
                        p.WaitForExit();
                        rc = p.ExitCode;
                    }
                }
                catch (Exception ex) { lock (_flLock) { _flLines.Enqueue("[ERROR] " + ex.Message); } }
                finally
                {
                    _flashProc = null;
                    _flashRunning = false;
                    lock (_flLock)
                    {
                        _flLines.Enqueue("# Завершено (exit code = " + rc + ")");
                        if (rc == 0 && _reconnectAfter) _flLines.Enqueue("__DONE_OK_RECONNECT__");
                    }
                }
            });
        }

        private void StopFlash()
        {
            Process p = _flashProc;
            if (p != null) { try { if (!p.HasExited) p.Kill(); } catch { } }
        }

        private void CliCheckCore() { RunProcess(_tbCli.Text.Trim(), new string[] { "core", "list" }, false, false); }

        private void CliRun(bool upload, bool skipCompile)
        {
            string sk = _tbSketch.Text.Trim();
            if (string.IsNullOrEmpty(sk) || !Directory.Exists(sk)) { MessageBox.Show("Укажите папку скетча."); return; }
            string fqbn = _tbFqbn.Text.Trim();
            string port = TrafficProtocol.NormalizePort(_cbFlashPort.Text);
            _cbFlashPort.Text = port;
            if (!upload) RunProcess(_tbCli.Text.Trim(), new string[] { "compile", "--fqbn", fqbn, sk }, false, false);
            else if (skipCompile) RunProcess(_tbCli.Text.Trim(), new string[] { "upload", "-p", port, "--fqbn", fqbn, sk, "--verbose" }, true, _chkReconnect.Checked);
            else RunProcess(_tbCli.Text.Trim(), new string[] { "compile", "-u", "-p", port, "--fqbn", fqbn, sk }, true, _chkReconnect.Checked);
        }

        private void LaunchIde()
        {
            string ide = _tbIde.Text.Trim();
            if (string.IsNullOrEmpty(ide) || !File.Exists(ide)) { MessageBox.Show("Arduino IDE не найдена."); return; }
            string sk = _tbSketch.Text.Trim();
            string target = sk;
            if (Directory.Exists(sk))
            {
                string ino = Path.Combine(sk, Path.GetFileName(sk) + ".ino");
                if (File.Exists(ino)) target = ino;
            }
            try { Process.Start(ide, string.IsNullOrEmpty(target) ? "" : QuoteArg(target)); AppendLog(_flashLog, "# Запущена Arduino IDE: " + target); }
            catch (Exception ex) { MessageBox.Show("Ошибка запуска IDE: " + ex.Message); }
        }

        private List<string> DudePrefix()
        {
            List<string> args = new List<string>();
            string conf = _tbDudeConf.Text.Trim();
            if (!string.IsNullOrEmpty(conf) && File.Exists(conf)) { args.Add("-C"); args.Add(conf); }
            return args;
        }

        private void DudeCheck(string mode)
        {
            List<string> a = DudePrefix();
            if (mode == "urclock")
            {
                string port = TrafficProtocol.NormalizePort(_cbFlashPort.Text);
                _cbFlashPort.Text = port;
                a.AddRange(new string[] { "-c", "urclock", "-p", "m328pb", "-P", port, "-b", "115200", "-n", "-v" });
                RunProcess(_tbDude.Text.Trim(), a.ToArray(), true, false);
            }
            else
            {
                a.AddRange(new string[] { "-c", "usbasp-clone", "-p", "m328pb", "-P", "usb", "-n", "-v" });
                RunProcess(_tbDude.Text.Trim(), a.ToArray(), false, false);
            }
        }

        private void DudeFlashHex()
        {
            string hx = _tbHex.Text.Trim();
            if (string.IsNullOrEmpty(hx) || !File.Exists(hx)) { MessageBox.Show("Выберите существующий .hex файл."); return; }
            string port = TrafficProtocol.NormalizePort(_cbFlashPort.Text);
            _cbFlashPort.Text = port;
            DialogResult dr = MessageBox.Show("Записать " + Path.GetFileName(hx) + " через " + port + " (urclock)?", "Подтверждение", MessageBoxButtons.YesNo, MessageBoxIcon.Warning);
            if (dr != DialogResult.Yes) return;
            List<string> a = DudePrefix();
            a.AddRange(new string[] { "-c", "urclock", "-p", "m328pb", "-P", port, "-b", "115200", "-D", "-xnometadata", "-U", "flash:w:" + hx + ":i" });
            RunProcess(_tbDude.Text.Trim(), a.ToArray(), true, _chkReconnect.Checked);
        }
    }

    public static class TrafficApp
    {
        public static void SelfTest()
        {
            if (TrafficProtocol.NormalizePort("4") != "COM4") throw new Exception("NormalizePort('4') failed");
            if (TrafficProtocol.NormalizePort("com12") != "COM12") throw new Exception("NormalizePort('com12') failed");
            DeviceState st = new DeviceState();
            if (!TrafficProtocol.TryParseState("STATE TICK AUTO GREEN 001 CNT=0/4 OCR1A=62499 BASE=1000 R=4:2:2:1 BLINK=3x400 IRQ RAW=7 IGN=1 ACC=6 DROP=0 T=1234", st))
                throw new Exception("TryParseState failed");
            if (st.Ocr1A != 62499 || st.Bits != "001" || st.Ign != 1) throw new Exception("State fields mismatch");
            string msg;
            if (TrafficProtocol.CalcPreview("DIRECT", 1000, 8, 4, 4, 2, out msg)) throw new Exception("DIRECT overflow check failed");
            if (!TrafficProtocol.CalcPreview("TICK", 1000, 4, 2, 2, 1, out msg)) throw new Exception("TICK preview failed");
        }

        [STAThread]
        public static void Run(string baseDir)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new TrafficForm(baseDir));
        }
    }
}
