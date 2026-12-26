import processing.serial.*;
ThermUI ui;
void settings() { size(1400, 880, JAVA2D); }
void setup() {
  surface.setTitle("KONTAKTS | NANO-P03-AS — Терморегулятор");
  surface.setResizable(true);
  frameRate(30);
  ui = new ThermUI(this);
}
void draw() { ui.draw(); }
void mousePressed() { ui.click(); }
void keyPressed() { ui.key(key, keyCode); if (key == ESC) key = 0; }
public void exit() { if (ui != null) ui.shutdown(); super.exit(); }
