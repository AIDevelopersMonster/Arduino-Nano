#ifndef NANO_P03_TWI0_RTC_H
#define NANO_P03_TWI0_RTC_H

#include "config.h"

extern RtcStatus g_rtcStatus;
extern RtcTime   g_rtcTime;

void twi0_init_100khz(void);
void rtc_read(void);
bool rtc_write(uint16_t yr, uint8_t mo, uint8_t dy, uint8_t hh, uint8_t mm, uint8_t ss);

#endif /* NANO_P03_TWI0_RTC_H */
