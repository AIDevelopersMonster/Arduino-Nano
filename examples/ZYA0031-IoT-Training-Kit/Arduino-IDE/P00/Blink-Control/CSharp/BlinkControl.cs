using System;
using System.Drawing;
using System.Globalization;
using System.IO.Ports;
using System.Text;
using System.Diagnostics;
using System.Windows.Forms;

namespace Kontakts.Nano
{
    public sealed class DeviceState
    {
        public bool Running, Led;
        public int OnMs, OffMs;
        public static bool TryParse(string line, out DeviceState value)
        {
            value = null;
            string[] p = line.Split(new char[] {' '}, StringSplitOptions.RemoveEmptyEntries);
            int a, b;
            if (p.Length != 5 || p[0] != "STATE" ||
                (p[1] != "RUN" && p[1] != "STOP") ||
                (p[4] != "ON" && p[4] != "OFF") ||
                !int.TryParse(p[2], NumberStyles.None, CultureInfo.InvariantCulture, out a) ||
                !int.TryParse(p[3], NumberStyles.None, CultureInfo.InvariantCulture, out b) ||
                a < 100 || a > 60000 || b < 100 || b > 60000 ||
                (p[1] == "STOP" && p[4] != "OFF")) return false;
            value = new DeviceState { Running = p[1] == "RUN", Led = p[4] == "ON", OnMs = a, OffMs = b };
            return true;
        }
    }

    public sealed class LedLamp : Control
    {
        private Color lamp = Color.Gray;
        public LedLamp() { DoubleBuffered = true; MinimumSize = new Size(46,46); }
        public void SetState(bool? on)
        {
            lamp = !on.HasValue ? Color.Gray : on.Value ? Color.FromArgb(22,163,74) : Color.FromArgb(71,85,105);
            Invalidate();
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            e.Graphics.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            int d = Math.Max(1, Math.Min(Width, Height)-12);
            Rectangle r = new Rectangle((Width-d)/2,(Height-d)/2,d,d);
            using (SolidBrush brush = new SolidBrush(lamp)) e.Graphics.FillEllipse(brush,r);
            using (Pen pen = new Pen(Color.FromArgb(51,65,85),2)) e.Graphics.DrawEllipse(pen,r);
        }
    }

    public sealed class BlinkForm : Form
    {
        private readonly ComboBox ports = new ComboBox();
        private readonly Button connect = new Button(), refresh = new Button(),
                                apply = new Button(), run = new Button(), stop = new Button();
        private readonly NumericUpDown on = new NumericUpDown(), off = new NumericUpDown();
        private readonly Label status = new Label(), actual = new Label(), metrics = new Label(),
                               ledText = new Label(), note = new Label();
        private readonly LedLamp lamp = new LedLamp();
        private readonly Timer timer = new Timer();
        private readonly Stopwatch clock = Stopwatch.StartNew();
        private readonly StringBuilder rx = new StringBuilder();
        private SerialPort port;
        private bool ready, pending, handshakeSent, rxOverflow;
        private string pendingCommand = "";
        private long openedAt, expires, lastQuery;
        private DeviceState state;

        public BlinkForm()
        {
            Text = "KONTAKTS | NANO-P00.4 Blink Control - C#";
            Font = new Font("Segoe UI", 10F);
            AutoScaleMode = AutoScaleMode.Font;
            MinimumSize = new Size(650, 610);
            ClientSize = new Size(710, 590);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Color.FromArgb(247,249,252);
            ForeColor = Color.FromArgb(23,37,55);
            var main = new TableLayoutPanel { Dock=DockStyle.Fill, ColumnCount=1, RowCount=7, Padding=new Padding(20) };
            main.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,66));
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,94));
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,105));
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,54));
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,125));
            main.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            main.RowStyles.Add(new RowStyle(SizeType.Absolute,25));
            Controls.Add(main);
            var header = new Panel { Dock=DockStyle.Fill };
            var title = new Label { Text="Blink Control", Font=new Font(Font.FontFamily,20,FontStyle.Bold), Dock=DockStyle.Top, Height=37 };
            var sub = new Label { Text="ATmega328PB  /  UART0  /  115200 baud  /  C# WinForms", Dock=DockStyle.Bottom, Height=25 };
            header.Controls.Add(title); header.Controls.Add(sub); main.Controls.Add(header,0,0);

            var connection = Group("Connection",3,2);
            connection.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            connection.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,95));
            connection.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,125));
            connection.RowStyles.Add(new RowStyle(SizeType.Absolute,35));
            connection.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            ports.Text="COM4"; ports.Dock=DockStyle.Fill;
            SetupButton(refresh,"Refresh",delegate { RefreshPorts(); });
            SetupButton(connect,"Connect",delegate { Toggle(); });
            connection.Controls.Add(ports,0,0); connection.Controls.Add(refresh,1,0); connection.Controls.Add(connect,2,0);
            status.Dock=DockStyle.Fill; status.TextAlign=ContentAlignment.MiddleLeft;
            connection.Controls.Add(status,0,1); connection.SetColumnSpan(status,3);
            main.Controls.Add(Wrap("Connection",connection),0,1);

            var timing = Group("Timing",3,2);
            timing.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,50));
            timing.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,50));
            timing.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,125));
            timing.RowStyles.Add(new RowStyle(SizeType.Absolute,27));
            timing.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            timing.Controls.Add(new Label {Text="ON time (ms)",Dock=DockStyle.Fill},0,0);
            timing.Controls.Add(new Label {Text="OFF time (ms)",Dock=DockStyle.Fill},1,0);
            ConfigureDuration(on); ConfigureDuration(off);
            timing.Controls.Add(on,0,1); timing.Controls.Add(off,1,1);
            SetupButton(apply,"Apply",delegate { Send(String.Format(CultureInfo.InvariantCulture,"SET {0} {1}",on.Value,off.Value)); });
            timing.Controls.Add(apply,2,1); main.Controls.Add(Wrap("Timing | 100 - 60000 ms",timing),0,2);

            var actions=Group("Actions",2,1);
            actions.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,50));
            actions.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,50));
            SetupButton(run,"Start blink",delegate { Send("RUN"); });
            SetupButton(stop,"Stop blink",delegate { Send("STOP"); });
            run.BackColor=Color.FromArgb(22,101,52); run.ForeColor=Color.White; run.FlatStyle=FlatStyle.Flat;
            stop.BackColor=Color.FromArgb(153,27,27); stop.ForeColor=Color.White; stop.FlatStyle=FlatStyle.Flat;
            actions.Controls.Add(run,0,0); actions.Controls.Add(stop,1,0); main.Controls.Add(actions,0,3);

            var report=Group("Report",2,3);
            report.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,65));
            report.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            for(int i=0;i<3;i++) report.RowStyles.Add(new RowStyle(SizeType.Percent,100F/3F));
            lamp.Dock=DockStyle.Fill; report.Controls.Add(lamp,0,0);report.SetRowSpan(lamp,3);
            ledText.Font=new Font(Font.FontFamily,13,FontStyle.Bold);
            foreach(Label label in new Label[]{ledText,actual,metrics}) { label.Dock=DockStyle.Fill;label.TextAlign=ContentAlignment.MiddleLeft; }
            report.Controls.Add(ledText,1,0); report.Controls.Add(actual,1,1); report.Controls.Add(metrics,1,2);
            main.Controls.Add(Wrap("Device-reported state",report),0,4);
            note.Dock=DockStyle.Fill;note.AutoEllipsis=true;main.Controls.Add(note,0,5);
            main.Controls.Add(new Label {Text="KONTAKTS | NANO-P  /  Blink protocol v1",ForeColor=Color.DimGray,Dock=DockStyle.Fill},0,6);
            timer.Interval=25;timer.Tick+=delegate { Poll(); };timer.Start();
            FormClosing+=delegate { timer.Stop(); Disconnect("Disconnected"); };
            Disconnect("Disconnected"); RefreshPorts();
        }

        private TableLayoutPanel Group(string name,int columns,int rows)
        { return new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=columns,RowCount=rows,Margin=new Padding(0),Padding=new Padding(2)}; }
        private GroupBox Wrap(string text,Control child)
        { var g=new GroupBox {Text=text,Dock=DockStyle.Fill,Padding=new Padding(9),Margin=new Padding(0,0,0,6)};g.Controls.Add(child);return g; }
        private void SetupButton(Button button,string title,EventHandler click)
        { button.Text=title;button.Dock=DockStyle.Fill;button.Margin=new Padding(4,2,4,2);button.Click+=click; }
        private void ConfigureDuration(NumericUpDown n)
        { n.Minimum=100;n.Maximum=60000;n.Value=500;n.Increment=100;n.Dock=DockStyle.Fill;n.ThousandsSeparator=false; }
        private void RefreshPorts()
        {
            string previous=ports.Text;
            try {
                string[] names=SerialPort.GetPortNames();Array.Sort(names,StringComparer.OrdinalIgnoreCase);
                ports.Items.Clear();ports.Items.AddRange(names);
                if(Array.IndexOf(names,previous)>=0 || names.Length==0) ports.Text=previous;
                else ports.Text=Array.IndexOf(names,"COM4")>=0 ? "COM4" : names[0];
            } catch(Exception e) { note.Text="Port list: "+e.Message; }
        }
        private void Toggle()
        {
            if(port!=null) { Disconnect("Disconnected");return; }
            try {
                port=new SerialPort(ports.Text.Trim(),115200,Parity.None,8,StopBits.One);
                port.Handshake=Handshake.None;port.Encoding=Encoding.ASCII;
                port.DtrEnable=true;port.RtsEnable=false;port.WriteTimeout=250; port.ReadTimeout=250;
                port.Open();rx.Clear();rxOverflow=false;ready=false;pending=false;handshakeSent=false;
                openedAt=clock.ElapsedMilliseconds;expires=openedAt+6500;lastQuery=openedAt;
                connect.Text="Disconnect";ports.Enabled=false;refresh.Enabled=false;
                status.Text="Waiting for device handshake...";note.Text="Opening the port may reset the Nano.";
                ControlsState();
            } catch(Exception e) { Disconnect("Open failed: "+e.Message); }
        }
        private void ControlsState()
        { apply.Enabled=run.Enabled=stop.Enabled=on.Enabled=off.Enabled=ready&&!pending; }
        private void Send(string command)
        {
            if(port==null || pending)return;
            try {
                port.Write(command+"\n");
                pending=true;pendingCommand=command;expires=clock.ElapsedMilliseconds+3000;
                if(command!="GET") note.Text="Sent: "+command;
                ControlsState();
            } catch(Exception e) { Disconnect("Write failed: "+e.Message); }
        }
        private void Poll()
        {
            if(port==null)return;
            try {
                if(!port.IsOpen){Disconnect("Port closed");return;}
                if(port.BytesToRead>0) {
                    string chunk=port.ReadExisting();
                    foreach(char c in chunk) {
                        if(c=='\n') {
                            if(!rxOverflow) HandleLine(rx.ToString().Trim());
                            rx.Clear();rxOverflow=false;
                        } else if(c!='\r'&&!rxOverflow) {
                            if(rx.Length<4096)rx.Append(c);else rxOverflow=true;
                        }
                    }
                }
                long now=clock.ElapsedMilliseconds;
                if((!ready||pending)&&now>expires){Disconnect("Device response timeout");return;}
                if(!ready&&!handshakeSent&&now-openedAt>=1800){handshakeSent=true;Send("GET");}
                if(ready&&!pending&&now-lastQuery>=2500){lastQuery=now;Send("GET");}
            } catch(Exception e){Disconnect("Serial error: "+e.Message);}
        }
        private void ShowLed(bool? value)
        { lamp.SetState(value);ledText.Text=!value.HasValue?"UNKNOWN":value.Value?"LED ON":"LED OFF"; }
        private void HandleLine(string line)
        {
            DeviceState received;
            if(DeviceState.TryParse(line,out received)) {
                bool updateInputs=!ready||pendingCommand.StartsWith("SET ",StringComparison.Ordinal);
                state=received;ready=true;pending=false;pendingCommand="";
                lastQuery=clock.ElapsedMilliseconds;
                if(updateInputs){on.Value=received.OnMs;off.Value=received.OffMs;}
                status.Text="Connected | device confirmed";
                actual.Text=String.Format(CultureInfo.InvariantCulture,"{0}   |   ON {1} ms   |   OFF {2} ms",state.Running?"RUN":"STOP",state.OnMs,state.OffMs);
                double total=state.OnMs+state.OffMs;
                metrics.Text=String.Format(CultureInfo.InvariantCulture,"T = {0:0} ms   |   f = {1:0.###} Hz   |   D = {2:0.#}%",total,1000/total,100*state.OnMs/total);
                ShowLed(state.Led);ControlsState();note.Text="Device confirmed state. Timing values calculated from device parameters.";
            } else if(ready&&(line=="LED ON"||line=="LED OFF")){
                ShowLed(line=="LED ON");
            } else if(line.StartsWith("ERR ",StringComparison.Ordinal)){
                pending=false;pendingCommand="";ControlsState();note.Text=line;
            }
        }
        private void Disconnect(string reason)
        {
            SerialPort old=port;port=null;
            if(old!=null) { try{old.Close();}catch{} try{old.Dispose();}catch{} }
            ready=false;pending=false;pendingCommand="";state=null;rx.Clear();rxOverflow=false;
            connect.Text="Connect";ports.Enabled=true;refresh.Enabled=true;ControlsState();
            status.Text=reason;ShowLed(null);actual.Text="No device state";metrics.Text="T / f / D: unknown";
            note.Text="Disconnect does not stop the running firmware.";
        }
    }

    public static class BlinkApp
    {
        public static void SelfTest()
        {
            DeviceState x;
            if(!DeviceState.TryParse("STATE RUN 200 800 ON",out x)||!x.Running||!x.Led||x.OnMs!=200||x.OffMs!=800)
                throw new Exception("Valid RUN test failed");
            if(!DeviceState.TryParse("STATE STOP 500 500 OFF",out x)||x.Running||x.Led)
                throw new Exception("Valid STOP test failed");
            foreach(string bad in new string[]{"STATE RUN 99 100 OFF","STATE RUN 100 60001 ON","STATE STOP 500 500 ON","STATE RUN -100 500 ON","STATE RUN 100 500 ON extra","LED ON"})
                if(DeviceState.TryParse(bad,out x))throw new Exception("Invalid state accepted: "+bad);
        }
        public static void Run()
        { Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);Application.Run(new BlinkForm()); }
    }
}
