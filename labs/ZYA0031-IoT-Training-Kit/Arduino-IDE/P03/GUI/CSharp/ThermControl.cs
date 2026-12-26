using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO.Ports;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace Kontakts.NanoP03
{
    public sealed class ThermState
    {
        public bool Running = true;
        public string Ctrl = "PID", Topology = "2HC", OutType = "PWM", Src = "NTC", Prog = "OFF", Fault = "NONE";
        public double TempC = 24.0, SpC = 35.0, Out1 = 0.0, Out2 = 0.0, PTerm = 0.0, ITerm = 0.0, DTerm = 0.0;
        public int P1 = 0, P2 = 0, Adc1 = 512, VccMv = 5000, Adc8 = 292;
        public double McuTempC = 25.0;
        public bool Act = false, Blk = false;
        public string RtcStr = "-";
    }

    public static class ThermProtocol
    {
        private static readonly CultureInfo Inv = CultureInfo.InvariantCulture;
        private static readonly Regex StateRe = new Regex(
            @"^STATE\s+(RUN|STOP)\s+(ONOFF|PID|MANUAL|AUTOTUNE)\s+(1H|1C|2HC|2ST)\s+(PWM|SLOW|RELAY)\s+" +
            @"SRC=(NTC|PLANT|SIM)\s+PROG=(OFF|SOAK|RAMP|SCHED)\s+FLT=(\S+)\s+" +
            @"TEMP=(-?\d+(?:\.\d+)?)\s+SP=(-?\d+(?:\.\d+)?)\s+OUT1=(-?\d+(?:\.\d+)?)\s+OUT2=(-?\d+(?:\.\d+)?)\s+" +
            @"P1=(\d+)\s+P2=(\d+)\s+ACT=([01])\s+BLK=([01])\s+P=(-?\d+(?:\.\d+)?)\s+I=(-?\d+(?:\.\d+)?)\s+D=(-?\d+(?:\.\d+)?)\s+ADC=(\d+)\s+T=(\d+)$");

        public static string NormalizePort(string value)
        {
            if (value == null) return "";
            string s = value.Trim();
            if (Regex.IsMatch(s, @"^\d+$")) return "COM" + s;
            Match m = Regex.Match(s, @"^com(\d+)$", RegexOptions.IgnoreCase);
            return m.Success ? ("COM" + m.Groups[1].Value) : s;
        }

        public static bool TryParseState(string line, ThermState st)
        {
            if (string.IsNullOrEmpty(line)) return false;
            Match m = StateRe.Match(line.Trim());
            if (!m.Success) return false;
            st.Running = m.Groups[1].Value == "RUN";
            st.Ctrl = m.Groups[2].Value; st.Topology = m.Groups[3].Value; st.OutType = m.Groups[4].Value;
            st.Src = m.Groups[5].Value; st.Prog = m.Groups[6].Value; st.Fault = m.Groups[7].Value;
            st.TempC = double.Parse(m.Groups[8].Value, Inv); st.SpC = double.Parse(m.Groups[9].Value, Inv);
            st.Out1 = double.Parse(m.Groups[10].Value, Inv); st.Out2 = double.Parse(m.Groups[11].Value, Inv);
            st.P1 = int.Parse(m.Groups[12].Value); st.P2 = int.Parse(m.Groups[13].Value);
            st.Act = m.Groups[14].Value == "1"; st.Blk = m.Groups[15].Value == "1";
            st.PTerm = double.Parse(m.Groups[16].Value, Inv); st.ITerm = double.Parse(m.Groups[17].Value, Inv);
            st.DTerm = double.Parse(m.Groups[18].Value, Inv); st.Adc1 = int.Parse(m.Groups[19].Value);
            return true;
        }
    }

    public sealed class ThermForm : Form
    {
        private SerialPort _sp;
        private readonly object _rxLock = new object();
        private readonly Queue<string> _rx = new Queue<string>();
        private readonly ThermState _st = new ThermState();
        private readonly List<double[]> _hist = new List<double[]>();
        private readonly System.Windows.Forms.Timer _tm;
        private ComboBox _cbPort;
        private Button _btnConn;
        private CheckBox _chkStream;
        private Label _lblTemp, _lblStatus;
        private TextBox _tbSp, _tbKp, _tbKi, _tbKd, _tbDel, _tbRaw, _log;
        private Panel _lamp, _plot;

        public ThermForm()
        {
            Text = "KONTAKTS | NANO-P03 THERM/1 (C# WinForms)";
            Size = new Size(1180, 780); StartPosition = FormStartPosition.CenterScreen; Font = new Font("Segoe UI", 9f);
            Panel hdr = new Panel() { Dock = DockStyle.Top, Height = 46, BackColor = Color.FromArgb(16, 42, 67) };
            hdr.Controls.Add(new Label() { Text = "KONTAKTS  |  NANO-P03 THERM/1 — Термостат и PID-регулятор (C# WinForms)", ForeColor = Color.White, Font = new Font("Segoe UI", 12f, FontStyle.Bold), Left = 12, Top = 11, AutoSize = true });

            Panel bar = new Panel() { Dock = DockStyle.Top, Height = 40 };
            _cbPort = new ComboBox() { Left = 10, Top = 8, Width = 86 };
            Button bRef = new Button() { Text = "Обновить", Left = 102, Top = 7, Width = 76, Height = 25 }; bRef.Click += delegate { RefreshPorts(); };
            _btnConn = new Button() { Text = "Подключить", Left = 184, Top = 7, Width = 92, Height = 25 };
            _btnConn.Click += delegate { if (_sp != null && _sp.IsOpen) Disconnect(); else Connect(); };
            _chkStream = new CheckBox() { Text = "Поток 250 мс", Left = 286, Top = 10, Width = 106, Checked = true };
            _chkStream.Click += delegate { if (_sp != null && _sp.IsOpen) SendCmd(_chkStream.Checked ? "STREAM 250" : "STREAM 0"); };
            bar.Controls.AddRange(new Control[] { _cbPort, bRef, _btnConn, _chkStream });
            int bx = 402;
            foreach (string c in new string[] { "RUN 1", "RUN 0", "ACK", "DIAG", "REGS" })
            {
                string cmd = c;
                Button b = new Button() { Text = cmd, Left = bx, Top = 7, Width = 62, Height = 25 };
                b.Click += delegate { SendCmd(cmd); }; bar.Controls.Add(b); bx += 66;
            }

            TableLayoutPanel split = new TableLayoutPanel() { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1 };
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 360f)); split.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));

            Panel left = new Panel() { Dock = DockStyle.Fill, AutoScroll = true };
            _lamp = new Panel() { Left = 10, Top = 10, Width = 56, Height = 134, BackColor = Color.FromArgb(31, 41, 51) };
            _lamp.Paint += PaintLamp;
            _lblTemp = new Label() { Left = 76, Top = 16, Width = 270, Height = 36, Font = new Font("Consolas", 18f, FontStyle.Bold), Text = "--.-- °C" };
            left.Controls.Add(_lamp); left.Controls.Add(_lblTemp);
            left.Controls.Add(new Label() { Left = 76, Top = 56, Width = 270, Text = "Кр=Нагрев  Жёлт=Активен  Зел=Охл/Ст2" });

            int ly = 154;
            ly = AddBtnRow(left, "TOP:", new string[] { "1H", "1C", "2HC", "2ST" }, "TOPOLOGY", ly);
            ly = AddBtnRow(left, "OUT:", new string[] { "PWM", "SLOW", "RELAY" }, "OUTTYPE", ly);
            ly = AddBtnRow(left, "CTRL:", new string[] { "ONOFF", "PID", "MANUAL" }, "CTRL", ly);
            ly = AddBtnRow(left, "SRC:", new string[] { "NTC", "PLANT", "SIM" }, "SENSOR", ly);

            left.Controls.Add(new Label() { Left = 10, Top = ly + 4, Width = 36, Text = "SP:" });
            _tbSp = new TextBox() { Left = 50, Top = ly, Width = 60, Text = "35.0" };
            Button bSp = new Button() { Left = 116, Top = ly - 1, Width = 68, Height = 25, Text = "Задать SP" };
            bSp.Click += delegate { SendCmd("SP " + _tbSp.Text.Trim()); };
            left.Controls.AddRange(new Control[] { _tbSp, bSp }); ly += 32;

            left.Controls.Add(new Label() { Left = 10, Top = ly + 4, Width = 36, Text = "PID:" });
            _tbKp = new TextBox() { Left = 50, Top = ly, Width = 54, Text = "12.0" };
            _tbKi = new TextBox() { Left = 108, Top = ly, Width = 54, Text = "0.40" };
            _tbKd = new TextBox() { Left = 166, Top = ly, Width = 54, Text = "4.0" };
            Button bPid = new Button() { Left = 226, Top = ly - 1, Width = 72, Height = 25, Text = "Прим. PID" };
            bPid.Click += delegate { SendCmd("PID " + _tbKp.Text.Trim() + " " + _tbKi.Text.Trim() + " " + _tbKd.Text.Trim()); };
            left.Controls.AddRange(new Control[] { _tbKp, _tbKi, _tbKd, bPid }); ly += 32;

            left.Controls.Add(new Label() { Left = 10, Top = ly + 4, Width = 44, Text = "DELAY:" });
            _tbDel = new TextBox() { Left = 58, Top = ly, Width = 140, Text = "0 0 0 2" };
            Button bDel = new Button() { Left = 204, Top = ly - 1, Width = 76, Height = 25, Text = "DELAY" };
            bDel.Click += delegate { SendCmd("DELAY " + _tbDel.Text.Trim()); };
            left.Controls.AddRange(new Control[] { _tbDel, bDel }); ly += 34;

            AddCmdBtn(left, "AUTOTUNE Старт", 10, ly, 126, "AUTOTUNE START 80 0.5");
            AddCmdBtn(left, "Прим. TL", 142, ly, 76, "AUTOTUNE APPLY TL");
            AddCmdBtn(left, "EEPROM SAVE", 224, ly, 108, "EEPROM SAVE");

            Panel right = new Panel() { Dock = DockStyle.Fill };
            _lblStatus = new Label() { Dock = DockStyle.Top, Height = 24, Font = new Font("Consolas", 9f, FontStyle.Bold), Text = "STATE: —" };
            _plot = new Panel() { Dock = DockStyle.Top, Height = 320, BackColor = Color.FromArgb(15, 23, 42) };
            _plot.Paint += PaintPlot;
            _log = new TextBox() { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, WordWrap = false, Font = new Font("Consolas", 8.5f), BackColor = Color.FromArgb(15, 23, 42), ForeColor = Color.FromArgb(226, 232, 240) };
            Panel rb = new Panel() { Dock = DockStyle.Bottom, Height = 32 };
            _tbRaw = new TextBox() { Left = 4, Top = 4, Width = 520 };
            Button bSend = new Button() { Text = "Отправить", Left = 530, Top = 3, Width = 84, Height = 25 };
            bSend.Click += delegate { if (_tbRaw.Text.Trim().Length > 0) { SendCmd(_tbRaw.Text.Trim()); _tbRaw.Text = ""; } };
            rb.Controls.AddRange(new Control[] { _tbRaw, bSend });
            right.Controls.AddRange(new Control[] { _log, _plot, _lblStatus, rb });

            split.Controls.Add(left, 0, 0); split.Controls.Add(right, 1, 0);
            Controls.AddRange(new Control[] { split, bar, hdr });

            RefreshPorts();
            _tm = new System.Windows.Forms.Timer() { Interval = 60 };
            _tm.Tick += delegate { PollRx(); }; _tm.Start();
            FormClosing += delegate { _tm.Stop(); Disconnect(); };
        }

        private int AddBtnRow(Panel p, string lbl, string[] vals, string pref, int y)
        {
            p.Controls.Add(new Label() { Left = 10, Top = y + 4, Width = 42, Text = lbl });
            int x = 56;
            foreach (string v in vals)
            {
                string val = v;
                Button b = new Button() { Left = x, Top = y, Width = 68, Height = 25, Text = val };
                b.Click += delegate { SendCmd(pref + " " + val); };
                p.Controls.Add(b); x += 72;
            }
            return y + 30;
        }

        private void AddCmdBtn(Panel p, string txt, int x, int y, int w, string cmd)
        {
            Button b = new Button() { Left = x, Top = y, Width = w, Height = 26, Text = txt };
            b.Click += delegate { SendCmd(cmd); }; p.Controls.Add(b);
        }

        private void RefreshPorts()
        {
            string[] ps = SerialPort.GetPortNames(); Array.Sort(ps);
            _cbPort.Items.Clear(); foreach (string s in ps) _cbPort.Items.Add(s);
            if (ps.Length > 0 && string.IsNullOrEmpty(_cbPort.Text)) _cbPort.Text = ps[0];
        }

        private void Connect()
        {
            string port = ThermProtocol.NormalizePort(_cbPort.Text);
            try
            {
                SerialPort sp = new SerialPort(port, 115200, Parity.None, 8, StopBits.One);
                sp.NewLine = "\n"; sp.DtrEnable = true; sp.RtsEnable = true; sp.Encoding = Encoding.ASCII;
                sp.DataReceived += delegate { try { while (sp.IsOpen && sp.BytesToRead > 0) { string l = sp.ReadLine().Trim(); if (l.Length > 0) lock (_rxLock) { _rx.Enqueue(l); } } } catch { } };
                sp.Open(); _sp = sp; _btnConn.Text = "Отключить";
                System.Windows.Forms.Timer t = new System.Windows.Forms.Timer() { Interval = 1800 };
                t.Tick += delegate { t.Stop(); t.Dispose(); if (_sp != null && _sp.IsOpen) { SendCmd("DIAG"); if (_chkStream.Checked) SendCmd("STREAM 250"); } };
                t.Start();
            }
            catch (Exception ex) { MessageBox.Show(ex.Message); }
        }

        private void Disconnect()
        {
            if (_sp != null) { try { _sp.WriteLine("STREAM 0"); _sp.Close(); _sp.Dispose(); } catch { } _sp = null; _btnConn.Text = "Подключить"; }
        }

        private void SendCmd(string c)
        {
            if (_sp == null || !_sp.IsOpen) return;
            try { _sp.WriteLine(c.Trim()); _log.AppendText("> " + c.Trim() + Environment.NewLine); } catch { }
        }

        private void PollRx()
        {
            while (true)
            {
                string ln = null; lock (_rxLock) { if (_rx.Count > 0) ln = _rx.Dequeue(); }
                if (ln == null) break;
                if (!(ln.StartsWith("STATE ") && _chkStream.Checked)) _log.AppendText("< " + ln + Environment.NewLine);
                if (ThermProtocol.TryParseState(ln, _st))
                {
                    if (_hist.Count >= 240) _hist.RemoveAt(0);
                    _hist.Add(new double[] { _st.TempC, _st.SpC, _st.Out1, _st.Out2 });
                    _lblTemp.Text = string.Format("{0:0.00} °C", _st.TempC);
                    _lblStatus.Text = string.Format("{0} | {1} | {2} | {3} | SP={4:0.0} OUT1={5:0.0}% OUT2={6:0.0}% | FLT={7}",
                        _st.Running ? "RUN" : "STOP", _st.Ctrl, _st.Topology, _st.OutType, _st.SpC, _st.Out1, _st.Out2, _st.Fault);
                    _lamp.Invalidate(); _plot.Invalidate();
                }
            }
        }

        private void PaintLamp(object s, PaintEventArgs e)
        {
            Graphics g = e.Graphics; g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            Color yc = (_st.Fault != "NONE") ? Color.Red : (_st.Blk ? Color.Orange : (_st.Act ? Color.Gold : Color.FromArgb(64, 56, 16)));
            using (Brush br = new SolidBrush(_st.P1 > 0 ? Color.FromArgb(239, 68, 68) : Color.FromArgb(64, 16, 16))) g.FillEllipse(br, 9, 6, 38, 38);
            using (Brush by = new SolidBrush(yc)) g.FillEllipse(by, 9, 48, 38, 38);
            using (Brush bg = new SolidBrush(_st.P2 > 0 ? Color.FromArgb(34, 197, 94) : Color.FromArgb(16, 56, 24))) g.FillEllipse(bg, 9, 90, 38, 38);
        }

        private void PaintPlot(object s, PaintEventArgs e)
        {
            Graphics g = e.Graphics; g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            int w = Math.Max(200, _plot.ClientSize.Width), h = Math.Max(120, _plot.ClientSize.Height);
            int pl = 42, pr = 36, pt = 12, pb = 18;
            float pw = w - pl - pr, ph = h - pt - pb;
            g.DrawRectangle(Pens.SlateGray, pl, pt, pw, ph);
            if (_hist.Count < 2) return;
            double tmin = 1e9, tmax = -1e9;
            foreach (double[] p in _hist) { tmin = Math.Min(tmin, Math.Min(p[0], p[1])); tmax = Math.Max(tmax, Math.Max(p[0], p[1])); }
            tmin -= 3; tmax += 3; if (tmax - tmin < 10) { double m = 0.5 * (tmin + tmax); tmin = m - 5; tmax = m + 5; }
            PointF[] pT = new PointF[_hist.Count], pSp = new PointF[_hist.Count], pO1 = new PointF[_hist.Count];
            for (int i = 0; i < _hist.Count; i++)
            {
                float x = pl + pw * i / (_hist.Count - 1);
                pT[i] = new PointF(x, pt + ph * (float)(1.0 - (_hist[i][0] - tmin) / (tmax - tmin)));
                pSp[i] = new PointF(x, pt + ph * (float)(1.0 - (_hist[i][1] - tmin) / (tmax - tmin)));
                pO1[i] = new PointF(x, pt + ph * (float)(1.0 - Math.Max(0, Math.Min(100, _hist[i][2])) / 100.0));
            }
            using (Pen po = new Pen(Color.IndianRed, 1.5f)) g.DrawLines(po, pO1);
            using (Pen psp = new Pen(Color.Orange, 2f)) g.DrawLines(psp, pSp);
            using (Pen ptP = new Pen(Color.DeepSkyBlue, 2.5f)) g.DrawLines(ptP, pT);
        }
    }

    public static class ThermApp
    {
        public static void SelfTest()
        {
            if (ThermProtocol.NormalizePort("4") != "COM4") throw new Exception("NormalizePort failed");
            ThermState st = new ThermState();
            if (!ThermProtocol.TryParseState("STATE RUN PID 1H PWM SRC=PLANT PROG=OFF FLT=NONE TEMP=34.77 SP=40.00 OUT1=66.0 OUT2=0.0 P1=660 P2=0 ACT=1 BLK=0 P=78.5 I=1.9 D=-14.4 ADC=512 T=6410", st))
                throw new Exception("TryParseState failed");
        }
        [STAThread]
        public static void Run() { Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new ThermForm()); }
    }
}
