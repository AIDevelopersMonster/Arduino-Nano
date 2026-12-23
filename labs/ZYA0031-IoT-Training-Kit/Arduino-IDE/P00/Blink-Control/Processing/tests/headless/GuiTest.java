import processing.serial.Serial;
class GuiTest {
 static int n;
 static void check(boolean b){if(!b)throw new AssertionError("check "+(n+1));n++;}
 public static void main(String[] args){
  Sketch s=new Sketch();s.settings();s.setup();s.draw();
  check(!s.ready&&s.level==-1&&s.ports.length==2);
  s.mouseX=400;s.mouseY=120;s.mousePressed();check(s.selected==1);
  s.mouseX=570;s.mousePressed();check(s.uart!=null&&s.uart.name.equals("TEST2")&&!s.ready);
  Serial u=s.uart;s.openedAt=s.clockMs()-2000;s.draw();check(u.sent.toString().equals("GET\n"));
  u.inject("STATE STOP 500 500 OFF\r\n");s.draw();check(s.ready&&!s.running&&s.level==0);
  s.onText="99";s.offText="800";s.applyTiming();check(u.sent.toString().equals("GET\n"));
  s.onText="200";s.applyTiming();check(u.sent.toString().endsWith("SET 200 800\n"));
  u.inject("STATE STOP 200 800 OFF\n");s.draw();check(s.actualOn==200&&s.actualOff==800);
  s.sendCommand("RUN");u.inject("STATE RUN 200 800 ON\nLED OFF\nLED ON\n");s.draw();
  check(s.running&&s.level==1&&s.edgeCount==2);
  s.sendCommand("STOP");u.inject("STATE STOP 200 800 OFF\n");s.draw();check(!s.running&&s.level==0);
  s.lastQuery=s.clockMs()-3000;s.draw();check(s.pending.equals("GET"));
  s.deadline=s.clockMs()-1;s.draw();check(s.uart==null&&!s.ready&&s.level==-1&&u.closed);
  s.connectPort();u=s.uart;u.inject("BLINKCTRL/1\nSTATE STOP 500 500 OFF\n");s.draw();check(s.ready&&s.actualOn==500);
  s.mouseX=990;s.mouseY=345;s.mousePressed();check(s.trace.window(0).isEmpty());
  s.exit();check(s.uart==null&&u.closed);
  System.out.println("PASS: "+n+" headless GUI logic checks (API stubs)");
 }
}
