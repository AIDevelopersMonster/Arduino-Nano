# Standalone bare-metal Makefile for NANO-P03-AS-G (ATmega328PB, 16 MHz, AVR-GCC)
MCU      := atmega328pb
F_CPU    := 16000000UL
TARGET   := NANO-P03-AS-G
PORT     ?= COM4
BAUD     ?= 115200
BUILD    := build

CC       ?= avr-gcc
OBJCOPY  ?= avr-objcopy
SIZE     ?= avr-size
AVRDUDE  ?= avrdude

# Optional Microchip Studio / Arduino ATmega_DFP pack dir (e.g. DFP_FLAGS=-B ".../gcc/dev/atmega328pb" -I ".../include")
DFP_FLAGS ?=

SRCS := main.c hal_328pb.c uart0.c twi0_rtc.c adc_sensors.c controller.c protocol.c
OBJS := $(SRCS:%.c=$(BUILD)/%.o)

CFLAGS  := -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Os -std=gnu99 -Wall -Wextra \
           -ffunction-sections -fdata-sections -fpack-struct -fshort-enums -flto $(DFP_FLAGS)
LDFLAGS := -mmcu=$(MCU) -Os -flto -Wl,--gc-sections $(DFP_FLAGS) -lm

.PHONY: all size flash flash-usbasp clean

all: $(BUILD)/$(TARGET).hex size

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: %.c config.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

size: $(BUILD)/$(TARGET).elf
	$(SIZE) --format=avr --mcu=$(MCU) $< || $(SIZE) $<

flash: $(BUILD)/$(TARGET).hex
	$(AVRDUDE) -c urclock -p m328pb -P "$(PORT)" -b $(BAUD) -D -xnometadata -U "flash:w:$<:i"

flash-usbasp: $(BUILD)/$(TARGET).hex
	$(AVRDUDE) -c usbasp-clone -p m328pb -P usb -U "flash:w:$<:i"

clean:
	rm -rf $(BUILD) Release Debug
