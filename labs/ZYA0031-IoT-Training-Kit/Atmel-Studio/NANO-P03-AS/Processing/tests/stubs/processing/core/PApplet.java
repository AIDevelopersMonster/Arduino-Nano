package processing.core;
import java.awt.*;
import java.awt.geom.*;
import java.awt.image.BufferedImage;
import java.io.*;
import javax.imageio.ImageIO;
public class PApplet implements PConstants {
  public int width=1400,height=880,mouseX,mouseY,keyCode; public char key;
  public Surface surface=new Surface();
  public static class Surface {public void setTitle(String x){} public void setResizable(boolean x){}}
  public String sketchPath(String s){return System.getProperty("java.io.tmpdir")+"/p03-ui-test/"+s;}
  public PFont createFont(String n,float s,boolean b){return new PFont();}
  public void textFont(PFont p){} public void textAlign(int a,int b){}
  public void size(int w,int h,String renderer){width=w;height=h;}
  public void frameRate(float f){} public void exit(){}
  private BufferedImage im=new BufferedImage(width,height,BufferedImage.TYPE_INT_RGB);
  private Graphics2D g=im.createGraphics();
  private int fill=0xffffffff,stroke=0xffffffff;
  private boolean drawFill=true,drawStroke=true; private AffineTransform saved;
  public PApplet(){g.setRenderingHint(RenderingHints.KEY_ANTIALIASING,RenderingHints.VALUE_ANTIALIAS_ON);textSize(16);}
  public void textSize(float n){g.setFont(new Font("SansSerif",Font.PLAIN,(int)n));}
  public float textWidth(String s){return g.getFontMetrics().stringWidth(s);}
  public void fill(int c){fill=c;drawFill=true;} public void noFill(){drawFill=false;}
  public void stroke(int c){stroke=c;drawStroke=true;} public void noStroke(){drawStroke=false;}
  public void strokeWeight(float n){g.setStroke(new BasicStroke(n));}
  public void background(int c){g.setColor(new Color(c,true));g.fillRect(0,0,width,height);}
  public void pushMatrix(){saved=g.getTransform();} public void popMatrix(){g.setTransform(saved);}
  public void translate(float x,float y){g.translate(x,y);} public void scale(float n){g.scale(n,n);}
  public void text(String s,float x,float y){g.setColor(new Color(fill,true));g.drawString(s,x,y);}
  public void rect(float x,float y,float w,float h,float r){
    Shape shape=new RoundRectangle2D.Float(x,y,w,h,r*2,r*2);
    if(drawFill){g.setColor(new Color(fill,true));g.fill(shape);}
    if(drawStroke){g.setColor(new Color(stroke,true));g.draw(shape);}
  }
  public void line(float x,float y,float a,float b){if(drawStroke){g.setColor(new Color(stroke,true));g.draw(new Line2D.Float(x,y,a,b));}}
  public void point(float x,float y){line(x,y,x,y);}
  public void savePreview(String path)throws IOException{ImageIO.write(im,"png",new File(path));}
}
