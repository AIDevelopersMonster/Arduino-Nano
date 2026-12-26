import java.util.*;
import java.math.BigDecimal;

/** Wire data only; no Processing or hardware dependency. */
public final class ThermProtocol {
  public static final class State {
    public final String run, ctrl, topology, output, source, program, fault;
    public final double temp, sp, out1, out2, p1, p2, p, i, d;
    public final int adc, act, blocked;
    public final long t;
    State(String[] a, Map<String,String> m) {
      run=choice(a[1],"RUN","STOP"); ctrl=choice(a[2],"PID","ONOFF","MANUAL","AUTOTUNE");
      topology=choice(a[3],"1H","1C","2HC","2ST"); output=choice(a[4],"PWM","SLOW","RELAY");
      source=choice(m.get("SRC"),"NTC","SIM","PLANT");
      program=choice(m.get("PROG"),"OFF","SOAK","RAMP","SCHED"); fault=choice(m.get("FLT"),"NONE","OPEN","SHORT","OVERTEMP","UNDERTEMP","RUNAWAY");
      temp=number(m,"TEMP",-100,300); sp=number(m,"SP",-100,300);
      out1=number(m,"OUT1",0,100); out2=number(m,"OUT2",0,100);
      p1=integer(m,"P1",0,1000)/10.0; p2=integer(m,"P2",0,1000)/10.0;
      p=number(m,"P",-1e9,1e9); i=number(m,"I",-1e9,1e9); d=number(m,"D",-1e9,1e9);
      adc=(int)integer(m,"ADC",0,1023); act=(int)integer(m,"ACT",0,1);
      blocked=(int)integer(m,"BLK",0,1); t=integer(m,"T",0,4294967295L);
    }
  }
  static String choice(String s,String... allowed) {
    for(String a:allowed) if(a.equals(s)) return s;
    throw new IllegalArgumentException("Unexpected enum: "+s);
  }
  static String required(Map<String,String> m,String k) {
    String v=m.get(k); if(v==null||v.isEmpty()) throw new IllegalArgumentException("Missing "+k); return v;
  }
  public static Map<String,String> fields(String line) {
    Map<String,String> out=new LinkedHashMap<>();
    for(String token:line.split(" +")) {
      int j=token.indexOf('=');
      if(j>0) {
        String k=token.substring(0,j),v=token.substring(j+1);
        if(out.put(k,v)!=null) throw new IllegalArgumentException("Duplicate "+k);
      }
    }
    return out;
  }
  static double number(Map<String,String> m,String k,double lo,double hi) {
    double v=Double.parseDouble(required(m,k));
    if(!Double.isFinite(v)||v<lo||v>hi) throw new IllegalArgumentException("Invalid "+k); return v;
  }
  static long integer(Map<String,String> m,String k,long lo,long hi) {
    long v=Long.parseLong(required(m,k));
    if(v<lo||v>hi) throw new IllegalArgumentException("Invalid "+k); return v;
  }
  public static State parseState(String line) {
    String[] a=line.trim().split(" +");
    if(a.length<5||!a[0].equals("STATE")) throw new IllegalArgumentException("Not STATE");
    return new State(a,fields(line));
  }
  public static boolean supportedId(String line) {
    return line.matches("ID NANO-P03-AS 0\\.[123] THERM/1 ATmega328PB 16000000");
  }
  // Decimal input, dot or comma; no scientific notation or excess firmware precision (three fractional digits).
  public static String physical(String input,double min,double max,boolean whole) {
    String s=input.trim().replace(',','.');
    if(s.length()>16||!s.matches("[+-]?(?:[0-9]+(?:\\.[0-9]{1,3})?|\\.[0-9]{1,3})"))
      throw new IllegalArgumentException("Введите число (до 3 знаков после запятой)");
    BigDecimal n=new BigDecimal(s);
    if(n.compareTo(BigDecimal.valueOf(min))<0||n.compareTo(BigDecimal.valueOf(max))>0)
      throw new IllegalArgumentException("Допустимо: "+min+" … "+max);
    if(whole&&n.stripTrailingZeros().scale()>0) throw new IllegalArgumentException("Требуется целое число");
    return n.stripTrailingZeros().toPlainString();
  }
  // Fixed maximum line, discard damaged input until LF. Accept CRLF and LF.
  public static final class Lines {
    private final StringBuilder b=new StringBuilder();
    private boolean bad=false;
    public int rejected=0;
    public String feed(int c) {
      if(c==10) {
        String line=!bad?b.toString():null;
        if(bad) rejected++;
        b.setLength(0); bad=false;
        return line;
      }
      if(c==13) return null;
      if(c<32||c>126||b.length()>=512) bad=true;
      if(!bad) b.append((char)c);
      return null;
    }
  }
  // MCU milliseconds, no invented samples. Reset / large backward jump starts new epoch.
  public static final class Clock {
    long last=-1, elapsed=0;
    public long accept(long t) {
      if(last<0){last=t;return 0;}
      long delta=(t-last+4294967296L)%4294967296L;
      last=t;
      if(delta>60000){elapsed=0;return -1;}
      elapsed+=delta; return elapsed;
    }
    public void reset(){last=-1;elapsed=0;}
  }
}
