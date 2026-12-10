# Приложение C — анализ измерений, CSV и воспроизводимость

KONTAKTS · Инженерный практикум · RU v1.0 · 09.12.2026

PDF (19 стр.), учебный Python-анализатор и машиночитаемый протокол R7 опубликованы и проверены 10.12.2026. Все три Git blob совпадают с локальными оригиналами и таблицей ниже.

| Файл | Байт | SHA256 | Git blob |
|---|---:|---|---|
| [NANO-03_Appendix_C_Measurements_CSV_Reproducibility_RU.pdf](NANO-03_Appendix_C_Measurements_CSV_Reproducibility_RU.pdf) | 157714 | `7896beafb0a59f1961473d46693d5b443f97f0d0c50da2a31cd0c8ddd9a8ead5` | `dbae02df085fe9ce2611591db3fc3038e6a2e9b4` |
| [NANO-03_Appendix_C_CSV_Analysis.py](NANO-03_Appendix_C_CSV_Analysis.py) | 11197 | `d2d63d508009aca10d04a70568f785a5384b7314b9a69c80270e191b5167c222` | `ba1da5eb37f0e9aec41323cf2d779003b940c91f` |
| [NANO-03_Appendix_C_R7_Recheck.json](NANO-03_Appendix_C_R7_Recheck.json) | 13324 | `fa5f93fb9299659e095c90ecf153ce3d12a0de19ba9cc213aba44b007dbe3470` | `2b8adb2d8a92035a5abc14582253bac0e8228b3b` |

Анализатор работает offline на Python 3.10+ без сторонних библиотек; по умолчанию self-test. 16/16 синтетических проверок. Три оригинальных ZIP R7 повторно проверены: CRC 3 ZIP и 5 SAL, 11/11 манифестов, seq 352/352, 92/92 сохранённых сравнений, 8 статических окон, четыре периодические/динамические записи. Новых физических запусков нет; первичные CSV других опытов не перепроверены. Не считать расчёт из CSV аттестацией происхождения, полной регрессией firmware или метрологической поверкой.

[Реестр книги](../BOOK-PLAN.md) · [Приложение B](../Appendix-B-Automation/NANO-03_Appendix_B_PowerShell_Python_Automation_RU.pdf) · [Протокол R7](../R7-OCM/RESULTS.md).

Русская книга уже собрана и опубликована по сообщению автора; исходные файлы C теперь доступны отдельно. R4 и аппаратные ограничения сохраняются.
