#include <cassert>
#include "../NANO_P00_4_BlinkControl/NANO_P00_4_BlinkControl.ino"
void feed(const char *s){Serial.in+=s;while(Serial.available())loop();}
int main(){
 setup(); assert(!level && Serial.out.find("STATE STOP 500 500 OFF")!=std::string::npos);
 feed("SET 200 800\nRUN\n");assert(level && running && onMs==200 && offMs==800);
 now=199;loop();assert(level);
 now=200;loop();assert(!level);
 now=999;loop();assert(!level);
 now=1000;loop();assert(level);
 feed("SET 0 500\nSET 100 60001\nSET 100 200 extra\n");assert(onMs==200 && offMs==800);
 feed("STOP\n");assert(!level && !running);
 now=99999;loop();assert(!level);
 feed("GET\n");assert(Serial.out.find("STATE STOP 200 800 OFF")!=std::string::npos);
 feed("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nRUN\r\n");assert(running&&level);
}
