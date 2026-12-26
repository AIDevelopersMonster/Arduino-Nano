import java.util.List;
import java.nio.charset.StandardCharsets;
public class ProtocolSelfTest {
    private static int count;
    static void check(boolean ok,String description) {
        if(!ok) throw new AssertionError(description);
        count++;
    }
    static String feed(BlinkProtocol.Decoder d,String s) {
        String out=null;
        for(byte b:s.getBytes(StandardCharsets.US_ASCII)){
            String q=d.feed(b&255);
            if(q!=null)out=q;
        }
        return out;
    }
    public static void main(String[] args) {
        check(BlinkProtocol.parse("BLINKCTRL/1").kind==BlinkProtocol.Kind.HELLO,"boot");
        BlinkProtocol.Message m=BlinkProtocol.parse("STATE RUN 200 800 ON");
        check(m.kind==BlinkProtocol.Kind.STATE&&m.running&&m.level==1&&m.onMs==200&&m.offMs==800,"RUN state");
        m=BlinkProtocol.parse("STATE STOP 500 500 OFF");
        check(m.kind==BlinkProtocol.Kind.STATE&&!m.running&&m.level==0,"STOP state");
        check(BlinkProtocol.parse("LED OFF").level==0,"OFF event");
        check(BlinkProtocol.parse("LED ON").level==1,"ON event");
        check(BlinkProtocol.parse("ERR RANGE_OR_FORMAT").kind==BlinkProtocol.Kind.ERROR,"ERR");
        for(String s:new String[]{"STATE RUN 99 500 ON","STATE RUN 500 60001 OFF","STATE STOP 100 100 ON","STATE WAIT 500 500 ON","STATE RUN +500 500 ON","STATE RUN 100 100 ON extra","LED MAYBE","garbage"}) 
            check(BlinkProtocol.parse(s).kind==BlinkProtocol.Kind.UNKNOWN,s);
        check("SET 100 60000".equals(BlinkProtocol.setCommand("100","60000")),"limits");
        for(String s:new String[]{"99","60001","-1","1.5","", "999999999999999999999999999"})
            check(BlinkProtocol.setCommand(s,"500")==null,"invalid duration: "+s);
        BlinkProtocol.Decoder d=new BlinkProtocol.Decoder();
        check(feed(d,"STATE RUN 200")==null,"partial");
        check("STATE RUN 200 800 ON".equals(feed(d," 800 ON\r\n")),"split and CRLF");
        check("LED OFF".equals(feed(d,"LED OFF\n")),"LF");
        check(feed(d,"x".repeat(257)+"\n")==null&&d.rejected==1,"overflow");
        check("LED ON".equals(feed(d,"LED ON\n")),"overflow recovery");
        d.feed(255);check(feed(d,"LED OFF\n")==null&&d.rejected==2,"non ASCII");
        check("LED OFF".equals(feed(d,"LED OFF\n")),"corruption recovery");
        BlinkProtocol.Trace t=new BlinkProtocol.Trace();
        t.add(100,1,BlinkProtocol.Source.STATE);
        t.add(300,0,BlinkProtocol.Source.LED);
        t.add(1100,1,BlinkProtocol.Source.LED);
        List<BlinkProtocol.Point> p=t.window(200);
        check(p.size()==3&&p.get(0).ms==100&&p.get(1).ms==300,"pre-window anchor plus actual observations");
        t.gap(1200);
        t.add(1300,0,BlinkProtocol.Source.STATE);
        p=t.window(1150);
        check(p.size()==3&&p.get(1).level==-1&&p.get(1).source==BlinkProtocol.Source.GAP,"explicit gap");
        t.clear();check(t.window(0).isEmpty(),"clear creates no samples");
        t.add(50,1,BlinkProtocol.Source.LED);t.add(40,0,BlinkProtocol.Source.LED);
        check(t.window(0).get(1).ms==50,"monotonic");
        for(int i=0;i<5000;i++)t.add(100+i,i%2,BlinkProtocol.Source.LED);
        check(t.window(0).size()==4096,"bounded history");
        System.out.println("PASS: "+count+" checks");
    }
}
