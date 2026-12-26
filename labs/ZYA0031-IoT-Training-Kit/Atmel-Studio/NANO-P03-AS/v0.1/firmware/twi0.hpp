#pragma once
#include "platform.hpp"
void twi0Init();
bool twi0Write(uint8_t addr,const uint8_t *data,uint8_t len);
bool twi0ReadRegisters(uint8_t addr,uint8_t reg,uint8_t *data,uint8_t len);
