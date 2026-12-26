// Optional test: Java compile of the PDE body + GUI state logic with minimal API stubs.
// Not a Processing preprocessor, renderer, native serial library or hardware test.
import javax.tools.ToolProvider;
import java.nio.file.*;
import java.net.*;
import java.util.Comparator;
public class RunHeadless {
 public static void main(String[] args)throws Exception{
  Path root=Path.of(args.length==0?".":args[0]).toAbsolutePath();
  Path stubs=root.resolve("tests/headless");
  Path out=Files.createTempDirectory("blink-pde-check");
  try {
    StringBuilder imports=new StringBuilder(),body=new StringBuilder();
    for(String l:Files.readAllLines(root.resolve("BlinkControlProcessing/BlinkControlProcessing.pde"))){
      (l.startsWith("import ")?imports:body).append(l).append('\n');
    }
    Path sketch=out.resolve("Sketch.java");
    Files.writeString(sketch,imports+"\nclass Sketch extends PApplet {\n"+body+"\n}\n");
    var compiler=ToolProvider.getSystemJavaCompiler();
    if(compiler==null)throw new IllegalStateException("Java 17+ JDK compiler required");
    int code=compiler.run(null,null,null,"-encoding","UTF-8","-d",out.toString(),
      stubs.resolve("PApplet.java").toString(),stubs.resolve("processing/serial/Serial.java").toString(),
      sketch.toString(),stubs.resolve("GuiTest.java").toString(),
      root.resolve("BlinkControlProcessing/BlinkProtocol.java").toString());
    if(code!=0)throw new IllegalStateException("compile failed");
    try(var loader=new URLClassLoader(new URL[]{out.toUri().toURL()})){
      var m=loader.loadClass("GuiTest").getMethod("main",String[].class);
      m.setAccessible(true);m.invoke(null,(Object)new String[0]);
    }
  } finally {
   try(var files=Files.walk(out)){for(Path p:files.sorted(Comparator.reverseOrder()).toList())Files.delete(p);}
  }
 }
}
