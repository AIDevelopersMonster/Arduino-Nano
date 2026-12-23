class PFont {}
class PApplet {
  int mouseX,mouseY;char key;
  static final int LEFT=0,BASELINE=1,CENTER=2;
  static final char ENTER=10,RETURN=13,TAB=9,BACKSPACE=8,DELETE=127;
  static class Surface {void setTitle(String s){}}
  Surface surface=new Surface();
  void size(int a,int b){} PFont createFont(String a,int b){return new PFont();}
  void frameRate(float n){}void background(int a){}void stroke(int a){}void noStroke(){}
  void line(float a,float b,float c,float d){}void fill(int a){}void ellipse(float a,float b,float c,float d){}
  void rect(float a,float b,float c,float d){}void rect(float a,float b,float c,float d,float e){}
  void textFont(PFont f){}void textSize(float n){}void textAlign(int a,int b){}void text(String s,float a,float b){}
  void strokeWeight(float n){}int max(int a,int b){return Math.max(a,b);}float min(float a,float b){return Math.min(a,b);}
  String str(int n){return Integer.toString(n);}
  public void exit(){}
}
