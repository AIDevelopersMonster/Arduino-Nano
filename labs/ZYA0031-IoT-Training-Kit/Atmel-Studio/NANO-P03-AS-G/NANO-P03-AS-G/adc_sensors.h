#ifndef NANO_P03_ADC_SENSORS_H
#define NANO_P03_ADC_SENSORS_H

#include "config.h"

extern uint16_t g_adcRaw;
extern uint16_t g_vccMv;
extern uint16_t g_adc8Raw;
extern float    g_mcuTempC;

void adc_reset_ema(void);
void adc_read_internal_diag(void);
bool adc_read_ntc_temp(uint8_t simFault, float *outTempC, FaultCode *outFault);

#endif /* NANO_P03_ADC_SENSORS_H */
