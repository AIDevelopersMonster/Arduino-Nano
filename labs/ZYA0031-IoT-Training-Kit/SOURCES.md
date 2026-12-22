# Источники и связь с оригинальным IoT Training Kit

## Производитель / поставщик материалов

- [TSCINBUNY — официальная карточка ZYA0031](https://www.tscinbuny.net/learning-kit/development-board-electronics-kits-for-arduino.html). На странице указаны модель, учебные проекты, компоненты и раздел Tutorial Materials. Это источник идентификации коммерческого комплекта; конкретную ревизию PCB проверяем на своём экземпляре.
- [Didácticas Electrónicas — карточка учебного стенда](https://www.didacticaselectronicas.com/shop/pcb-iot-starterkit-full-placa-iot-de-programacion-para-arduino-43647) (поставщик, не производитель). Публикует оригинальное руководство **IOT Training KitV1.1_English.pdf** и архив **Info-IoT Training.zip**.
- [IOT Training Kit V1.1 — оригинальное англоязычное руководство (PDF)](https://www.didacticaselectronicas.com/web/content/635440?download=true).
- [Microchip — ATmega328PB, техническое описание](https://www.microchip.com/en-us/product/ATmega328PB) · [Datasheet DS40001906C (PDF)](https://www.microchip.com/content/dam/mchp/documents/MCU08/ProductDocuments/DataSheets/40001906C.pdf) · [MiniCore](https://github.com/MCUdude/MiniCore).

Проверено 22.12.2026: доступно индексированное оглавление PDF (28 занятий) и отдельные страницы, в том числе по энкодеру и часам DS1307. Прямое получение полного PDF в этой сессии не удалось, архив примеров не проверен. Не утверждаем, что электрические схемы и все листинги оригинала уже проверены. Схемы исходного курса относятся к его контроллеру и не заменяют прозвонку нашего ATmega328PB-стенда.

## Найденная принципиальная схема и архив документации (22.12.2026)

- [Принципиальная схема ZYA0031, PDF](https://github.com/roboter/Hardware/blob/main/SHIELDS/ZYA0031/English/datasheet/Schematic%20diagram.pdf) — извлечён и изучен двухстраничный PDF; на первой странице есть узел питания и разъёмы Nano. Обозначения ряда компонентов совпадают с фото, номиналы электролитов различаются. Схема не заменяет проверку конкретной платы.
- [Зеркало оригинального руководства V1.1](https://github.com/roboter/Hardware/blob/main/SHIELDS/ZYA0031/English/Part%201%20Module%20Learning/IOT%20Training%20KitV1.1_English.pdf) — сторонний репозиторий roboter/Hardware; наличие файла проверено, полный текст в этой проверке не анализировался.
- [Каталог документации ZYA0031](https://github.com/roboter/Hardware/tree/main/SHIELDS/ZYA0031/English/datasheet).
- [Архив ZYA0031 на сайте zhiyi.ltd](http://www.zhiyi.ltd/xiazai/ZYA0031.zip) — ссылка из материалов поставщика; содержимое архива пока не проверено.
- [Проверка питания нашего стенда P00](README.md#p00--питание-стенда-и-первичная-проверка-22122026).

## Обзор исходной программы и соответствие нашему курсу

Ниже — тематическая группировка, а не воспроизведение текста или кода производителя.

| Уроки оригинала | Содержание | Наши работы и задача |
|---|---|---|
| 1 | Начальная настройка Arduino | P00 — паспорт и приёмка стенда |
| 2–7 | Дискретные выходы, кнопочное управление, звучание и последовательности светодиодов | P01–P04, P06 — физический сигнал, тактирование, неблокирующее управление, IRQ, генератор звука |
| 8–9 | Адресные RGB-светодиоды | P07 — физический битовый протокол и влияние прерываний; не смешивать WS2812 с обычным PWM |
| 10 | Часы и символьный дисплей | P10 — RTC/TWI и интерфейс LCD |
| 11–14 | Аналоговые и цифровые датчики, дальномер, освещённость | P05, P08, P09 — измерение импульсов и аналоговых сигналов |
| 15 | Вращающийся энкодер и управление RGB | P04 — события и дребезг, P07 — связь с индикацией |
| 16–19 | Радиомодуль, ИК и Bluetooth | P08, P11 — измерение временных интервалов и интерфейсы передачи |
| 20–28 | ESP8266, сетевое управление выходами, датчиками и индикацией | Вне основной AVR-программы; возможный отдельный IoT-проект после P12 |

Оглавление: [1–6](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=2) · [7–11](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=3) · [12–18](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=4) · [19–23](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=5) · [24–28](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=6).

Примеры изученных фрагментов: [урок 10, подключение LCD/RTC и программирование часов](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=45); [урок 15, подключение энкодера и RGB](https://www.didacticaselectronicas.com/web/content/635440?download=true#page=62). Номера PDF-страниц отличаются от печатных. Назначение контактов берём из новой проверенной карты стенда, а не переносим автоматически из этих примеров.

Оригинальное пособие остаётся самостоятельным ресурсом производителя. Наша программа, исходники и экспериментальные методики создаются самостоятельно, с явными ссылками на исходную платформу.
