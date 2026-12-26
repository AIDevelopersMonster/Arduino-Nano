#pragma once
// Register/driver substitutes strictly for host-side logical testing.
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <array>
#include <cstring>
#define _BV(n) (1U<<(n))
#define ISR(x) void x()
inline void cli() {}
inline void sei() {}
inline void wdt_reset() {}
inline void _delay_us(double) {}
inline void _delay_ms(double) {}
inline uint8_t pgm_read_byte(const char *p) { return (uint8_t)*p; }
inline std::string host_tx;
inline void host_uart_put(uint8_t c) { host_tx+=(char)c; }
inline std::array<uint8_t,1024> host_eeprom=[] { std::array<uint8_t,1024> a{}; a.fill(255); return a; }();
inline uint8_t eeprom_read_byte(const uint8_t *p) { return host_eeprom.at((uintptr_t)p); }
inline void eeprom_update_byte(uint8_t *p,uint8_t v) { host_eeprom.at((uintptr_t)p)=v; }
inline bool host_rtc_present=false;
inline uint8_t host_rtc[7]={0x05,0x04,0x13,1,0x26,0x12,0x26};
inline bool host_twi_write(uint8_t a,const uint8_t *d,uint8_t n) {
  if(!host_rtc_present || a!=0x68 || n!=8 || d[0]!=0) return false;
  std::memcpy(host_rtc,d+1,7); return true;
}
inline bool host_twi_read(uint8_t a,uint8_t r,uint8_t *d,uint8_t n) {
  if(!host_rtc_present || a!=0x68 || r!=0 || n!=7) return false;
  std::memcpy(d,host_rtc,7); return true;
}
#define OCF2A 1
#define OCF3A 1
#define OCF4A 1
#define INTF0 0
#define INT0 0
#define ACI 4
#define ACO 5
#define ACD 7
#define WDRF 3
#define WDE 3
#define WDCE 4
#define WDP0 0
#define WDP1 1
#define WDP2 2
#define PRSPI0 2
#define PRUSART1 4
#define PRTIM3 0
#define PRSPI1 2
#define PRTIM4 3
#define PRPTC 4
#define PRTWI1 5
#define ISC00 0
#define ISC01 1
#define OCIE2A 1
#define OCIE3A 1
#define OCIE4A 1
#define ADPS0 0
#define ADPS1 1
#define ADPS2 2
#define ADSC 6
#define ADEN 7
#define REFS0 6
#define REFS1 7
#define ADC1D 1
#define WGM11 1
#define COM1B0 4
#define COM1B1 5
#define COM1A0 6
#define COM1A1 7
#define CS10 0
#define CS11 1
#define WGM12 3
#define WGM13 4
#define CS30 0
#define CS32 2
#define WGM32 3
#define CS40 0
#define CS41 1
#define WGM42 3
#define WGM21 1
#define CS22 2
#define TWEN 2
#define TWSTO 4
#define TWSTA 5
#define TWEA 6
#define TWINT 7
#define U2X0 1
#define UPE0 2
#define DOR0 3
#define FE0 4
#define UDRE0 5
#define TXEN0 3
#define RXEN0 4
#define RXCIE0 7
#define UCSZ00 1
#define UCSZ01 2
inline uint8_t host_DDRB=0;
#define DDRB host_DDRB
inline uint8_t host_PORTB=0;
#define PORTB host_PORTB
inline uint8_t host_DDRC=0;
#define DDRC host_DDRC
inline uint8_t host_PORTC=0;
#define PORTC host_PORTC
inline uint8_t host_PIND=0;
#define PIND host_PIND
inline uint8_t host_DDRD=0;
#define DDRD host_DDRD
inline uint8_t host_PORTD=0;
#define PORTD host_PORTD
inline uint8_t host_DDRE=0;
#define DDRE host_DDRE
inline uint8_t host_PORTE=0;
#define PORTE host_PORTE
inline uint8_t host_TIFR2=0;
#define TIFR2 host_TIFR2
inline uint8_t host_TIFR3=0;
#define TIFR3 host_TIFR3
inline uint8_t host_TIFR4=0;
#define TIFR4 host_TIFR4
inline uint8_t host_EIFR=0;
#define EIFR host_EIFR
inline uint8_t host_EIMSK=0;
#define EIMSK host_EIMSK
inline uint8_t host_MCUSR=0;
#define MCUSR host_MCUSR
inline uint8_t host_WDTCSR=0;
#define WDTCSR host_WDTCSR
inline uint8_t host_PRR0=0;
#define PRR0 host_PRR0
inline uint8_t host_PRR1=0;
#define PRR1 host_PRR1
inline uint8_t host_EICRA=0;
#define EICRA host_EICRA
inline uint8_t host_TIMSK1=0;
#define TIMSK1 host_TIMSK1
inline uint8_t host_TIMSK2=0;
#define TIMSK2 host_TIMSK2
inline uint8_t host_TIMSK3=0;
#define TIMSK3 host_TIMSK3
inline uint8_t host_TIMSK4=0;
#define TIMSK4 host_TIMSK4
inline uint16_t host_ADC=0;
#define ADC host_ADC
inline uint8_t host_ADMUX=0;
#define ADMUX host_ADMUX
inline uint8_t host_DIDR0=0;
#define DIDR0 host_DIDR0
inline uint8_t host_TCCR1A=0;
#define TCCR1A host_TCCR1A
inline uint8_t host_TCCR1B=0;
#define TCCR1B host_TCCR1B
inline uint16_t host_TCNT1=0;
#define TCNT1 host_TCNT1
inline uint16_t host_ICR1=0;
#define ICR1 host_ICR1
inline uint16_t host_OCR1A=0;
#define OCR1A host_OCR1A
inline uint16_t host_OCR1B=0;
#define OCR1B host_OCR1B
inline uint8_t host_TCCR3A=0;
#define TCCR3A host_TCCR3A
inline uint8_t host_TCCR3B=0;
#define TCCR3B host_TCCR3B
inline uint16_t host_TCNT3=0;
#define TCNT3 host_TCNT3
inline uint16_t host_OCR3A=0;
#define OCR3A host_OCR3A
inline uint8_t host_TCCR4A=0;
#define TCCR4A host_TCCR4A
inline uint8_t host_TCCR4B=0;
#define TCCR4B host_TCCR4B
inline uint16_t host_TCNT4=0;
#define TCNT4 host_TCNT4
inline uint16_t host_OCR4A=0;
#define OCR4A host_OCR4A
inline uint8_t host_TCCR2A=0;
#define TCCR2A host_TCCR2A
inline uint8_t host_TCCR2B=0;
#define TCCR2B host_TCCR2B
inline uint8_t host_TCNT2=0;
#define TCNT2 host_TCNT2
inline uint8_t host_OCR2A=0;
#define OCR2A host_OCR2A
inline uint8_t host_TWBR0=0;
#define TWBR0 host_TWBR0
inline uint8_t host_TWSR0=0;
#define TWSR0 host_TWSR0
inline uint8_t host_TWDR0=0;
#define TWDR0 host_TWDR0
#ifdef P03_TWI_REGISTER_TEST
#include <vector>
struct TwiSample { uint8_t status, value; };
inline std::vector<TwiSample> host_twi_samples;
inline size_t host_twi_index=0;
inline bool host_twi_stop_stuck=false;
inline unsigned host_twi_stops=0;
struct HostTwcr0 {
  uint8_t value=0;
  operator uint8_t() const { return value; }
  HostTwcr0 &operator=(uint8_t v) {
    value=v;
    if(v&_BV(TWSTO)) {
      ++host_twi_stops;
      if(!host_twi_stop_stuck) value&=~_BV(TWSTO);
    } else if(v&_BV(TWINT)) {
      if(host_twi_index<host_twi_samples.size()) {
        auto sample=host_twi_samples[host_twi_index++];
        host_TWSR0=sample.status; host_TWDR0=sample.value;
      } else value&=~_BV(TWINT); // simulate bus stuck/no progress
    }
    return *this;
  }
};
inline HostTwcr0 host_TWCR0;
#else
inline uint8_t host_TWCR0=0;
#endif
#define TWCR0 host_TWCR0
inline uint8_t host_UCSR0A=0;
#define UCSR0A host_UCSR0A
inline uint8_t host_UCSR0B=0;
#define UCSR0B host_UCSR0B
inline uint8_t host_UCSR0C=0;
#define UCSR0C host_UCSR0C
inline uint16_t host_UBRR0=0;
#define UBRR0 host_UBRR0
inline uint8_t host_UDR0=0;
#define UDR0 host_UDR0

// AD conversion completes immediately and returns deterministic synthetic values.
inline uint16_t host_adc_ntc=543;
struct HostAdcsra {
  uint8_t value=0;
  operator uint8_t() const { return value; }
  HostAdcsra &operator=(uint8_t v) {
    value=v&~_BV(ADSC);
    if(v&_BV(ADSC)) {
      switch(ADMUX&15) { case 14: ADC=216; break; case 8: ADC=287; break; default: ADC=host_adc_ntc; }
    }
    return *this;
  }
  HostAdcsra &operator|=(uint8_t v) { return *this=(value|v); }
};
inline HostAdcsra host_ADCSRA;
#define ADCSRA host_ADCSRA
struct HostAcsr {
  uint8_t value=0;
  operator uint8_t() const { return value; }
  HostAcsr &operator=(uint8_t v) { value=v&~_BV(ACI); return *this; }
};
inline HostAcsr host_ACSR;
#define ACSR host_ACSR
#define TIMER2_COMPA_vect host_timer2
#define TIMER3_COMPA_vect host_timer3
#define TIMER4_COMPA_vect host_timer4
#define INT0_vect host_int0
#define USART0_RX_vect host_usart_rx
void host_usart_rx();
#define PB0 0
#define PB1 1
#define PB2 2
#define PB5 5
#define PC4 4
#define PC5 5
#define PD2 2
#define PD3 3
inline uint8_t SREG=0;
