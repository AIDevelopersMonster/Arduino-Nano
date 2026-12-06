# NANO-03 — схемы стенда

![Подключение пяти таймеров](wiring.svg)

Расчётная схема, не результат измерений. Частота дискретизации 2 MS/s — начальная. Проверить допустимые входные уровни анализатора, общую землю и единый источник питания. USBasp отсоединить после программирования. USART0 отключить; PD0 оставить входом, OC4B не включать. См. [аппаратные материалы платы](../../../hardware/Nano-ATmega328PB-CH340C/img/README.md).

[Microchip: Alternate Functions of Port D](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-AAE11A90-6C34-42F8-AF0D-6A31D824D398.html).
