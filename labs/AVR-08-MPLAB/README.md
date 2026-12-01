# AVR-08 — Microchip MPLAB for VS Code + OpenAI Codex

KONTAKTS engineering and education series · A. A. Malachevsky · Edition 1.0 · 2026-12-01

- [Статья (RU)](../../articles/AVR_MPLAB_Codex_RU.md) · [Article (EN)](../../articles/AVR_MPLAB_Codex_EN.md)
- [DOI: 10.5281/zenodo.24710114](https://doi.org/10.5281/zenodo.24710114) · [Видеолаборатория / Video](https://youtu.be/GC1nk4ypmdc)
- [AVR-07 — standalone toolchain](https://doi.org/10.5281/zenodo.24703519)

## Практическое приложение / Practical supplement

| File | Purpose |
|---|---|
| [main.c](main.c) | Functional reference Blink example reconstructed from the Codex report, not a byte-exact copy of the original source |
| [Codex-Prompt_RU.md](Codex-Prompt_RU.md) | Normalized experimental task in Russian |
| [Codex-Prompt_EN.md](Codex-Prompt_EN.md) | English translation of the task |
| [Compare-Text.ps1](Compare-Text.ps1) | Extract and compare `.text` sections from two existing ELF files |

## Reproduction

1. Install AVR GNU Toolchain 4.0.0, register GCC 15.1.0 with MPLAB: Add Toolchain, and create a fresh AVR08-Blink project for ATmega328P using the GCC toolchain. See the article for the detailed procedure.
2. Build the empty template; the observed `.text` size was 134 bytes. Give Codex the task above or use the functional reference source, then build with MPLAB CMake: Build. Verify the actual toolchain, flags and target.
3. Retain the AVR-07 and AVR-08 ELF files. Set the following paths to the actual existing files and toolchain bin directory, then run in PowerShell 7 from this folder:

```powershell
$bin = 'C:\path\to\avr-toolchain\bin'
$ref = 'C:\path\to\AVR07\atmega328p.elf'
$cur = 'C:\path\to\AVR08\default.elf'
.\Compare-Text.ps1 -ToolchainBin $bin -ReferenceElf $ref -CandidateElf $cur -ExpectedLength 176 -ExpectedSHA256 '0639778B0A14058482DDAEAF0E17DBF87AFBCFC323851092D9F5DA3C3F535B5C'
```

## Results and limitations / Результаты и ограничения

ATmega328P; AVR-GCC 15.1.0; CMake 4.5.1; Ninja 1.13.2; ATmega_DFP 3.6.299. The original software experiment confirmed identical SHA-256 hashes of 176-byte `.text` sections. The new comparison script adds direct byte comparison and has not been separately tested under Windows. No original ELF files or full generated MPLAB project are included. No hardware programming or debugging is claimed. This is not a full Flash-image verification. The MPLAB hardware discovery warning remains uninvestigated.

Программная часть подтверждена (SOFTWARE PASS); аппаратная часть не испытана. Данный раздел содержит исходники приложения в читаемом виде, а не установщики или бинарный дистрибутив производителя.
