#ifndef NANO_P03_CONTROLLER_H
#define NANO_P03_CONTROLLER_H

#include "config.h"

extern bool      g_runEn;
extern uint32_t  g_runStartMs;
extern FaultCode g_fault;
extern uint8_t   g_simFault;

extern float     g_tempC;
extern float     g_simTempC;
extern float     g_activeSp;
extern float     g_plantT1;
extern float     g_plantT2;

extern float     g_pidP;
extern float     g_pidI;
extern float     g_pidD;
extern bool      g_pidInit;

extern float     g_cmdOut1;
extern float     g_cmdOut2;
extern float     g_manOut1;
extern float     g_manOut2;
extern ChannelGuard g_ch1;
extern ChannelGuard g_ch2;

extern bool      g_atActive;
extern bool      g_atHasResult;
extern float     g_atZnKp, g_atZnKi, g_atZnKd;
extern float     g_atTlKp, g_atTlKi, g_atTlKd;

extern bool      g_soakInBand;
extern uint32_t  g_soakRemainMs;
extern uint8_t   g_rampIdx;
extern bool      g_rampHolding;
extern bool      g_rampDone;

extern uint32_t  g_loopSteps;
extern uint32_t  g_btnCount;

void ctrl_reset_plant(void);
void ctrl_drive_outputs(uint32_t nowMs);
void ctrl_update_status_led(uint32_t nowMs);
void ctrl_start_autotune(float ampPct, float hystC);
void ctrl_step(uint32_t nowMs);
void ctrl_ack_fault(void);
void ctrl_handle_button(void);

const char *ctrl_fault_name_P(FaultCode f);

#endif /* NANO_P03_CONTROLLER_H */
