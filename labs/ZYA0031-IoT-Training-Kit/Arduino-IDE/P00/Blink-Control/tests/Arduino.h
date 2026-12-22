#pragma once
#include <cstdint>
#include <string>
#define F(x) x
#define LED_BUILTIN 13
#define HIGH 1
#define LOW 0
#define OUTPUT 1
static unsigned long now=0;
static int level=0;
static unsigned long millis(){return now;}
static void pinMode(int,int){}
static void digitalWrite(int,int v){level=v;}
struct SerialMock{
  std::string in,out;
  void begin(int){}
  int available(){return in.size();}
  int read(){char c=in.front();in.erase(0,1);return c;}
  void print(const char*s){out+=s;}
  void print(char c){out+=c;}
  void print(unsigned long v){out+=std::to_string(v);}
  void println(const char*s){out+=s;out+='\n';}
};
static SerialMock Serial;
