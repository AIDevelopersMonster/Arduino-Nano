package processing.serial;
import processing.core.PApplet;
import java.util.*;
public class Serial {
  public final ArrayDeque<Integer> input=new ArrayDeque<>();
  public final ArrayList<String> tx=new ArrayList<>();
  public boolean stopped,dtr,rts;
  public static String[] list(){return new String[]{"TEST-PORT"};}
  public Serial(PApplet p,String name,int rate,char parity,int bits,float stop){}
  public void setDTR(boolean x){dtr=x;} public void setRTS(boolean x){rts=x;}
  public void clear(){input.clear();}
  public int available(){return input.size();}
  public int read(){return input.isEmpty()?-1:input.removeFirst();}
  public void write(String s){if(stopped)throw new IllegalStateException("closed");tx.add(s);}
  public void stop(){stopped=true;}
  public void inject(String s){for(char c:s.toCharArray())input.add((int)c);}
}
