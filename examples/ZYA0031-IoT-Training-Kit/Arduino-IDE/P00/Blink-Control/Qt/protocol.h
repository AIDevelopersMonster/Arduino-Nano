#ifndef NANO_BLINK_PROTOCOL_H
#define NANO_BLINK_PROTOCOL_H
#include <string>
#include <sstream>
struct DeviceState {
    bool running=false, led=false;
    int onMs=500, offMs=500;
};
inline bool parseDuration(const std::string &text,int &value) {
    if(text.empty()) return false;
    int n=0;
    for(char c:text) {
        if(c<'0'||c>'9') return false;
        n=n*10+(c-'0');
        if(n>60000) return false;
    }
    if(n<100) return false;
    value=n;
    return true;
}
inline bool parseState(const std::string &line,DeviceState &out) {
    std::istringstream input(line);
    std::string tag,mode,a,b,led,extra;
    DeviceState next;
    if(!(input>>tag>>mode>>a>>b>>led) || input>>extra) return false;
    if(tag!="STATE" || (mode!="RUN"&&mode!="STOP") ||
       (led!="ON"&&led!="OFF") || (mode=="STOP"&&led!="OFF") ||
       !parseDuration(a,next.onMs)||!parseDuration(b,next.offMs)) return false;
    next.running=mode=="RUN";next.led=led=="ON";
    out=next;
    return true;
}
#endif
