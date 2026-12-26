import processing.core.*;
import processing.serial.Serial;
import java.util.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.time.LocalDateTime;
import java.time.format.DateTimeFormatter;

/** Processing display; all controller values come from THERM/1. */
public final class ThermUI {
  final PApplet p;
  final int BG=0xff101820, PANEL=0xff192630, BORDER=0xff344957, TEXT=0xffe8f2f6,
    MUTED=0xffa6b8c2, BLUE=0xff5ac8ed, GREEN=0xff62d7a1, ORANGE=0xffffa85b, RED=0xffff7575, PURPLE=0xffc2a4ff;
  static final int W=1400,H=880;
  String[] ports={}; int portIndex=0, tab=0, windowSec=60;
  final String[] tabs={"Управление","ПИД","Модель / NTC","Защиты","Профили","Диагностика"};
  Serial serial;
  boolean identified=false, ready=false, closing=false, record=false, diagSeeded=false, stateSeeded=false;
  int handshake=0; long openedAt=0, nextHello=0, lastStateAt=0, lastPoll=0, sentAt=0, closingAt=0;
  String ident="",status="Выберите порт и подключитесь",lastReply="—",diagText="—",regsText="—",atune="—";
  ThermProtocol.State state;
  ThermProtocol.Lines lines=new ThermProtocol.Lines();
  final ThermProtocol.Clock clock=new ThermProtocol.Clock();
  final ArrayDeque<Sample> history=new ArrayDeque<>();
  final ArrayDeque<String> log=new ArrayDeque<>();
  final ArrayDeque<Cmd> queue=new ArrayDeque<>();
  Cmd pending;
  long sampleMs=0; int count=0, invalid=0;
  PrintWriter csv; Path csvPath;
  String activeField=null, oldField=""; boolean replaceField=false;
  final Map<String,String> values=new LinkedHashMap<>();
  final ArrayList<Hit> hits=new ArrayList<>();
  float scale=1,ox=0,oy=0;
  interface Action {void run();}
  static class Hit {
    float x,y,w,h; Action a;
    Hit(float x,float y,float w,float h,Action a){this.x=x;this.y=y;this.w=w;this.h=h;this.a=a;}
    boolean inside(float a,float b){return a>=x&&a<x+w&&b>=y&&b<y+h;}
  }
  static class Sample {
    ThermProtocol.State s; long t;
    Sample(ThermProtocol.State s,long t){this.s=s;this.t=t;}
  }
  static class Cmd {
    final String text; final String expect;
    Cmd(String text,String expect){this.text=text;this.expect=expect;}
  }
  public ThermUI(PApplet p) {
    this.p=p; p.textFont(p.createFont("SansSerif",16,true)); p.textAlign(PConstants.LEFT,PConstants.BASELINE);
    String[][] seed={
      {"sp","35"},{"lo","0.5"},{"hi","0.5"},{"db","1"},{"boost","5"},{"man1","0"},{"man2","0"},
      {"kp","12"},{"ki","0.4"},{"kd","4"},{"ts","200"},{"alpha","0.25"},{"win","4"},{"pulse","100"},
      {"amp","80"},{"ah","0.5"},{"amb","24"},{"tau","6"},{"gh","0.9"},{"gc","0.45"},{"sim","25.5"},
      {"beta","3950"},{"r0","10000"},{"rser","10000"},{"offset","0"},
      {"min","-20"},{"max","80"},{"rs","0"},{"rdc","2"},{"start","0"},{"moff","0"},{"mon","0"},{"ilk","2"},
      {"soak","35"},{"sec","60"},{"band","1"},{"idx","0"},{"target","40"},{"rate","5"},{"hold","30"},
      {"day","7"},{"night","22"},{"spd","35"},{"spn","25"}
    };
    for(String[] a:seed) values.put(a[0],a[1]); refreshPorts();
  }
  long now(){return System.nanoTime()/1000000L;}
  boolean fresh(){return identified&&state!=null&&now()-lastStateAt<1700;}
  boolean controls(){return ready&&fresh()&&!closing&&(pending==null||pending.text.equals("GET"))&&queue.isEmpty();}
  void refreshPorts(){
    if(serial!=null)return;
    String old=ports.length>0?ports[Math.min(portIndex,ports.length-1)]:"";
    try {ports=Serial.list();if(ports==null)ports=new String[0];portIndex=0;
      for(int k=0;k<ports.length;k++)if(ports[k].equals(old)){portIndex=k;return;}

    }catch(Exception e){ports=new String[0];status="Список портов: "+e.getMessage();}
  }
  void addLog(String s){log.addLast(s);while(log.size()>180)log.removeFirst();}
  void open(){
    if(serial!=null||ports.length==0)return;
    try{
      serial=new Serial(p,ports[portIndex],115200,'N',8,1);
      serial.setDTR(true); serial.setRTS(false); serial.clear(); openedAt=now(); nextHello=openedAt+2200; handshake=0;
      identified=false;ready=false;closing=false;state=null;stateSeeded=false;diagSeeded=false;
      lines=new ThermProtocol.Lines();clock.reset();history.clear();count=invalid=0;sampleMs=0;
      ident="";diagText=regsText=atune="—";lastReply="—";lastStateAt=0;
      queue.clear();pending=null;log.clear();status="Порт открыт; ожидание Urboot / идентификации";
    }catch(Exception e){closePort();status="Ошибка открытия: "+e.getMessage();}
  }
  void send(String command){
    if(serial==null)return;
    if(command.length()>79||!command.matches("[ -~]*"))throw new IllegalArgumentException("Недопустимая UART-команда");
    try{serial.write(command+"\n");if(!command.equals("GET"))addLog("TX  "+command);}
    catch(Exception e){lost("Ошибка записи: "+e.getMessage());}
  }
  void lost(String why){closePort();status=why+" — состояние выхода НЕ подтверждено";}
  void closePort(){
    if(serial!=null){try{serial.stop();}catch(Exception ignored){}}
    serial=null;identified=ready=closing=false;pending=null;queue.clear();stopRecord();
  }
  public void shutdown(){
    if(serial!=null&&identified){try{send("RUN 0");}catch(Exception ignored){}}
    closePort(); // best effort only; disconnect does not itself stop controller
  }
  void disconnect(){
    if(serial==null)return;
    if(!identified){closePort();status="Отключено без идентификации";return;}
    closing=true;closingAt=now();emergencyStop();status="Ожидание подтверждения STOP перед отключением";
  }
  void emergencyStop(){
    if(serial==null||!identified)return;
    queue.clear();pending=null;
    dispatch(new Cmd("RUN 0","STATE")); // priority, no confirmation dialog
  }
  void dispatch(Cmd c){
    if(serial==null)return;
    pending=c;sentAt=now();send(c.text);
  }
  void command(String s,String expected){
    if(!controls()){status="Дождитесь актуальной телеметрии / ответа";return;}
    Cmd c=new Cmd(s,expected);if(pending!=null)queue.add(c);else dispatch(c);status="Команда: "+s+" — ожидание ответа";
  }
  void confirmAction(String s,String expected,String prompt){
    if(!controls())return;
    // In-app second click for potentially starting regulation; no modal UI blocking UART.
    if(!s.equals(armed)||now()>armedUntil){armed=s;armedUntil=now()+5500;status=prompt+"; нажмите ту же кнопку ещё раз";return;}
    armed="";command(s,expected);
  }
  String armed=""; long armedUntil=0;
  void pump(){
    if(serial==null)return;
    long n=now();
    try{
      int budget=8192;
      while(serial!=null&&budget-->0&&serial.available()>0){
        int b=serial.read();if(b<0)break;
        String line=lines.feed(b);if(line!=null&&!line.isEmpty())receive(line);
      }
      if(serial==null)return;
      if(!identified){
        if(n>=nextHello&&handshake<4){
          if(handshake==0)send("");
          if(handshake==1)send("DVSTREAM 0");
          if(handshake==2)send("STREAM 0");
          if(handshake==3)send("ID");
          handshake++;nextHello=n+200;
        }
        if(n-openedAt>7500){lost("Нет ответа ID NANO-P03-AS THERM/1");}
        return;
      }
      if(pending!=null&&n-sentAt>2200){
        status="Нет подтверждения: "+pending.text+(queue.isEmpty()?"":"; команда очереди отменена");pending=null;queue.clear();
        if(closing){closePort();status="Отключено: STOP не подтверждён!";return;}
      }
      if(closing&&n-closingAt>3000){closePort();status="Отключено: STOP не подтверждён!";return;}
      if(pending==null&&!queue.isEmpty()){dispatch(queue.removeFirst());return;}
      if(pending==null&&n-lastPoll>=200){lastPoll=n;dispatch(new Cmd("GET","STATE"));}
    }catch(Exception e){lost("Ошибка UART: "+e.getMessage());}
  }
  void receive(String l){
    if(l.startsWith("ID ")){
      addLog("RX  "+l);
      if(!ThermProtocol.supportedId(l)){lost("Не поддерживаемая прошивка: "+l);return;}
      if(!identified){
        identified=true;ident=l;status="Устройство определено; подтверждение STOP";
        dispatch(new Cmd("RUN 0","STATE"));
        queue.add(new Cmd("DIAG","DIAG"));
      }
      return;
    }
    if(!identified){addLog("RX  "+l);return;}
    if(l.equals("THERM/1")){
      // Reboot: discard old pending commands and history, re-identify.
      ready=false;identified=false;pending=null;queue.clear();state=null;
      stateSeeded=false;diagSeeded=false;clock.reset();history.clear();stopRecord();
      openedAt=now();nextHello=openedAt+1600;handshake=0;status="Обнаружен сброс MCU; повторное подключение";return;
    }
    if(l.startsWith("STATE ")){
      try{
        ThermProtocol.State s=ThermProtocol.parseState(l);state=s;lastStateAt=now();
        if(!closing&&pending!=null&&pending.text.equals("RUN 0")&&s.run.equals("STOP")&&s.p1==0&&s.p2==0){ready=true;}
        if(!stateSeeded){values.put("sp",fmt(s.sp,2));stateSeeded=true;}
        long t=clock.accept(s.t);
        if(t<0){history.clear();sampleMs=0;t=0;}
        if(history.isEmpty()||history.peekLast().t!=t){
          sampleMs=t;history.add(new Sample(s,t));count++;
          while(history.size()>3600)history.removeFirst();
          if(csv!=null){csv.printf(Locale.ROOT,"%s,%d,%d,%s,%s,%s,%s,%s,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d%n",
            LocalDateTime.now(),s.t,t,s.run,s.ctrl,s.topology,s.output,s.source,s.fault,s.temp,s.sp,s.out1,s.out2,s.p1,s.p2,s.p,s.i,s.d,s.adc,s.act,s.blocked);csv.flush();}
        }
        if(closing&&s.run.equals("STOP")&&s.p1==0&&s.p2==0){closePort();status="STOP подтверждён, порт закрыт";return;}
        if(pending!=null&&matchesState(pending,s))finish(l);
        return;
      }catch(IllegalArgumentException e){invalid++;addLog("INVALID STATE: "+e.getMessage());return;}
    }
    addLog("RX  "+l);lastReply=l;
    if(l.startsWith("DIAG ")){diagText=l;if(!diagSeeded){seedDiag();diagSeeded=true;}}
    if(l.startsWith("REGS "))regsText=l;
    if(l.startsWith("EV ATUNE_"))atune=l;
    if(l.startsWith("OK ATUNE_APPLY ")){try{Map<String,String> m=ThermProtocol.fields(l);for(String k:new String[]{"KP","KI","KD"})if(m.containsKey(k))values.put(k.toLowerCase(Locale.ROOT),m.get(k));}catch(Exception ignored){}}
    if(l.startsWith("EV FAULT ")){status=l;}
    if(l.startsWith("ERR ")){
      status="Контроллер: "+l;pending=null;queue.clear();return;
    }
    if(pending!=null&&!pending.expect.equals("STATE")&&l.startsWith(pending.expect)){
      finish(l);
    }
  }
  boolean matchesState(Cmd c,ThermProtocol.State s){
    if(!c.expect.equals("STATE"))return false;
    String[] a=c.text.split(" ");String k=a[0];
    if(k.equals("GET"))return true;
    if(k.equals("RUN"))return a[1].equals("0")?s.run.equals("STOP")&&s.p1==0&&s.p2==0:s.run.equals("RUN");
    if(k.equals("CTRL"))return s.ctrl.equals(a[1]);
    if(k.equals("SENSOR"))return s.source.equals(a[1]);
    if(k.equals("TOPOLOGY"))return s.topology.equals(a[1]);
    if(k.equals("OUTTYPE"))return s.output.equals(a[1]);
    if(k.equals("SP"))return Math.abs(s.sp-Double.parseDouble(a[1]))<0.011;
    if(k.equals("PROG"))return s.program.equals(a[1]);
    if(k.equals("MAN"))return s.ctrl.equals("MANUAL")&&Math.abs(s.out1-Double.parseDouble(a[1]))<0.11&&Math.abs(s.out2-Double.parseDouble(a[2]))<0.11;
    if(k.equals("SIM"))return s.source.equals("SIM")&&Math.abs(s.temp-Double.parseDouble(a[2]))<0.011;
    return false;
  }
  void finish(String reply){
    if(pending==null)return;
    String cmd=pending.text;pending=null;
    if(!cmd.equals("GET")){lastReply=reply;status="Ответ получен: "+cmd;addLog("OK  "+cmd);}
  }
  void seedDiag(){
    try{
      Map<String,String> m=ThermProtocol.fields(diagText);
      String[][] map={{"KP","kp"},{"KI","ki"},{"KD","kd"},{"TS","ts"},{"WIN","win"},{"B","beta"},{"R0","r0"}};
      for(String[] a:map)if(m.containsKey(a[0]))values.put(a[1],m.get(a[0]));
      String[] del=m.getOrDefault("DEL","").split("/");
      if(del.length==4){values.put("start",del[0]);values.put("moff",del[1]);values.put("mon",del[2]);values.put("ilk",del[3]);}
    }catch(Exception ignored){}
  }
  String v(String key,double lo,double hi,boolean whole){
    try{return ThermProtocol.physical(values.get(key),lo,hi,whole);}
    catch(Exception e){throw new IllegalArgumentException(key+": "+e.getMessage());}
  }
  String v(String key,double lo,double hi){return v(key,lo,hi,false);}
  String i(String key,int lo,int hi){return v(key,lo,hi,true);}
  void safe(Action a){try{a.run();}catch(Exception e){status=e.getMessage();}}
  void startRecord(){
    if(!identified||csv!=null)return;
    try{
      Path dir=Paths.get(p.sketchPath("logs"));Files.createDirectories(dir);
      csvPath=dir.resolve("THERM-"+LocalDateTime.now().format(DateTimeFormatter.ofPattern("yyyyMMdd-HHmmss-SSS"))+".csv");
      csv=new PrintWriter(Files.newBufferedWriter(csvPath,StandardCharsets.UTF_8,StandardOpenOption.CREATE_NEW));
      csv.println("pc_time,mcu_ms,elapsed_ms,run,control,topology,output,source,fault,temp_C,setpoint_C,requested1_pct,requested2_pct,applied1_pct,applied2_pct,p_term,i_term,d_term,adc,active,blocked");csv.flush();
      record=true;status="Запись CSV: "+csvPath.getFileName();
    }catch(Exception e){stopRecord();status="CSV: "+e.getMessage();}
  }
  void stopRecord(){if(csv!=null){csv.close();csv=null;}record=false;}
  String fmt(double x,int n){return String.format(Locale.ROOT,"%."+n+"f",x);}
  void rect(float x,float y,float w,float h,int fill,int stroke,float rad){
    p.fill(fill);if(stroke==0)p.noStroke();else{p.stroke(stroke);p.strokeWeight(1);}p.rect(x,y,w,h,rad);
  }
  void text(String s,float x,float y,int size,int c){p.fill(c);p.textSize(size);p.text(s,x,y);}
  void fitText(String s,float x,float y,float max,int size,int color){
    p.textSize(size);while(s.length()>1&&p.textWidth(s)>max)s=s.substring(0,s.length()-1);
    text(s,x,y,size,color);
  }
  void button(String label,float x,float y,float w,float h,int color,boolean enabled,Action a){
    rect(x,y,w,h,enabled?color:0xff263641,enabled?BORDER:0,6);
    p.textSize(14);String out=label;while(out.length()>1&&p.textWidth(out)>w-10)out=out.substring(0,out.length()-1);
    text(out,x+(w-p.textWidth(out))/2,y+h/2+5,14,enabled?TEXT:MUTED);
    if(enabled)hits.add(new Hit(x,y,w,h,a));
  }
  void group(String label,float x,float y){text(label,x,y,16,BLUE);}
  void field(String name,String key,float x,float y,float w){
    text(name,x,y,12,MUTED);
    rect(x,y+7,w,33,0xff0e1922,key.equals(activeField)?BLUE:BORDER,5);
    text(values.get(key),x+8,y+29,16,TEXT);
    if(key.equals(activeField)&&replaceField){p.noFill();p.stroke(BLUE);p.rect(x+4,y+11,Math.min(w-8,p.textWidth(values.get(key))+8),25,3);}
    hits.add(new Hit(x,y+7,w,33,()->{activeField=key;oldField=values.get(key);replaceField=true;}));
  }
  void options(String cmd,String[] codes,String[] labels,String actual,float y){
    float w=(500-(codes.length-1)*6)/codes.length;
    for(int j=0;j<codes.length;j++){
      final String code=codes[j];button(labels[j],30+j*(w+6),y,w,36,code.equals(actual)?0xff17657c:PANEL,controls(),()->command(cmd+" "+code,"STATE"));
    }
  }
  void apply(String label,float y,Action a){button(label,30,y,500,35,0xff185b72,controls(),()->safe(a));}
  public void draw(){
    pump();hits.clear();scale=Math.min(p.width/(float)W,p.height/(float)H);ox=(p.width-W*scale)/2;oy=(p.height-H*scale)/2;
    p.background(BG);p.pushMatrix();p.translate(ox,oy);p.scale(scale);
    header(); overview(); sidebar(); graphs(); footer();
    p.popMatrix();
  }
  void header(){
    text("KONTAKTS  /  NANO-P03-AS",24,34,24,TEXT);
    text("Терморегулятор • PID • ATmega328PB",25,58,14,MUTED);
    String port=ports.length==0?"Нет портов":ports[portIndex];
    button("‹",620,21,32,35,PANEL,serial==null&&ports.length>0,()->portIndex=(portIndex+ports.length-1)%ports.length);
    rect(658,21,150,35,PANEL,BORDER,5);fitText(port,668,43,134,14,TEXT);
    button("›",814,21,32,35,PANEL,serial==null&&ports.length>0,()->portIndex=(portIndex+1)%ports.length);
    button("Обновить",852,21,104,35,PANEL,serial==null,()->refreshPorts());
    button(serial==null?"Подключить":"Отключить",962,21,124,35,0xff185b72,serial!=null||ports.length>0,()->{if(serial==null)open();else disconnect();});
    button("СТОП",1110,17,266,44,0xffa32d35,serial!=null&&identified,()->emergencyStop());
    for(int j=0;j<tabs.length;j++){final int idx=j;button(tabs[j],24+j*181,79,175,36,tab==j?0xff185b72:PANEL,true,()->tab=idx);}
    text("115200 8N1",1120,102,13,MUTED);
  }
  void overview(){
    boolean f=fresh();
    rect(24,128,1352,134,PANEL,BORDER,9);
    String a=f?fmt(state.temp,2)+" °C":"—";String b=f?fmt(state.sp,2)+" °C":"—";
    text("Температура",40,152,13,MUTED);text(a,40,202,36,f?BLUE:MUTED);
    text("Уставка",290,152,13,MUTED);text(b,290,202,36,TEXT);
    text("Контур",530,152,13,MUTED);text(f?state.run:"НЕТ ДАННЫХ",530,197,24,f?(state.run.equals("RUN")?GREEN:ORANGE):MUTED);
    text(f?state.ctrl+" · "+state.topology+" · "+state.output:"",530,222,14,MUTED);
    text("OUT1 / OUT2 — установлено",795,152,13,MUTED);
    text(f?fmt(state.p1,1)+" / "+fmt(state.p2,1)+" %":"—",795,197,26,GREEN);
    text(f?"Запрос: "+fmt(state.out1,1)+" / "+fmt(state.out2,1)+" %":"",795,222,13,MUTED);
    text("Защита / источник",1120,152,13,MUTED);
    text(f?state.fault:"—",1120,190,21,f&& !state.fault.equals("NONE")?RED:GREEN);
    text(f?state.source+" · "+state.program+(state.blocked==1?" · BLK":""):"",1120,222,14,MUTED);
    text(f?(state.source.equals("PLANT")?"Математическая модель":state.source.equals("SIM")?"Ручная симуляция":"Реальный NTC на A1"):"Нет свежего STATE",40,244,13,MUTED);
  }
  void sidebar(){
    rect(24,275,515,542,PANEL,BORDER,9);
    if(tab==0) controlPage();
    else if(tab==1) pidPage();
    else if(tab==2) modelPage();
    else if(tab==3) protectPage();
    else if(tab==4) programPage();
    else diagPage();
  }
  void controlPage(){
    group("Источник измерения",30,301);
    options("SENSOR",new String[]{"NTC","PLANT","SIM"},new String[]{"NTC","Тепловая модель","Ручная имитация"},fresh()?state.source:"",310);
    group("Закон регулирования",30,370);
    options("CTRL",new String[]{"ONOFF","PID","MANUAL"},new String[]{"Реле ON/OFF","ПИД","Ручной"},fresh()?state.ctrl:"",378);
    group("Топология",30,437);
    options("TOPOLOGY",new String[]{"1H","1C","2HC","2ST"},new String[]{"Нагрев","Охлаждение","Нагрев+охл.","2 ступени"},fresh()?state.topology:"",445);
    group("Выход",30,502);
    options("OUTTYPE",new String[]{"PWM","SLOW","RELAY"},new String[]{"PWM","Медленный PWM","Дискретный"},fresh()?state.output:"",510);
    field("Уставка, °C","sp",30,570,145);
    button("Применить уставку",186,577,344,33,0xff185b72,controls(),()->safe(()->{
      if(!state.program.equals("OFF"))throw new IllegalArgumentException("Сначала отключите термопрофиль");
      command("SP "+v("sp",-45,150),"STATE");}));
    field("Гистерезис ↓, °C","lo",30,628,120);field("↑, °C","hi",155,628,120);
    button("Применить",284,635,246,33,PANEL,controls(),()->safe(()->command("HYST "+v("lo",.1,20)+" "+v("hi",.1,20),"OK HYST")));
    field("OUT1, %","man1",30,685,120);field("OUT2, %","man2",155,685,120);
    button("Ручная мощность",284,692,246,33,PANEL,controls()&&state.ctrl.equals("MANUAL"),()->safe(()->command("MAN "+v("man1",0,100)+" "+v("man2",0,100),"STATE")));
    button("ПУСК (2 нажатия)",30,751,245,44,0xff176743,controls()&&state.fault.equals("NONE"),()->confirmAction("RUN 1","STATE","Подтвердите запуск на LED-стенде"));
    button("Квитировать аварию",285,751,245,44,PANEL,controls(),()->command("ACK","OK ACK"));
  }
  void pidPage(){
    group("Коэффициенты ПИД",30,302);
    field("Kp","kp",30,328,158);field("Ki","ki",195,328,160);field("Kd","kd",362,328,168);
    apply("Применить коэффициенты",378,()->command("PID "+v("kp",0,500)+" "+v("ki",0,100)+" "+v("kd",0,500),"OK PID"));
    group("Период и настройки ШИМ",30,440);
    field("Ts, мс","ts",30,463,120);field("Фильтр D, α","alpha",155,463,120);
    field("Окно, с","win",280,463,120);field("Мин. имп., мс","pulse",405,463,125);
    apply("Применить период / фильтр",511,()->command("PIDOPT "+i("ts",100,2000)+" "+v("alpha",.05,1)+" "+i("win",1,30)+" "+i("pulse",50,2000),"OK PIDOPT"));
    group("Релейная автонастройка",30,581);
    field("Амплитуда, %","amp",30,605,245);field("Гистерезис, °C","ah",285,605,245);
    button("Автотюнинг (2 нажатия)",30,651,310,35,0xff185b72,controls()&&state.fault.equals("NONE"),()->safe(()->confirmAction("AUTOTUNE START "+v("amp",20,100)+" "+v("ah",.1,5),"EV ATUNE_START","Подтвердите автотюнинг; он запускает контур")));
    button("Остановить",350,651,180,35,PANEL,controls(),()->command("AUTOTUNE STOP","OK ATUNE_STOP"));
    button("Применить ZN",30,694,245,35,PANEL,controls(),()->command("AUTOTUNE APPLY ZN","OK ATUNE_APPLY"));
    button("Применить TL",285,694,245,35,PANEL,controls(),()->command("AUTOTUNE APPLY TL","OK ATUNE_APPLY"));
    fitText(atune,30,753,500,13,MUTED);
    button("Считать DIAG",30,765,245,32,PANEL,controls(),()->command("DIAG","DIAG"));
    button("Перенести данные DIAG",285,765,245,32,PANEL,diagText.startsWith("DIAG"),()->{seedDiag();status="Доступные параметры DIAG перенесены в поля";});
  }
  void modelPage(){
    group("Тепловая модель (внутри MCU)",30,302);
    field("Среда, °C","amb",30,329,120);field("τ, с","tau",155,329,120);field("Нагрев, °C/%","gh",280,329,120);field("Охл., °C/%","gc",405,329,125);
    apply("Применить параметры модели",378,()->command("PLANT "+v("amb",-40,60)+" "+v("tau",2,300)+" "+v("gh",.1,3)+" "+v("gc",.05,2),"OK PLANT"));
    group("Ручная имитация измерения",30,444);
    field("Температура SIM, °C","sim",30,468,200);
    button("Задать температуру",240,475,290,33,PANEL,controls()&&state.source.equals("SIM"),()->safe(()->command("SIM TEMP "+v("sim",-60,200),"STATE")));
    String[] faults={"NONE","OPEN","SHORT"};String[] names={"Без ошибки","Обрыв","КЗ"};
    for(int k=0;k<3;k++){final String ff=faults[k];button(names[k],30+k*170,521,160,35,PANEL,controls()&&!state.source.equals("NTC"),()->command("SIM FAULT "+ff,"OK SIM_FAULT"));}
    group("Калибровка термистора",30,600);
    field("Beta, K","beta",30,625,120);field("R0, Ом","r0",155,625,120);field("Rser, Ом","rser",280,625,120);field("Смещение, °C","offset",405,625,125);
    apply("Применить параметры NTC",677,()->command("NTC "+v("beta",2000,6000)+" "+v("r0",1000,200000)+" "+v("rser",1000,200000)+" "+v("offset",-20,20),"OK NTC"));
    text("Модель и SIM — не физические измерения.",30,745,14,ORANGE);
  }
  void protectPage(){
    group("Температурные пределы и runaway",30,302);
    field("Мин., °C","min",30,330,120);field("Макс., °C","max",155,330,120);
    field("Контроль, с (0=off)","rs",280,330,120);field("ΔT, °C","rdc",405,330,125);
    apply("Применить защитные пределы",380,()->{
      String a=v("min",-60,50),b=v("max",10,200);if(Double.parseDouble(a)>=Double.parseDouble(b))throw new IllegalArgumentException("Минимум должен быть меньше максимума");
      command("LIMITS "+a+" "+b+" "+i("rs",0,3600)+" "+v("rdc",.1,20),"OK LIMITS");});
    group("Временные блокировки",30,445);
    field("Пуск, с","start",30,470,120);field("Мин. OFF, с","moff",155,470,120);field("Мин. ON, с","mon",280,470,120);field("Interlock, с","ilk",405,470,125);
    apply("Применить задержки",520,()->command("DELAY "+i("start",0,600)+" "+i("moff",0,600)+" "+i("mon",0,600)+" "+i("ilk",0,60),"OK DELAY"));
    field("Мёртвая зона, °C","db",30,587,245);field("Порог 2 ступени, °C","boost",285,587,245);
    button("DEADBAND",30,637,245,36,PANEL,controls(),()->safe(()->command("DEADBAND "+v("db",0,20),"OK DEADBAND")));
    button("BOOST",285,637,245,36,PANEL,controls(),()->safe(()->command("BOOST "+v("boost",.5,50),"OK BOOST")));
    button("Зуммер ВКЛ",30,696,245,36,PANEL,controls(),()->command("BEEP 1","OK BEEP"));
    button("Зуммер ВЫКЛ",285,696,245,36,PANEL,controls(),()->command("BEEP 0","OK BEEP"));
    button("WDT Fail-safe ВКЛ",30,741,500,36,PANEL,controls(),()->command("WDTFS 1","OK WDTFS"));
  }
  void programPage(){
    group("Выдержка температуры (SOAK)",30,302);
    field("Темп., °C","soak",30,328,160);field("Время, с","sec",198,328,160);field("Допуск ±°C","band",366,328,164);
    button("Запустить выдержку (2 нажатия)",30,377,500,35,0xff185b72,controls()&&state.fault.equals("NONE"),()->safe(()->confirmAction("PROG SOAK "+v("soak",-45,150)+" "+i("sec",1,36000)+" "+v("band",.1,10),"STATE","Подтвердите запуск SOAK")));
    group("Термопрофиль (4 шага)",30,442);
    field("Шаг 0–3","idx",30,466,120);field("Темп., °C","target",155,466,120);field("Скорость, °C/мин","rate",280,466,120);field("Выдержка, с","hold",405,466,125);
    button("Записать выбранный шаг",30,515,245,35,PANEL,controls(),()->safe(()->command("RAMPSTEP "+i("idx",0,3)+" "+v("target",-45,150)+" "+v("rate",0,600)+" "+i("hold",0,36000),"OK RAMPSTEP")));
    button("Пуск профиля (2 раза)",285,515,245,35,0xff185b72,controls()&&state.fault.equals("NONE"),()->confirmAction("PROG RAMP","STATE","Подтвердите запуск RAMP; шаги задаются отдельно"));
    group("Суточное расписание RTC",30,586);
    field("День, час","day",30,611,120);field("Ночь, час","night",155,611,120);field("День, °C","spd",280,611,120);field("Ночь, °C","spn",405,611,125);
    apply("Применить расписание",661,()->command("PROG SCHED "+i("day",0,23)+" "+i("night",0,23)+" "+v("spd",-45,150)+" "+v("spn",-45,150),"STATE"));
    button("Отключить программу",30,716,500,42,PANEL,controls(),()->command("PROG OFF","STATE"));
    text("STOP останавливает контур. PROG OFF снимает профиль.",30,787,12,MUTED);
  }
  void diagPage(){
    group("Диагностика устройства",30,302);
    button("DIAG",30,316,160,34,PANEL,controls(),()->command("DIAG","DIAG"));
    button("REGS",200,316,160,34,PANEL,controls(),()->command("REGS","REGS"));
    button("RTC GET",370,316,160,34,PANEL,controls(),()->command("RTC GET","RTC "));
    button("RTC: время ПК",30,360,500,35,PANEL,controls(),()->{
      LocalDateTime t=LocalDateTime.now();command("RTC SET "+t.getYear()+" "+t.getMonthValue()+" "+t.getDayOfMonth()+" "+t.getHour()+" "+t.getMinute()+" "+t.getSecond(),"OK RTC_SET");});
    text("Память настроек (EEPROM)",30,425,15,MUTED);
    button("Сохранить (2 раза)",30,436,160,35,PANEL,controls()&&state.run.equals("STOP"),()->confirmAction("EEPROM SAVE","OK EEPROM_SAVE","Подтвердите запись EEPROM"));
    button("Загрузить (2 раза)",200,436,160,35,PANEL,controls()&&state.run.equals("STOP"),()->confirmAction("EEPROM LOAD","OK EEPROM_LOAD","Подтвердите загрузку EEPROM"));
    button("Defaults (2 раза)",370,436,160,35,PANEL,controls()&&state.run.equals("STOP"),()->confirmAction("EEPROM DEFAULTS","OK DEFAULTS","Подтвердите сброс настроек в RAM"));
    button(record?"Остановить запись CSV":"Записывать CSV",30,487,245,38,record?0xffa32d35:PANEL,identified,()->{if(record)stopRecord();else startRecord();});
    button("Очистить историю",285,487,245,38,PANEL,true,()->{history.clear();clock.reset();});
    text("ID / диагностические ответы",30,552,15,BLUE);
    wrap(ident.isEmpty()?"Нет ID":ident,30,575,500,14,2);
    wrap(diagText,30,624,500,13,5);
    wrap(regsText,30,729,500,12,5);
  }
  void wrap(String s,float x,float y,float w,int sz,int max){
    p.textSize(sz);String line="";int n=0;
    for(String token:s.split(" ")){
      if(p.textWidth(line+" "+token)>w&&!line.isEmpty()){
        text(line,x,y+n*(sz+5),sz,MUTED);n++;line=token;if(n>=max)return;
      }else line+=(line.isEmpty()?"":" ")+token;
    }
    if(n<max)text(line,x,y+n*(sz+5),sz,MUTED);
  }
  void graphs(){
    rect(552,275,824,542,PANEL,BORDER,9);
    text("Телеметрия контроллера",570,302,18,TEXT);
    button("30 с",1118,282,74,29,PANEL,true,()->windowSec=30);
    button("60 с",1198,282,74,29,PANEL,true,()->windowSec=60);
    button("180 с",1278,282,80,29,PANEL,true,()->windowSec=180);
    if(tab==5){logPanel();return;}
    plot(570,320,788,228,"Температура и уставка, °C",0);
    if(tab==1)plot(570,562,788,228,"Слагаемые регулятора P / I / D",2);
    else plot(570,562,788,228,"Выходы: запрос (тонкая) / установлено (толстая), %",1);
    text("Ось X: время ATmega328PB, окно "+windowSec+" с · "+count+" отсчётов",570,808,12,MUTED);
  }
  void plot(float x,float y,float w,float h,String label,int kind){
    rect(x,y,w,h,0xff101c25,BORDER,6);text(label,x+10,y+20,14,TEXT);
    float left=x+60,right=x+w-15,top=y+34,bottom=y+h-33;
    long end=history.isEmpty()?windowSec*1000L:Math.max(windowSec*1000L,history.peekLast().t);
    long begin=end-windowSec*1000L;
    double lo=0,hi=100;
    if(kind==0){lo=Double.POSITIVE_INFINITY;hi=Double.NEGATIVE_INFINITY;
      for(Sample a:history)if(a.t>=begin){lo=Math.min(lo,Math.min(a.s.temp,a.s.sp));hi=Math.max(hi,Math.max(a.s.temp,a.s.sp));}
      if(!Double.isFinite(lo)){lo=0;hi=50;}else{lo=Math.floor((lo-2)/5)*5;hi=Math.ceil((hi+2)/5)*5;if(hi-lo<5)hi=lo+5;}
    }
    if(kind==2){
      lo=0;hi=0;
      for(Sample a:history)if(a.t>=begin){lo=Math.min(lo,Math.min(a.s.p,Math.min(a.s.i,a.s.d)));hi=Math.max(hi,Math.max(a.s.p,Math.max(a.s.i,a.s.d)));}
      lo=Math.floor((lo-1)/5)*5;hi=Math.ceil((hi+1)/5)*5;if(hi-lo<5)hi=lo+5;
    }
    for(int j=0;j<=4;j++){float yy=bottom-(bottom-top)*j/4f;
      p.stroke(BORDER);p.strokeWeight(1);p.line(left,yy,right,yy);text(fmt(lo+(hi-lo)*j/4,0),x+6,yy+4,12,MUTED);
      float xx=left+(right-left)*j/4f;p.line(xx,top,xx,bottom);text(fmt((begin+(end-begin)*j/4.0)/1000,0),xx-9,bottom+18,11,MUTED);
    }
    if(history.isEmpty()){text("Ожидание реальных STATE",left+120,(top+bottom)/2,16,MUTED);return;}
    int n=kind==0?2:kind==2?3:4;
    int[] colors=kind==0?new int[]{BLUE,ORANGE}:kind==2?new int[]{BLUE,GREEN,PURPLE}:new int[]{ORANGE,BLUE,ORANGE,BLUE};
    for(int k=0;k<n;k++){
      Sample prev=null;p.stroke(colors[k]);p.strokeWeight(kind==1&&k>=2?2.8f:1.3f);
      for(Sample a:history){
        if(a.t<begin){prev=null;continue;}
        double val=curve(a.s,kind,k);float px=left+(right-left)*(a.t-begin)/(float)(end-begin);
        float py=bottom-(bottom-top)*(float)((val-lo)/(hi-lo));
        if(prev!=null&&a.t-prev.t<=1200){
          float px0=left+(right-left)*(prev.t-begin)/(float)(end-begin);
          float py0=bottom-(bottom-top)*(float)((curve(prev.s,kind,k)-lo)/(hi-lo));
          p.line(px0,py0,px,py);
        }else p.point(px,py);
        prev=a;
      }
    }
    if(kind==0){text("● Факт",right-180,y+20,12,BLUE);text("● Уставка",right-87,y+20,12,ORANGE);}
    else if(kind==2){text("● P",right-130,y+20,12,BLUE);text("● I",right-85,y+20,12,GREEN);text("● D",right-40,y+20,12,PURPLE);}
    else{text("● OUT1",right-157,y+20,12,ORANGE);text("● OUT2",right-78,y+20,12,BLUE);}
  }
  double curve(ThermProtocol.State s,int kind,int k){if(kind==0)return k==0?s.temp:s.sp;if(kind==2)return k==0?s.p:k==1?s.i:s.d;return k==0?s.out1:k==1?s.out2:k==2?s.p1:s.p2;}
  void logPanel(){
    text("Последние сообщения UART (GET не дублируется)",570,328,14,MUTED);
    ArrayList<String> a=new ArrayList<>(log);int start=Math.max(0,a.size()-23);
    for(int j=start;j<a.size();j++)fitText(a.get(j),570,350+(j-start)*19,784,12,a.get(j).startsWith("RX  ERR")?RED:TEXT);
    text("Некорректные строки: "+(invalid+lines.rejected)+" · STATE: "+count,570,804,13,MUTED);
  }
  void footer(){
    int c=fresh()?GREEN:ORANGE;
    fitText(status,24,840,1352,15,c);
    String stale=serial==null?"Порт закрыт":fresh()?"Связь активна":"Нет свежей телеметрии";
    fitText(stale+" · Только LED-стенд · Поля редактирования — черновики до применения · STOP при завершении; разрыв USB не гарантирует STOP",24,864,1350,13,MUTED);
  }
  public void click(){
    float x=(p.mouseX-ox)/scale,y=(p.mouseY-oy)/scale;
    activeField=null;replaceField=false;
    for(int j=hits.size()-1;j>=0;j--){Hit h=hits.get(j);if(h.inside(x,y)){safe(h.a);return;}}
  }
  public void key(char k,int code){
    if(activeField==null)return;
    if(k==27){values.put(activeField,oldField);activeField=null;return;}
    if(k==10||k==13||k==9){activeField=null;return;}
    String val=values.get(activeField);
    if(k==8||k==127){values.put(activeField,replaceField?"":val.isEmpty()?"":val.substring(0,val.length()-1));replaceField=false;return;}
    if("0123456789.,+-".indexOf(k)>=0){
      if(replaceField)val="";replaceField=false;if(val.length()<16)values.put(activeField,val+k);
    }
  }
}
