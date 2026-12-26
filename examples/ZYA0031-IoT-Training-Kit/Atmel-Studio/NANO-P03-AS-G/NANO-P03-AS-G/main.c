/*
 * NANO-P03-AS-G v0.1 — Bare-Metal универсальный терморегулятор и PID-регулятор (ATmega328PB)
 * Среда: Atmel Studio 7 / Microchip Studio 7 (AVR-GCC, C99, без Arduino Core)
 */
#include "config.h"
#include "hal_328pb.h"
#include "uart0.h"
#include "twi0_rtc.h"
#include "adc_sensors.h"
#include "controller.h"
#include "protocol.h"
#include <avr/interrupt.h>
#include <avr/wdt.h>

int main(void) {
    hal_init_early();

    config_load_defaults();
    (void)hal_eeprom_load();
    g_activeSp = g_cfg.spC;
    ctrl_reset_plant();

    uart0_init_115200();
    twi0_init_100khz();
    hal_init_timers_and_extint(g_cfg.tsMs);

    sei();

    g_runStartMs = hal_millis();
    adc_read_internal_diag();
    rtc_read();

    if (g_cfg.wdtFsEn) {
        hal_wdt_start_2s();
    }

    uart0_println_P(PSTR("THERM/1"));
    proto_report_state();
    hal_report_regs();

    uint32_t lastStreamMs = 0UL;

    for (;;) {
        wdt_reset();
        proto_poll_uart();

        while (hal_take_btn_event()) {
            ctrl_handle_button();
            proto_report_state();
        }

        uint32_t now = hal_millis();

        if (hal_take_pid_tick()) {
            ctrl_step(now);
        } else if (g_cfg.outType == OUT_SLOW) {
            ctrl_drive_outputs(now);
        }

        ctrl_update_status_led(now);

        if (g_streamMs > 0U && ((uint32_t)(now - lastStreamMs) >= (uint32_t)g_streamMs)) {
            lastStreamMs = now;
            proto_report_state();
        }
    }
}
