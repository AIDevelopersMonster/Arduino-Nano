#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef P03_HOST_TEST
#include "host_avr.hpp"
#else
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <avr/pgmspace.h>
#include <avr/eeprom.h>
#include <util/delay.h>
#ifndef __AVR_ATmega328PB__
#error "Select ATmega328PB, not ATmega328P"
#endif
#if F_CPU != 16000000UL
#error "NANO-P03-AS requires F_CPU=16000000UL"
#endif
#endif
