import java.nio.file.*;
import java.util.*;
import processing.core.*;
import processing.serial.Serial;
public class TestTherm {
  static int checks=0;
  static void check(boolean b,String label){if(!b)throw new AssertionError(label);checks++;System.out.println("PASS "+label);}
  static void invalid(Runnable r,String label){try{r.run();throw new AssertionError("accepted "+label);}catch(IllegalArgumentException expected){check(true,label);}}
  static String row(String run,String src,String temp,String sp,String out1,String p1,String fault,long t){
    return "STATE "+run+" PID 2HC PWM SRC="+src+" PROG=OFF FLT="+fault+" TEMP="+temp+" SP="+sp+" OUT1="+out1+" OUT2=0.0 P1="+p1+" P2=0 ACT="+(p1.equals("0")?"0":"1")+" BLK=0 P=5.0 I=2.0 D=-1.0 ADC=558 T="+t;
  }
  public static void main(String[] args)throws Exception {
    List<String> fixture=Files.readAllLines(Paths.get("tests/state-fixture.txt"));
    int actual=0;for(String line:fixture){if(!line.isBlank()){ThermProtocol.parseState(line);actual++;}}
    check(actual==40,"40 real STATE rows from v0.1 hardware regression");
    String s=row("RUN","PLANT","25.5","35","60","500","NONE",0xffffffffL);
    ThermProtocol.State st=ThermProtocol.parseState(s);
    check(st.p1==50&&st.out1==60&&st.d==-1&&st.t==4294967295L,"applied permille, requested percent, signed D, uint32");
    invalid(()->ThermProtocol.parseState(s.replace("TEMP=25.5","TEMP=nan")),"reject NaN");
    invalid(()->ThermProtocol.parseState(s.replace("ADC=558","ADC=2048")),"reject invalid ADC");
    invalid(()->ThermProtocol.parseState(s.replace("P1=500","P1=1200")),"reject invalid applied output");
    invalid(()->ThermProtocol.parseState(s+" T=0"),"reject duplicate key");
    invalid(()->ThermProtocol.parseState(s.replace(" SP=35","")),"reject omitted key");
    check(ThermProtocol.physical("12,50",-45,150,false).equals("12.5"),"comma decimal normalized");
    check(ThermProtocol.physical("200.0",100,2000,true).equals("200"),"integer normalization");
    check(ThermProtocol.physical("-0,25",-20,20,false).equals("-0.25"),"signed physical value");
    invalid(()->ThermProtocol.physical("200.5",100,2000,true),"integer guard");
    invalid(()->ThermProtocol.physical("1e2",0,200,false),"reject exponent");
    invalid(()->ThermProtocol.physical("0.1234",0,1,false),"AVR three fractional digits");
    invalid(()->ThermProtocol.physical("201",0,200,false),"range guard");
    invalid(()->ThermProtocol.physical("1\nRUN 1",0,200,false),"reject command injection");
    check(ThermProtocol.supportedId("ID NANO-P03-AS 0.2 THERM/1 ATmega328PB 16000000"),"identify v0.2");
    check(!ThermProtocol.supportedId("ID OTHER 0.2 THERM/1 ATmega328PB 16000000"),"reject wrong target");
    ThermProtocol.Lines f=new ThermProtocol.Lines();String got=null;
    for(char c:(s+"\r\n").toCharArray()){String l=f.feed(c);if(l!=null)got=l;}
    check(s.equals(got),"split byte-by-byte CRLF");
    f.feed(3);f.feed(10);check(f.rejected==1,"binary line discarded");
    for(int j=0;j<600;j++)f.feed('X');f.feed(10);
    check(f.rejected==2,"oversized line discarded");
    for(char c:"ID\n".toCharArray()){String l=f.feed(c);if(l!=null)got=l;}
    check(got.equals("ID"),"framing recovery after corrupt line");
    ThermProtocol.Clock clock=new ThermProtocol.Clock();
    check(clock.accept(0xfffffff0L)==0&&clock.accept(0x10L)==32,"MCU wrap");
    check(clock.accept(5)==-1,"MCU reset clears epoch");
    PApplet p=new PApplet();ThermUI u=new ThermUI(p);
    u.draw();check(!u.controls(),"offline controls disabled");
    u.open();Serial serial=u.serial;check(serial!=null&&serial.dtr&&!serial.rts,"mock port 115200 DTR/RTS");
    for(int j=0;j<4;j++){u.nextHello=0;u.pump();}
    check(serial.tx.equals(Arrays.asList("\n","DVSTREAM 0\n","STREAM 0\n","ID\n")),"handshake and text mode recovery");
    serial.inject("ID NANO-P03-AS 0.2 THERM/1 ATmega328PB 16000000\r\n");u.pump();
    check(u.identified&&!u.ready&&serial.tx.get(serial.tx.size()-1).equals("RUN 0\n"),"ID then STOP before controls");
    String stop=row("STOP","PLANT","25.5","35","0","0","NONE",1000);
    serial.inject(stop+"\r\n");u.pump();check(u.ready&&u.pending.text.equals("DIAG"),"STOP confirmed then DIAG");
    serial.inject("DIAG VCC=5210mV MCUT=22.2C ADC8=289 ADC1=559 B=3950 R0=10000 KP=12.00 KI=0.400 KD=4.00 TS=200 WIN=4 DEL=0/0/0/2 RTC=HALTED STEPS=800\r\n");
    u.pump();check(u.values.get("kp").equals("12.00"),"DIAG populates supported draft values");
    // Complete periodic poll, then send command, require actual readback.
    if(u.pending!=null){serial.inject(stop+"\n");u.pump();}
    u.command("SP 40","STATE");
    if(u.pending!=null&&u.pending.text.equals("GET")){serial.inject(stop+"\n");u.pump();}
    check(u.pending!=null&&u.pending.text.equals("SP 40"),"send setpoint command");
    serial.inject(stop+"\n");u.pump();check(u.pending!=null&&u.pending.text.equals("SP 40"),"old state not accepted as new setpoint");
    serial.inject(row("STOP","PLANT","25.5","40","0","0","NONE",1200)+"\n");u.pump();
    check(u.state.sp==40&&(u.pending==null||u.pending.text.equals("GET")),"setpoint verified by STATE");
    for(int j=0;j<40;j++)u.receive(row("RUN","PLANT",String.format(Locale.ROOT,"%.2f",25.5+j*.28),"40","60","500","NONE",1400+j*200));
    check(u.history.size()>20&&u.fresh(),"MCU timestamp history");
    for(int j=0;j<6;j++){u.tab=j;u.draw();}
    check(true,"all six GUI tabs drawn against mock Processing API");
    u.tab=0;u.draw(); if(args.length>0)p.savePreview(args[0]);
    u.startRecord();u.receive(row("RUN","PLANT","36","40","60","500","NONE",10000));
    Path csv=u.csvPath;u.stopRecord();check(Files.readAllLines(csv).size()==2,"CSV records actual STATE only");Files.delete(csv);
    u.emergencyStop();check(serial.tx.get(serial.tx.size()-1).equals("RUN 0\n"),"STOP priority");
    serial.inject(row("STOP","PLANT","36","40","0","0","NONE",10200)+"\n");u.pump();
    u.disconnect();serial.inject(row("STOP","PLANT","36","40","0","0","NONE",10400)+"\n");u.pump();
    check(u.serial==null&&serial.stopped,"disconnect only after confirmed STOP");
    System.out.println("HOST PASS "+checks+" checks (Java and mock Processing API; not real Processing or COM)");
  }
}
