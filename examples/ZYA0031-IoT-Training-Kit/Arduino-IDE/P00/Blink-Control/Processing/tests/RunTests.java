import javax.tools.ToolProvider;
import java.nio.file.*;
import java.net.*;
import java.util.Comparator;

public class RunTests {
    public static void main(String[] args) throws Exception {
        Path root=Path.of(args.length==0?".":args[0]).toAbsolutePath();
        Path out=Files.createTempDirectory("blink-protocol-test");
        try {
            var compiler=ToolProvider.getSystemJavaCompiler();
            if(compiler==null) throw new IllegalStateException("Java 17+ JDK compiler required");
            int code=compiler.run(null,null,null,"-encoding","UTF-8","-d",out.toString(),
                root.resolve("BlinkControlProcessing/BlinkProtocol.java").toString(),
                root.resolve("tests/ProtocolSelfTest.java").toString());
            if(code!=0)throw new IllegalStateException("Compilation failed: "+code);
            try(var loader=new URLClassLoader(new URL[]{out.toUri().toURL()})){
                loader.loadClass("ProtocolSelfTest").getMethod("main",String[].class).invoke(null,(Object)new String[0]);
            }
        } finally {
            try(var files=Files.walk(out)){for(Path p:files.sorted(Comparator.reverseOrder()).toList())Files.delete(p);}
        }
    }
}
