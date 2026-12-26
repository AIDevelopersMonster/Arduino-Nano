import java.util.ArrayList;
import java.util.List;

/** BLINKCTRL/1: pure Java parser, framing and bounded event history. */
public final class BlinkProtocol {
    private BlinkProtocol() {}
    public enum Kind { HELLO, STATE, EDGE, ERROR, UNKNOWN }
    public static final class Message {
        public final Kind kind;
        public final boolean running;
        public final int onMs, offMs, level;
        Message(Kind kind, boolean running, int onMs, int offMs, int level) {
            this.kind = kind; this.running = running;
            this.onMs = onMs; this.offMs = offMs; this.level = level;
        }
    }
    public static int duration(String s) {
        if (s == null || !s.matches("[0-9]{1,5}")) return -1;
        int n = Integer.parseInt(s);
        return n >= 100 && n <= 60000 ? n : -1;
    }
    public static String setCommand(String a, String b) {
        int x = duration(a), y = duration(b);
        return x < 0 || y < 0 ? null : "SET " + x + " " + y;
    }
    public static Message parse(String s) {
        if ("BLINKCTRL/1".equals(s)) return new Message(Kind.HELLO,false,0,0,-1);
        if ("LED ON".equals(s)) return new Message(Kind.EDGE,false,0,0,1);
        if ("LED OFF".equals(s)) return new Message(Kind.EDGE,false,0,0,0);
        if (s.startsWith("ERR ") && s.length()>4) return new Message(Kind.ERROR,false,0,0,-1);
        String[] p=s.split(" ",-1);
        if (p.length==5 && p[0].equals("STATE") &&
            (p[1].equals("RUN")||p[1].equals("STOP")) &&
            (p[4].equals("ON")||p[4].equals("OFF"))) {
            int a=duration(p[2]), b=duration(p[3]);
            if (a>=0 && b>=0 && !(p[1].equals("STOP") && p[4].equals("ON")))
                return new Message(Kind.STATE,p[1].equals("RUN"),a,b,p[4].equals("ON")?1:0);
        }
        return new Message(Kind.UNKNOWN,false,0,0,-1);
    }
    /** Feed bytes, emits only complete printable ASCII lines. Invalid frames are discarded. */
    public static final class Decoder {
        private final StringBuilder buf=new StringBuilder();
        private boolean invalid=false;
        public int rejected=0;
        public void reset() {buf.setLength(0); invalid=false; rejected=0;}
        public String feed(int b) {
            if (b<0) return null;
            if (b==10) {
                String line=invalid||buf.length()==0?null:buf.toString();
                if(invalid) rejected++;
                buf.setLength(0); invalid=false; return line;
            }
            if (b==13) return null;
            if (b<32 || b>126 || buf.length()>=256) invalid=true;
            if (!invalid) buf.append((char)b);
            return null;
        }
    }
    public enum Source { STATE, LED, GAP }
    public static final class Point {
        public final long ms;
        public final int level;
        public final Source source;
        Point(long ms,int level,Source source){this.ms=ms;this.level=level;this.source=source;}
    }
    public static final class Trace {
        private final ArrayList<Point> points=new ArrayList<>();
        private static final int LIMIT=4096;
        public void add(long ms,int level,Source s) {
            if (level < -1 || level > 1 || (level==-1)!=(s==Source.GAP))
                throw new IllegalArgumentException("Invalid trace point");
            if (!points.isEmpty()) ms=Math.max(ms,points.get(points.size()-1).ms);
            points.add(new Point(ms,level,s));
            if(points.size()>LIMIT) points.subList(0,points.size()-LIMIT).clear();
        }
        public void gap(long ms){add(ms,-1,Source.GAP);}
        public void clear(){points.clear();}
        public List<Point> window(long from) {
            int i=0;
            while(i<points.size() && points.get(i).ms<from) i++;
            // Preserve a single pre-window point for last-reported-level hold.
            return new ArrayList<>(points.subList(Math.max(0,i-1),points.size()));
        }
    }
}
