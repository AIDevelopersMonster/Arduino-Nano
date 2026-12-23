import processing.serial.*;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

// NANO-P00.5 | Processing 4 Java Mode | BLINKCTRL/1
// Chart is based on complete UART frames observed by the PC, not predicted edges.
Serial uart;
String[] ports = {};
int selected = 0;
String portName = "";
boolean ready = false, running = false, exiting = false;
int actualOn = 0, actualOff = 0, level = -1;
String onText = "500", offText = "500";
int edit = 0;
boolean replaceNext = false;
String pending = "", status = "Disconnected", note = "Select the Nano serial port.";
long openedAt, deadline, lastQuery;
final long epoch = System.nanoTime();
BlinkProtocol.Decoder decoder = new BlinkProtocol.Decoder();
BlinkProtocol.Trace trace = new BlinkProtocol.Trace();
ArrayList<String> logs = new ArrayList<String>();
int[] windows = {5, 10, 30, 120};
int windowIndex = 1;
int stateCount=0, edgeCount=0;
PFont regular, boldFont;
final int BG=0xff101924, PANEL=0xff192635, BORDER=0xff34475b, TXT=0xffedf4fa,
          MUTED=0xffa8b9ca, ACCENT=0xff58d6c0, AMBER=0xffffce77, RED=0xfff18d8d;

void settings() { size(1080, 720); }
void setup() {
  surface.setTitle("KONTAKTS | NANO-P00.5 Processing Blink Control");
  regular=createFont("SansSerif", 14);
  boldFont=createFont("SansSerif.bold", 14);
  frameRate(60);
  refreshPorts();
}
long clockMs() { return (System.nanoTime()-epoch)/1000000L; }
void draw() {
  serviceUART();
  background(BG);
  label("Blink Control", 24, 34, 28, TXT, true);
  label("NANO-P00.5   /   Processing   /   ATmega328PB   /   UART0 115200 8N1", 25, 59, 13, MUTED, false);
  panel(20,72,1040,94);
  label("Serial port",36,94,13,MUTED,true);
  button(36,104,35,32,"<",uart==null&&ports.length>0,false);
  box(76,104,300,32,0xff111d2a,BORDER);
  String selectedPort=uart!=null?portName:(ports.length==0?"No ports found":ports[selected]);
  label(shorten(selectedPort,36),85,125,14,TXT,false);
  button(381,104,35,32,">",uart==null&&ports.length>0,false);
  button(426,104,100,32,"Refresh",uart==null,false);
  button(536,104,122,32,uart==null?"Connect":"Disconnect",uart!=null||ports.length>0,true);
  label(status,675,116,14,ready?ACCENT:AMBER,true);
  label("One serial client at a time",675,137,12,MUTED,false);
  label("Port "+(ports.length==0?"0/0":(selected+1)+"/"+ports.length),36,154,11,MUTED,false);

  panel(20,177,1040,130);
  label("Timing / each 100–60000 ms",36,199,14,MUTED,true);
  label("ON (ms)",36,219,12,MUTED,false);
  label("OFF (ms)",170,219,12,MUTED,false);
  field(36,227,122,34,onText,edit==1); field(170,227,122,34,offText,edit==2);
  boolean enabled=ready&&pending.isEmpty();
  button(304,227,94,34,"Apply",enabled,true);
  button(410,227,100,34,"RUN",enabled,true);
  button(520,227,100,34,"STOP",enabled,false);
  label(shorten(note,79),36,287,13,AMBER,false);
  stroke(BORDER);line(638,191,638,294);noStroke();
  fill(level<0?0xff8191a0:level==1?ACCENT:0xff46576a); ellipse(670,219,27,27);
  label(level<0?"LED UNKNOWN":level==1?"LED ON":"LED OFF",694,224,18,TXT,true);
  label(ready?(running?"RUN":"STOP")+"  |  "+actualOn+" / "+actualOff+" ms":"No confirmed state",654,252,14,TXT,false);
  String metrics=ready?String.format(Locale.US,"T %d ms    f %.3f Hz    D %.1f%%",actualOn+actualOff,1000.0/(actualOn+actualOff),100.0*actualOn/(actualOn+actualOff)):"T / f / D: unknown";
  label(metrics,654,276,13,MUTED,false);
  label("Calculated settings, not measured",654,293,11,MUTED,false);

  drawChart();
  panel(20,561,1040,145);
  label("UART journal (latest 5)",36,583,14,TXT,true);
  label("STATE "+stateCount+"   |   LED "+edgeCount+"   |   invalid frames "+decoder.rejected, 675,583,12,MUTED,false);
  int n=max(0,logs.size()-5);
  for(int i=n;i<logs.size();i++) label(shorten(logs.get(i),134),36,604+(i-n)*19,12,MUTED,false);
}

void refreshPorts() {
  try {
    String old=ports.length>0?ports[selected]:"";
    ports=Serial.list(); selected=0;
    for(int i=0;i<ports.length;i++) if(ports[i].equals(old)) selected=i;
    status="Disconnected"; note=ports.length>0?"Choose the Nano; compare lists after unplug/replug.":"No serial ports. Check USB and driver.";
  } catch(RuntimeException e) {
    ports=new String[0]; selected=0; status="Port list failed"; note=shorten(e.toString(),78);
  }
}
void connectPort() {
  if(ports.length==0||uart!=null)return;
  portName=ports[selected];
  trace.gap(clockMs()); decoder.reset();
  pending="";ready=false;level=-1;running=false;edit=0;
  try {
    uart=new Serial(this,portName,115200,'N',8,1.0f);
    openedAt=clockMs(); deadline=openedAt+6500;lastQuery=openedAt;
    status="Waiting for STATE";note="Opening USB UART may reset the Nano.";
    logLine("SYS","Opened "+portName);
  } catch(RuntimeException e) {disconnect("Open failed",e.toString());}
}
void disconnect(String reason,String detail) {
  Serial old=uart; uart=null;
  if(old!=null)try{old.stop();}catch(RuntimeException e){logLine("SYS",e.toString());}
  trace.gap(clockMs()); ready=false;running=false;level=-1;pending="";edit=0;
  status=reason;note=shorten(detail,78);logLine("SYS",reason+" | "+detail);
}
void sendCommand(String cmd) {
  if(uart==null||!pending.isEmpty())return;
  try {
    uart.write(cmd+"\n"); pending=cmd;deadline=clockMs()+3000;
    lastQuery=clockMs();logLine("TX",cmd);
    if(!cmd.equals("GET"))note="Waiting for device: "+cmd;
  } catch(RuntimeException e){disconnect("Write failed",e.toString());}
}
void serviceUART() {
  if(uart==null)return;
  try {
    int rejectedBefore=decoder.rejected;
    for(int i=0;i<4096 && uart.available()>0;i++){
      String s=decoder.feed(uart.read());
      if(s!=null)handleFrame(s);
    }
    if(decoder.rejected!=rejectedBefore) {
      // Invalid bytes may have concealed an edge; remove certainty until a new STATE.
      trace.gap(clockMs()); ready=false;level=-1;pending="";
      openedAt=clockMs();deadline=openedAt+6500;status="Waiting for STATE";
      note="Invalid frame discarded; resynchronizing.";logLine("SYS",note);
    }
    long now=clockMs();
    if((!ready||!pending.isEmpty())&&now>deadline){
      disconnect("Response timeout","No valid STATE in time; firmware may still be running.");return;
    }
    if(pending.isEmpty() && ((!ready && now-openedAt>=1800) || (ready&&now-lastQuery>=2500)))sendCommand("GET");
  } catch(RuntimeException e){disconnect("Serial error",e.toString());}
}
void handleFrame(String s) {
  long t=clockMs();
  logLine("RX",s);
  BlinkProtocol.Message m=BlinkProtocol.parse(s);
  switch(m.kind){
  case HELLO:
    trace.gap(t);ready=false;level=-1;pending="";openedAt=t;deadline=t+6500;
    status="Nano restarted";note="BLINKCTRL/1 received; waiting for STATE.";break;
  case STATE:
    boolean syncInputs=!ready||pending.startsWith("SET ");
    ready=true;running=m.running;actualOn=m.onMs;actualOff=m.offMs;level=m.level;
    trace.add(t,level,BlinkProtocol.Source.STATE);stateCount++;
    if(syncInputs){onText=str(actualOn);offText=str(actualOff);edit=0;}
    if(!pending.isEmpty()&&!pending.equals("GET"))note="Device replied: "+s;
    else if(!status.equals("Connected"))note="Device state confirmed.";
    pending="";lastQuery=t;status="Connected";break;
  case EDGE:
    edgeCount++;
    // Preserve actual LED messages even before the first STATE; controls still wait for STATE.
    if(ready)level=m.level;
    trace.add(t,m.level,BlinkProtocol.Source.LED);break;
  case ERROR:
    note=s;pending="";
    if(!ready){openedAt=t;deadline=t+6500;}
    break;
  default:
    // Unknown text is logged but cannot establish state.
    break;
  }
}
void logLine(String dir,String s){
  logs.add(String.format(Locale.US,"%9.3f  %s  %s",clockMs()/1000.0,dir,s));
  if(logs.size()>250)logs.remove(0);
}
void drawChart() {
  panel(20,318,1040,232);
  label("UART timing diagram",36,341,17,TXT,true);
  label("Host receive time / last reported level held",36,360,12,MUTED,false);
  for(int i=0;i<windows.length;i++)button(650+i*72,330,67,30,windows[i]+" s",true,i==windowIndex);
  button(940,330,102,30,"Clear trace",true,false);
  float left=102,right=1034, top=396,bottom=478;
  long now=clockMs(), from=now-windows[windowIndex]*1000L;
  label("ON",40,top+5,13,MUTED,true);label("OFF",40,bottom+5,13,MUTED,true);
  for(int i=0;i<=5;i++){
    float x=left+(right-left)*i/5.0f;
    stroke(BORDER);line(x,top-10,x,bottom+10);noStroke();
    label(String.format(Locale.US,"%.1f",-(windows[windowIndex]*(5-i)/5.0f)),x-14,500,11,MUTED,false);
  }
  stroke(BORDER);line(left,top,right,top);line(left,bottom,right,bottom);noStroke();
  List<BlinkProtocol.Point> points=trace.window(from);
  int prev=-1;float px=left;
  for(BlinkProtocol.Point p:points){
    if(p.ms<from){prev=p.level;continue;}
    if(p.ms>now)continue;
    float x=left+(right-left)*(float)(p.ms-from)/(float)(now-from);
    if(prev>=0){
      stroke(ACCENT);strokeWeight(2);line(px,prev==1?top:bottom,x,prev==1?top:bottom);strokeWeight(1);
      if(p.level>=0 && p.level!=prev){
        // Snapshot change is an observation, not a measured edge (dashed).
        if(p.source==BlinkProtocol.Source.LED)line(x,top,x,bottom);
        else for(float yy=top;yy<bottom;yy+=8)line(x,yy,x,min(yy+4,bottom));
      }
    }
    if(p.level>=0){
      float y=p.level==1?top:bottom;
      noStroke();fill(p.source==BlinkProtocol.Source.LED?ACCENT:AMBER);
      if(p.source==BlinkProtocol.Source.LED)ellipse(x,y,7,7);else rect(x-3,y-3,6,6);
    }else{
      stroke(RED);line(x,top-8,x,bottom+8);
    }
    prev=p.level;px=x;
  }
  if(prev>=0){stroke(ACCENT);strokeWeight(2);line(px,prev==1?top:bottom,right,prev==1?top:bottom);strokeWeight(1);}
  noStroke();
  fill(ACCENT);ellipse(40,523,7,7);label("LED event",50,527,12,MUTED,false);
  fill(AMBER);rect(145,520,7,7);label("STATE snapshot",158,527,12,MUTED,false);
  stroke(RED);line(283,516,283,530);noStroke();label("Gap / unknown",291,527,12,MUTED,false);
  label("No MCU timestamps; USB/OS buffering adds delay. Not an oscilloscope.",506,527,12,AMBER,false);
}
void panel(float x,float y,float w,float h){box(x,y,w,h,PANEL,BORDER);}
void box(float x,float y,float w,float h,int bg,int border){fill(bg);stroke(border);rect(x,y,w,h,7);noStroke();}
void label(String s,float x,float y,float sz,int c,boolean bold){
  textFont(bold?boldFont:regular);textSize(sz);fill(c);textAlign(LEFT,BASELINE);text(s,x,y);
}
void button(float x,float y,float w,float h,String s,boolean enabled,boolean active){
  int bg=!enabled?0xff202c39:active?0xff24685e:0xff263b4d;
  if(enabled&&hit(x,y,w,h))bg=active?0xff307c70:0xff344e65;
  box(x,y,w,h,bg,enabled?BORDER:0xff293847);
  textFont(regular);textSize(13);fill(enabled?TXT:0xff728196);textAlign(CENTER,CENTER);text(s,x+w/2,y+h/2);
}
void field(float x,float y,float w,float h,String s,boolean focused){
  box(x,y,w,h,0xff111d2a,focused?ACCENT:BORDER);
  label(s+(focused?"|":""),x+9,y+23,16,TXT,false);
}
boolean hit(float x,float y,float w,float h){return mouseX>=x&&mouseX<=x+w&&mouseY>=y&&mouseY<=y+h;}
String shorten(String s,int len){return s.length()<=len?s:s.substring(0,len-1)+"…";}
void mousePressed(){
  boolean enabled=ready&&pending.isEmpty();
  if(hit(36,227,122,34)||hit(170,227,122,34)){
    if(ready){edit=hit(36,227,122,34)?1:2;replaceNext=true;}return;
  }
  edit=0;
  if(hit(536,104,122,32)){
    if(uart==null)connectPort();else disconnect("Disconnected","Disconnect does not send STOP.");return;
  }
  if(uart==null){
    if(hit(426,104,100,32))refreshPorts();
    else if(ports.length>0&&hit(36,104,35,32))selected=(selected+ports.length-1)%ports.length;
    else if(ports.length>0&&hit(381,104,35,32))selected=(selected+1)%ports.length;
  }
  if(enabled){
    if(hit(304,227,94,34))applyTiming();
    else if(hit(410,227,100,34))sendCommand("RUN");
    else if(hit(520,227,100,34))sendCommand("STOP");
  }
  for(int i=0;i<windows.length;i++)if(hit(650+i*72,330,67,30))windowIndex=i;
  if(hit(940,330,102,30)){
    trace.clear(); // No invented samples after clear. Next UART frame starts new data.
    note="Trace cleared; waiting for the next UART observation.";
  }
}
void applyTiming(){
  String cmd=BlinkProtocol.setCommand(onText,offText);
  if(cmd==null){note="Enter both intervals as integers from 100 to 60000 ms.";return;}
  sendCommand(cmd);
}
void keyPressed(){
  if(edit==0||!ready)return;
  String s=edit==1?onText:offText;
  if(key==ENTER||key==RETURN){edit=0;if(pending.isEmpty())applyTiming();return;}
  if(key==TAB){edit=edit==1?2:1;replaceNext=true;return;}
  if(key==BACKSPACE||key==DELETE){s=replaceNext?"":s.substring(0,max(0,s.length()-1));replaceNext=false;}
  else if(key>='0'&&key<='9'){
    if(replaceNext)s="";replaceNext=false;
    if(s.length()<5)s+=key;
  }else return;
  if(edit==1)onText=s;else offText=s;
}
public void exit(){
  if(!exiting){exiting=true;disconnect("Closed","GUI closed; no STOP sent.");}
  super.exit();
}
