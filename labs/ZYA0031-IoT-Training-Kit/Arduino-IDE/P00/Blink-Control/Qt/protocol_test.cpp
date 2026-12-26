#ifdef NDEBUG
#undef NDEBUG
#endif
#include "protocol.h"
#include <cassert>
#include <iostream>
int main() {
    DeviceState s;
    assert(parseState("STATE RUN 200 800 ON",s)&&s.running&&s.led&&s.onMs==200&&s.offMs==800);
    assert(parseState("STATE STOP 500 500 OFF",s)&&!s.running&&!s.led);
    assert(parseState("STATE RUN 100 60000 OFF",s)&&s.onMs==100&&s.offMs==60000);
    for(const char *bad:{"STATE RUN 99 100 OFF","STATE RUN 100 60001 ON","STATE STOP 500 500 ON","STATE RUN -100 500 ON","STATE RUN 100 500 ON extra","LED ON","STATE RUN 99999999999999 500 ON","STATE RUN +100 500 OFF"})
        assert(!parseState(bad,s));
    assert(s.running&&s.onMs==100&&s.offMs==60000);
    std::cout<<"PROTOCOL TEST PASS\n";
}
