#pragma once
#include "platform.hpp"
// The strings stay in Flash; only bytes are fetched when transmitting.
struct FlashText;
#ifdef P03_HOST_TEST
#define TXT(s) (reinterpret_cast<const FlashText *>(s))
#else
#define TXT(s) (reinterpret_cast<const FlashText *>(PSTR(s)))
#endif
static constexpr uint8_t HEX = 16;
class Uart0 {
public:
    void begin();
    void write(uint8_t c);
    int read();                    // -1 when empty
    bool takeRxFault();            // flush corrupted input atomically
    void print(const FlashText *s);
    void print(uint32_t n, uint8_t base=10);
    void print(int n, uint8_t base=10);
    void print(uint8_t n, uint8_t base=10) { print((uint32_t)n,base); }
    void print(uint16_t n, uint8_t base=10) { print((uint32_t)n,base); }
    void print(float n, uint8_t digits=2);
    void println() { write('\r'); write('\n'); }
    template<class T> void println(T x) { print(x); println(); }
    template<class T> void println(T x,uint8_t digits) { print(x,digits); println(); }
};
extern Uart0 uart0;
