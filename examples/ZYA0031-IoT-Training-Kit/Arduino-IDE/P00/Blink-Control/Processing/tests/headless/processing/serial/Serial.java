package processing.serial;
import java.util.ArrayDeque;
public class Serial {
  public static Serial last;
  public final String name;
  public boolean closed;
  public final StringBuilder sent=new StringBuilder();
  ArrayDeque<Integer> queue=new ArrayDeque<>();
  public Serial(Object parent,String name,int baud,char parity,int bits,float stop) {
    if(baud!=115200||parity!='N'||bits!=8||stop!=1)throw new AssertionError("serial config");
    this.name=name;last=this;
  }
  public static String[] list(){return new String[]{"TEST1","TEST2"};}
  public int available(){return queue.size();}
  public int read(){return queue.remove();}
  public void write(String s){sent.append(s);}
  public void stop(){closed=true;}
  public void inject(String s){for(char c:s.toCharArray())queue.add((int)c);}
}
