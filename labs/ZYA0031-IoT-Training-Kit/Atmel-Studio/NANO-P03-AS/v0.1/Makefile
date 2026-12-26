MCU := atmega328pb
F_CPU := 16000000UL
AVR_CC ?= avr-gcc
AVR_CXX ?= avr-g++
AVR_OBJCOPY ?= avr-objcopy
AVR_SIZE ?= avr-size
DEVICE_FLAGS ?=
TARGET := -mmcu=$(MCU) -DF_CPU=$(F_CPU) $(DEVICE_FLAGS)
CXXFLAGS := $(TARGET) -Os -g -flto -ffunction-sections -fdata-sections -std=gnu++11 -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -Wextra
OBJS := build/main.o build/uart0.o build/twi0.o build/reset.o
ELF := build/NANO-P03-AS.elf
HEX := build/NANO-P03-AS.hex
.PHONY: all host clean
all: $(HEX)
build:
	mkdir -p build
build/%.o: firmware/%.cpp firmware/platform.hpp firmware/uart0.hpp firmware/twi0.hpp | build
	$(AVR_CXX) $(CXXFLAGS) -c $< -o $@
build/reset.o: firmware/reset.S | build
	$(AVR_CC) $(TARGET) -x assembler-with-cpp -c $< -o $@
$(ELF): $(OBJS)
	$(AVR_CC) $(TARGET) -Os -flto -Wl,--gc-sections,-Map=build/NANO-P03-AS.map $(OBJS) -lm -o $@
	$(AVR_SIZE) -A $@
$(HEX): $(ELF)
	$(AVR_OBJCOPY) -O ihex -R .eeprom -R .fuse -R .lock -R .signature -R .usersignatures $< $@
	python3 tools/check_hex.py $@
host: | build
	python3 tests/run_host_tests.py
clean:
	rm -rf build
