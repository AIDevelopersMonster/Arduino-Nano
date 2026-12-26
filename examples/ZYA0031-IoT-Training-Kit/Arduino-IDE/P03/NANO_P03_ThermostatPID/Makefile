# Universal Makefile for NANO_P03_ThermostatPID (arduino-cli + avrdude)
ARDUINO_CLI ?= arduino-cli
AVRDUDE     ?= avrdude
PORT        ?= COM4
BAUD        ?= 115200
BUILD_DIR   ?= build
SKETCH      := NANO_P03_ThermostatPID
FQBN        := MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=$(BAUD)
HEX_FILE    := $(BUILD_DIR)/$(SKETCH).ino.hex

.PHONY: compile hex upload monitor flash-hex probe-urclock probe-usbasp clean

compile:
	$(ARDUINO_CLI) compile --fqbn "$(FQBN)" .

hex:
	$(ARDUINO_CLI) compile --fqbn "$(FQBN)" --output-dir "$(BUILD_DIR)" .

upload:
	$(ARDUINO_CLI) compile -u -p "$(PORT)" --fqbn "$(FQBN)" .

monitor:
	$(ARDUINO_CLI) monitor -p "$(PORT)" -c baudrate=$(BAUD)

flash-hex: $(HEX_FILE)
	$(AVRDUDE) -c urclock -p m328pb -P "$(PORT)" -b $(BAUD) -D -xnometadata -U "flash:w:$(HEX_FILE):i"

probe-urclock:
	$(AVRDUDE) -c urclock -p m328pb -P "$(PORT)" -b $(BAUD) -n -v

probe-usbasp:
	$(AVRDUDE) -c usbasp-clone -p m328pb -P usb -n -v

clean:
	rm -rf "$(BUILD_DIR)" .pio
