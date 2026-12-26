#ifndef NANO_P03_HAL_328PB_H
#define NANO_P03_HAL_328PB_H

#include "config.h"

extern uint8_t g_mcusrBoot;
extern uint16_t g_physOut1;
extern uint16_t g_physOut2;

void hal_init_early(void);
void hal_init_timers_and_extint(uint16_t tsMs);

void hal_wdt_start_2s(void);
void hal_wdt_stop(void);

uint32_t hal_millis(void);
uint16_t hal_slow_tick_10ms(void);
bool     hal_take_pid_tick(void);
bool     hal_take_btn_event(void);

void hal_configure_timer3_ts(uint16_t tsMs);
void hal_apply_outputs(uint16_t d1, uint16_t d2);
void hal_set_status_led(bool on);
void hal_beep_ms(uint16_t ms);

bool hal_eeprom_save(void);
bool hal_eeprom_load(void);

void hal_report_regs(void);

#endif /* NANO_P03_HAL_328PB_H */
