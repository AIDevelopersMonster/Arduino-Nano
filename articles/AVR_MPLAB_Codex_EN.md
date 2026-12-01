# Microchip MPLAB for VS Code, OpenAI Codex, and AVR GNU Toolchain 4.0.0

*Agentic embedded software development: environment configuration, build automation, and machine-code verification*

**A. A. Malachevsky**  
Independent researcher  
ORCID: [0009-0008-6009-3196](https://orcid.org/0009-0008-6009-3196)  
KONTAKTS engineering and education series · AVR-08  
Edition 1.0 · 1 December 2026

**DOI:** [10.5281/zenodo.24710114](https://doi.org/10.5281/zenodo.24710114)

**AVR-08 video laboratory:** [YouTube](https://youtu.be/GC1nk4ypmdc)

**Abstract.** This article examines the organization of software development for eight-bit AVR microcontrollers in Visual Studio Code using the official Microchip MPLAB extensions and the OpenAI Codex agent. It describes extension installation, manual registration of the standalone AVR GNU Toolchain 4.0.0 (GCC 15.1.0), automatic dependency provisioning, project creation, and build management through CMake and Ninja. In an experiment targeting the ATmega328P architecture, the agent was tasked with implementing Blink in C without Arduino Core. The resulting `.text` section was 176 bytes long, and its SHA-256 hash matched that of the earlier standalone AVR-07 build. The article discusses the capabilities and limitations of this verification method, the division of responsibilities between the engineer and the agent, and the conditions for subsequent hardware testing.

**Keywords:** AVR, MPLAB, Visual Studio Code, Codex, agentic development, GCC, CMake, Ninja, ATmega328P, ELF, SHA-256, reproducibility.

## 1. From a monolithic IDE to a tool-based development environment

An integrated development environment (IDE) brings together editing, project configuration, building, analysis, and interaction with the target device. However, compilation, linking, and programming are performed by separate tools. These tools can also be used independently of the IDE interface, as demonstrated in the previous AVR-07 work [1].

Microchip recommends MPLAB for VS Code for new development instead of Microchip Studio, whose latest archived version on the manufacturer's website is 7.0.2594, dated 20 June 2022 [2]. This is the manufacturer's recommendation, not a claim that existing installations of Studio have stopped working. MPLAB X IDE and Microchip Studio are also distinct products.

MPLAB for VS Code is a suite of extensions rather than a new compiler [3, 4]. In this architecture, Microchip's project and device management capabilities are combined with Microsoft's editor, an external GNU Toolchain, and the independent Codex agent. The novelty of this educational laboratory lies in the organization of the engineering process, not in the LED blinking algorithm.

## 2. Architecture of human, agent, and tool interaction

```text
ENGINEER: requirements, constraints, acceptance criteria
                           |
                     OpenAI Codex
                    edit + run + report
                           |
                  Source code and MPLAB project
                           |
          MPLAB Services + Device Family Pack
                           |
                     CMake / Ninja
                           |
                   AVR-GCC + Binutils
                           |
                    ELF / HEX / LSS
                           |
               Independent tool-based verification
                           |
             Engineer's decision to allow hardware testing
```

Figure 1. Logical workflow of the AVR-08 experiment. The arrows indicate the transfer of results between layers, not direct software API connections between all components.

| Layer | Responsibility |
|---|---|
| Engineer | Requirements, target platform selection, access restrictions, acceptance of results. |
| Codex | Inspection of files, implementation of the task, execution of permitted commands, explanation of results. |
| VS Code and MPLAB | Editing, configuration management, DFPs, build and debugging tools. |
| CMake and Ninja | Generation of build rules and execution of build dependencies. |
| AVR GNU Toolchain | Preprocessing, compilation, assembly, linking, and binary-code analysis. |
| Programmer and debugger | Transfer of firmware to the device and hardware investigation; a separate stage. |

Codex does not replace the compiler and does not need to implement its own build system. It can use tools that have already been configured through an available terminal [5]. The specialized MPLAB AI Coding Assistant is a different product: it was installed as part of the extension pack but was not used in AVR-08. The two AI assistants were not compared.

The approach is also applicable without AI: an engineer can perform the same operations manually. The agent extends the ways in which the project can be handled, but does not eliminate the need for verification.

## 3. Preparation and extension installation

The educational test environment was a Windows 10 x64 workstation running PowerShell 7.6.10, with AVR GNU Toolchain 4.0.0 already installed. The GCC path was not specifically added to the system PATH. Microchip Studio and Arduino IDE are retained; they do not have to be removed to use MPLAB.

First, take an inventory of the tools already installed:

```powershell
code --version
code --list-extensions --show-versions | Sort-Object
Get-Command code, codex, cmake, ninja, git, node, npm `
    -ErrorAction SilentlyContinue |
    Select-Object Name, Source
```

In the observed configuration, VS Code was version 1.119.0 (x64), the OpenAI extension `openai.chatgpt` was version 26.721.41059, C/C++ was version 1.33.4, and CMake Tools was version 1.23.52. Git, Node.js, npm, and Codex CLI were present. CMake and Ninja were not found by `Get-Command`, which only indicates that they were not discoverable through command lookup, not that they were necessarily absent from the disk.

The official extension pack is installed with a single command [4]:

```powershell
code --install-extension microchip.mplab-extension-pack
code --list-extensions --show-versions |
    Select-String 'microchip|mplab|openai|cmake|memory-inspector'
```

If Codex is not already installed, it can be installed separately from the Marketplace under the identifier `openai.chatgpt` [5]. Reinstallation was unnecessary in our experiment. Authentication and feature availability depend on the account, service terms, and administrator settings. Passwords, tokens, and API keys must not appear in screen recordings or project logs.

On Windows, create a separate working directory and open it in a new editor session:

```powershell
$lab = Join-Path $env:USERPROFILE 'Desktop\DUMP\AVR-08-MPLAB'
New-Item -ItemType Directory -Path $lab -Force | Out-Null
code --new-window $lab
```

After installation, activate the extensions (restart them if prompted by VS Code), open the command palette with `Ctrl+Shift+P`, and execute `MPLAB: Welcome`. To work with the agent, select the Codex panel rather than the adjacent Copilot or Microchip chat.

Availability for download does not imply that every component is openly licensed. The terms of the MPLAB extensions should be checked in their respective licenses, and the terms for Codex in the relevant service documentation. No separate compiler purchase was required in this experiment.

## 4. MPLAB components and automatic provisioning

Table 1 records the versions installed in the experiment of 1 December 2026. These are not requirements to use only these versions in future work.

| Extension | Version | Role |
|---|---:|---|
| MPLAB Extension Pack | 1.2.9 | Installation of the suite |
| MPLAB Services (Core) | 2.4.2 | Projects, devices, logs |
| MPLAB Platforms | 2.1.1 | Background platform services |
| MPLAB UI | 2.0.1 | Project interface |
| Toolchain Support | 1.11.3 | Compiler discovery and registration |
| CMake Runner | 1.11.0 | Build generation and execution |
| MPLAB Clangd | 2.1.0 | Language support |
| Code Configurator | 1.0.7 | Peripheral configuration |
| Debug Adapter | 2.2.0 | Hardware debugging |
| MPLAB X Importer | 2.2.0 | Import of MPLAB X projects |
| Data Visualizer | 0.1.5 | Data visualization |
| MPLAB Kconfig | 1.6.0 | Configuration parameters |
| Memory Inspector | 1.3.0 | Memory inspection during debugging |
| MPLAB AI Coding Assistant | 1.2.4 | Specialized AI assistant |

According to the log, after creation of the first project, MPLAB automatically provisioned build tools and background device communication infrastructure. The directory `$env:USERPROFILE\.mplab\app-finder\apps` contained `cmake`, `ninja`, `make`, `hexmate`, `mplab_backend`, `mplabcomm`, and `zulu-jre-21`. The experiment used CMake 4.5.1, Ninja 1.13.2, MPLAB Backend 0.4.1065, MPLAB COMM 3.53.00, and Zulu JRE 21.0.13.1. The presence of Make and Hexmate does not imply that they performed every build operation.

MPLAB background services use a separate process with a Java runtime; RCP and NetBeans messages are present in the log. Thus, the architecture of the new environment is more than an editor and a compiler. Some functions are implemented in specialized services that the extensions launch as needed [4].

The installed applications can be inspected with the following command:

```powershell
Get-ChildItem "$env:USERPROFILE\.mplab\app-finder\apps" `
    -Directory | Select-Object Name
```

Do not install additional copies of CMake and Ninja simply because they are absent from PATH; instead, check which instances the project uses. Initial provisioning may require network access and permission to install drivers. Offline building was not separately tested.

## 5. Registering the standalone AVR GNU Toolchain

The manufacturer publishes AVR 8-bit GNU Toolchain 4.0.0 with GCC 15.1.0, GNU Binutils 2.44, and AVR-LibC 2.2.1 [6]. The package previously installed in AVR-07 [1] is used here. Instructions for downloading and installing it independently are provided in that related article; the compiler does not need to be downloaded again.

In the command palette, select `MPLAB: List Toolchains`. At first launch, four toolchains were registered in the log: XC8 2.36, PIC-AS 2.36, ARM-GCC 6.3.1, and AVR-ASM2 2.2.8. The line `AppFinder found avr-gcc installs:` was followed by an empty list. This is a discovery result, not evidence that AVR-GCC was absent from the computer.

Check the compiler's location and version:

```powershell
$bin = Join-Path $env:USERPROFILE `
    'Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin'
& "$bin\avr-gcc.exe" --version
```

Next, choose `MPLAB: Add Toolchain`, select the manual directory selection method, and specify the installed toolchain. The log confirmed registration of the path to the `bin` directory; the exact directory level selected in the wizard was not separately recorded. When asked for the installation root, specify the distribution root as recommended by Microchip [7]. Verify the result with `MPLAB: List Toolchains`.

```text
Register new toolchain: 'microchip.toolchains:avr-gcc@15.1.0'
Toolchain avr-gcc@15.1.0 installed at location: ...\bin
5 toolchains are available
```

The log excerpt has been shortened: the personal path was replaced with an ellipsis. After manual registration, the number of available toolchains increased from four to five. This establishes that AVR-GCC 15.1.0 is available to this particular version of MPLAB, but does not in itself demonstrate that a project will build successfully. Warnings about duplicate provider registration did not prevent the compiler from appearing in the list.

MPLAB stores manually added paths in the `mplab-toolchains.customPaths` setting [7]. There is no need to overwrite compiler files in Microchip Studio, Arduino IDE, or other environments.

## 6. Creating an ATmega328P project and building the baseline

Run `MPLAB: Create New Project` in the command palette [8]. In the wizard, specify the name `AVR08-Blink`, the existing working directory `AVR-08-MPLAB`, the ATmega328P device, and the GCC toolchain. In this case, the wizard offered ASM2, GCC, and XC8. GCC 15.1.0 was selected. Do not include Arduino Core or generate additional peripheral configuration.

The system downloaded and installed ATmega_DFP 3.6.299. A Device Family Pack contains information and support files for a particular microcontroller family; it is used alongside the compiler and is not itself a compiler. The log confirmed `Toolchain AVR-GCC validated.`, `Toolchain provider resolved: avr-gcc v15.1.0.`, and `CMake Generate successful. (exit code 0)`. This confirms generation, but not yet production of an ELF file.

Directory structure after project creation:

```text
AVR-08-MPLAB/
  .vscode/AVR08-Blink.mplab.json
  main.c
  README.md
  cmake/
  _build/AVR08-Blink/default/
  out/AVR08-Blink/
```

The following values were verified in the original JSON file, which used format version 1.9:

| Field | Value |
|---|---|
| configuration / id | `default` / `conf1` |
| device | `ATmega328P` |
| packs | `Microchip`, `ATmega_DFP`, `3.6.299` |
| toolchain provider | `microchip.toolchains:avr-gcc@15.1.0` |
| imagePath | `./out/AVR08-Blink/default.elf` |

The `.mplab.json` configuration is managed by MPLAB; generated build files should not be edited in place of its standard configuration settings. At the time of the first build, the source file created by the wizard contained an empty infinite loop, `while(1) {}`. Building through `MPLAB CMake: Build` or `Ctrl+Shift+B` [8, 9] allows the infrastructure to be checked before AI intervention. Select the project's build task and the `default` configuration.

In the experiment, the `out` directory was empty after the clean command. After a normal build, it contained ELF, HEX, LSS, SREC, EEP, and `default.usersignatures` files. Verify the ELF independently of the IDE's message:

```powershell
$elf = '.\out\AVR08-Blink\default.elf'
Get-Content .\main.c
& "$bin\avr-size.exe" $elf
& "$bin\avr-objdump.exe" -d $elf
```

The template yielded `.text = 134`, `.data = 0`, and `.bss = 0` bytes. At address `0x80`, `main` consisted of a single two-byte instruction, `rjmp .-2`, a jump to itself. The remaining 132 bytes were occupied by the vector table, startup code, default interrupt handler, and termination code. This is the baseline before Codex begins work.

## 7. Assigning the task to the Codex agent

Instead of asking simply to "write Blink," establish a work contract specifying the target device, functionality, scope of modifications, and form of evidence. Open the local project in the Codex panel and check the permissions for the working directory. Running commands locally does not mean that the model operates entirely offline: use of the cloud service is governed by its terms. For confidential projects, data handling rules must also be checked [5, 10].

The following is an English rendering of the task used in AVR-08 (formatting normalized, content preserved).

> Work in the existing MPLAB project AVR08-Blink. Target microcontroller: ATmega328P, AVR-GCC 15.1.0, clock frequency 16 MHz. Implement continuous blinking of PB5 in `main.c`: on for 100 ms, off for 900 ms, direct control of DDRB and PORTB through `avr/io.h` and `util/delay.h`, without Arduino Core. Ensure that F_CPU is defined correctly. Use the existing MPLAB/CMake/Ninja infrastructure. Build the project, check the size of the ELF sections, and disassemble `main`. Do not install additional tools, modify the MPLAB configuration or other projects, or program the microcontroller. Report the build result, the actual compilation parameters, and a brief analysis of the machine code.

It is recommended to restrict write permission to the test working directory, limit network and administrative access, and avoid granting unrestricted permission to execute arbitrary shell commands. Changes to firmware, fuse bits, lock bits, and EEPROM require a separate decision by the engineer. The task text is not in itself a technical security boundary; access restrictions and manual approvals must support this contract.

A functional reference representation of the program follows (reconstructed from the agent's description of its result; the complete original Codex source file was not provided):

```c
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#include <avr/io.h>
#include <util/delay.h>

int main(void)
{
    DDRB |= _BV(PB5);
    while (1) {
        PORTB |= _BV(PB5);
        _delay_ms(100);
        PORTB &= ~_BV(PB5);
        _delay_ms(900);
    }
}
```

The `_BV(PB5)` macro defines a bit mask; `DDRB` determines the direction of the pin, and `PORTB` its output state. On the classic Arduino Nano, PB5 corresponds to D13. F_CPU tells the library the assumed clock frequency; it does not change fuse bits or set the physical oscillator frequency. The delays are blocking, which is acceptable for an educational example but may not be suitable for multitasking firmware.

## 8. Building through MPLAB/CMake/Ninja and the agent's results

According to the Codex report, the build was performed using the existing `_build/AVR08-Blink/default` directory, without independently creating a second build system. The following command was used:

```powershell
cmake --build _build/AVR08-Blink/default --verbose
```

This command assumes that CMake is accessible in the current environment. To reproduce it from a standard PowerShell session, use the previously generated `CMakeCache.txt` without changing PATH:

```powershell
$build = '_build/AVR08-Blink/default'
$cache = Join-Path $build 'CMakeCache.txt'
$line = Get-Content $cache |
    Where-Object { $_ -like 'CMAKE_COMMAND:INTERNAL=*' } |
    Select-Object -First 1
if (-not $line) { throw 'CMake command not found in cache' }
$cmake = ($line -split '=', 2)[1]
if (-not (Test-Path -LiteralPath $cmake -PathType Leaf)) {
    throw 'CMake executable not found'
}
& $cmake --build $build --verbose
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
```

This alternative is a reference procedure, not a separately tested execution. If the configuration is missing or invalid, regenerate it using the standard MPLAB tools. The CMake 4.5.1 and Ninja 1.13.2 versions and the exact compilation and linking parameters are taken from the agent's report. The complete raw verbose log is not included in the article's materials.

| Group | Recorded parameters |
|---|---|
| Target | `-mmcu=atmega328p` |
| Optimization | `-O1` |
| Debug information | `-g -gdwarf-2` |
| Diagnostics | `-Wall` |
| Type representation | `-funsigned-char -funsigned-bitfields -fpack-struct -fshort-enums` |
| Sections | `-ffunction-sections -fdata-sections` |
| DFP | `-I` and `-B` pointing to the device pack |
| Definitions | `-D__ATmega328P__ -Ddefault=default` |
| Linker | `-Wl,--gc-sections -Wl,-Map=mem.map -Wl,--defsym=__MPLAB_BUILD=1` |

The agent also reported that the preprocessor confirmed F_CPU=16000000UL and C23 as the default language mode. AVR-07 used explicit `-std=gnu11`, `-Os`, and `-DF_CPU=16000000UL` options. Therefore, the comparison concerns two practical configurations of one toolchain, not a controlled experiment isolating the effect of a single optimization flag.

According to `avr-size` after the agent completed the task, the `.text` section occupied 176 bytes, with zero-sized `.data` and `.bss` sections. The debug sections totaled 5,618 bytes according to the agent's report. These are ELF data stored on the computer, not additional Flash consumption. Static SRAM use is zero, but calling `main` uses the stack; zero total SRAM consumption is not claimed.

## 9. Machine code and limits of the timing calculation

Table 2 compares the baseline template, the standalone AVR-07 build, and the MPLAB Blink build. The AVR-08 figures after the Codex task come from the agent's report, while the `.text` section was additionally checked by the author (Section 10).

| Metric | AVR-08, template | AVR-07, Blink | AVR-08, Blink |
|---|---:|---:|---:|
| Vector table | 104 B | 104 B | 104 B |
| Startup code | 20 B | 20 B | 20 B |
| Default handler | 4 B | 4 B | 4 B |
| `main` | 2 B | 44 B | 44 B |
| Termination code | 4 B | 4 B | 4 B |
| `.text` | 134 B | 176 B | 176 B |
| `.data + .bss` | 0 B | 0 B | 0 B |

The ATmega328P has 32 KiB of Flash; 176 bytes account for approximately 0.54% of its total capacity. If a bootloader is present, less memory may be available to the application. The startup code sets the stack to address `0x08FF`, clears register r1 and SREG, and calls `main`. The default interrupt vector jumps to address 0, which is not equivalent to a hardware reset of the entire microcontroller.

The key Blink instructions in the disassembled `.text` section (addresses from AVR-07; correspondence with AVR-08 is supported by the matching SHA-256 of the section):

```asm
0080: sbi  0x04, 5  ; DDRB: PB5 as output
0082: sbi  0x05, 5  ; PORTB: PB5 = 1
; 24-bit delay counter, 1 600 000 cycles
0096: cbi  0x05, 5  ; PORTB: PB5 = 0
; 24-bit delay counter, 14 400 000 cycles
00aa: rjmp .-42     ; return to address 0x82
```

The listing is abbreviated and is not intended for assembly. In the original code, the delays are implemented as chains of `subi / sbci / sbci / brne` instructions with initial counter values of 319999 and 2879999. Three counter-load instructions, three subtraction instructions per iteration, a conditional branch, and the final `rjmp` and `nop` yield 5N + 5 cycles for N iterations. The resulting delays require 1,600,000 and 14,400,000 cycles. Instruction cycle counts are taken from the AVR documentation [11].

At an assumed clock frequency of exactly 16 MHz, one cycle takes 62.5 ns. Including the bit-switching instructions and the backward jump, the calculated intervals between signal edges are 100.000125 ms at the high level and 900.000250 ms at the low level (2 and 4 additional cycles, respectively).

**These are calculated values, not oscilloscope measurements.** Actual clock frequency, clock configuration, fuse bits, power supply, and electrical state of the pin were not verified in AVR-08.

## 10. Independent verification and acceptance criterion

The agent's report of a successful build is checked not by obtaining another AI-generated textual response, but through tool-based measurement. The ELF from the earlier standalone AVR-07 work is used as the reference. Comparing complete ELF files is inappropriate for this purpose: they may differ in symbols, debug information, and metadata even when their machine code is the same.

Extract the `.text` section from both ELF files using the same version of `avr-objcopy`. Execute the commands from the AVR-08 directory. The paths below correspond to the experimental configuration and may need to be replaced when reproducing it.

```powershell
$ref = Join-Path $env:USERPROFILE `
    'Desktop\DUMP\AVR-07-TOOLCHAIN\20261201-041733\atmega328p.elf'
$cur = '.\out\AVR08-Blink\default.elf'
$qa = Join-Path $env:TEMP ('AVR08-COMPARE-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $qa | Out-Null
& "$bin\avr-objcopy.exe" -O binary -j .text $ref "$qa\AVR07.bin"
if ($LASTEXITCODE -ne 0) { throw 'Reference extraction failed' }
& "$bin\avr-objcopy.exe" -O binary -j .text $cur "$qa\AVR08.bin"
if ($LASTEXITCODE -ne 0) { throw 'Candidate extraction failed' }
Get-FileHash "$qa\AVR07.bin", "$qa\AVR08.bin" -Algorithm SHA256
```

In the experiment of 1 December 2026, PowerShell returned identical hashes for both binary files:

```text
AVR07.bin  0639778B0A14058482DDAEAF0E17DBF87AFBCFC323851092D9F5DA3C3F535B5C
AVR08.bin  0639778B0A14058482DDAEAF0E17DBF87AFBCFC323851092D9F5DA3C3F535B5C
```

Together with the matching size of 176 bytes, this result provides cryptographic evidence that the contents of `.text` coincide for this particular example. For small binary files, an additional direct byte-for-byte comparison can be performed. This stronger check is provided in the accompanying script; the original experiment used SHA-256, not direct comparison.

The match is limited to the specified section and does not imply that the entire ELF files, layout of all sections, EEPROM contents, fuse bits, or any complete microcontroller memory image are identical. It does not establish the correctness of the compiler or algorithm, or universal equivalence of the `-O1` and `-Os` optimization levels. The common GCC 15.1.0 is a deliberately retained element of both toolchains; verification is independent of the agent's self-report, but does not use two independent compilers.

## 11. Results, limitations, and further development of the method

| Criterion | AVR-08 result |
|---|---|
| MPLAB installation and service initialization | Confirmed by the log: 12 services, 0 failures |
| Manual registration of AVR-GCC 15.1.0 | Confirmed |
| ATmega328P project and DFP 3.6.299 | Confirmed by the configuration |
| Build of the original template | 134 bytes of `.text` |
| Codex task implementation | Report of editing, successful build, and analysis |
| Independent comparison with AVR-07 | Matching SHA-256 of the `.text` sections |
| Programming, readback, and debugging on the board | Not performed |
| Other microcontrollers and programs | Not tested in this work |

**Status: AVR-08 — SOFTWARE PASS** with respect to the criteria of this specific software laboratory. During backend startup, a warning involving `java.lang.StringIndexOutOfBoundsException` was recorded during preliminary tool discovery (MPLABCommProvider). The RCP connection was established and the build later succeeded. The cause of the warning and hardware functionality were not investigated. USBasp support in MPLAB's standard Debug Adapter was not confirmed; external AVRDUDE may be considered as a separate programming path after board verification and backup.

The central conclusion is that an engineer can choose the components of the environment and retain control over the toolchain version while delegating a limited portion of the work to an agent. Acceptance is based on verifiable artifacts, not on trust in the agent's wording. It is useful to retain the compiler and DFP versions, source code, agent prompt, build parameters, ELF, MAP, listing, and hashes. Before reusing the project, verify the actual versions and target settings; the automatically generated directories can be restored using MPLAB tools.

The next stage, AVR-09, is hardware programming and confirmation of behavior on a real ATmega328P. Until then, software equivalence should not be presented as confirmed device operation. Comparisons involving other compilers, peripheral configurations, and AI assistants require separate experiments.

## 12. Practical supplement and references

**The archive `AVR08_MPLAB_Codex_Supplement_EN.zip`** includes the reconstructed C example, the English version of the Codex task, a guide, and the PowerShell script `Compare-Text.ps1`. It extracts `.text` from two specified ELF files and checks their sizes, SHA-256 hashes, and direct byte equality. The archive does not include manufacturer installers, original ELF files, or automatically generated MPLAB files. The project is created using the standard wizard. The script was prepared on the basis of the manual commands actually executed, but a separate automated run on Windows has not been confirmed within this article. The English archive differs from the original `AVR08_MPLAB_Codex_Supplement.zip` only in its translated documentation.

**References** (documentation pages checked for the original edition on 1 December 2026; version numbers from the local experiment have not been replaced by numbers from current extension listings).

1. Malachevsky, A. A. AVR 8-bit GNU Toolchain 4.0.0. KONTAKTS engineering and education series, AVR-07. [DOI: 10.5281/zenodo.24703519](https://doi.org/10.5281/zenodo.24703519).
2. Microchip. [Microchip Studio for AVR and SAM Devices](https://www.microchip.com/en-us/tools-resources/develop/microchip-studio). Environment selection recommendation and Studio archive.
3. Microchip. [MPLAB for VS Code](https://www.microchip.com/en-us/tools-resources/develop/mplab-tools-vs-code). Purpose of the suite.
4. Microchip. [MPLAB Extension Pack](https://marketplace.visualstudio.com/items?itemName=Microchip.mplab-extension-pack). Extension components and their roles.
5. OpenAI. [Codex IDE extension](https://developers.openai.com/codex/ide/); [Marketplace extension listing](https://marketplace.visualstudio.com/items?itemName=openai.chatgpt).
6. Microchip. [GCC Compilers for AVR and Arm-Based MCUs and MPUs](https://www.microchip.com/en-us/tools-resources/develop/microchip-studio/gcc-compilers). Distribution and components of Toolchain 4.0.0.
7. Microchip. [Toolchain Support for MPLAB](https://marketplace.visualstudio.com/items?itemName=microchip.toolchains). Compiler discovery and manual addition.
8. Microchip Developer Help. [Workflow for MPLAB Extensions for VS Code](https://developerhelp.microchip.com/xwiki/bin/view/software-tools/ides/extensions/workflow/).
9. Microchip. [CMake Runner for MPLAB](https://marketplace.visualstudio.com/items?itemName=Microchip.runcmake). Build commands.
10. OpenAI. [Agent approvals and security](https://developers.openai.com/codex/agent-approvals-security/). Permissions and isolation when working with the agent.
11. Microchip. [AVR Instruction Set Manual: instruction summary](https://onlinedocs.microchip.com/oxy/GUID-0B644D8F-67E7-49E6-82C9-1B2B9ABE6A0D-en-US-23/GUID-BA59618D-4850-490B-B176-0BCC3D9438A1.html). Instruction and cycle-count table.
12. KONTAKTS. [Arduino Nano — practical course](https://github.com/AIDevelopersMonster/Arduino-Nano). Related guides; [ISP — In-System Programming](https://doi.org/10.5281/zenodo.24698554).

**Experimental materials:** MPLAB installation and registration logs, the project configuration, `avr-size` and `avr-objdump` output for the template, the Codex report on the Blink build, and the PowerShell SHA-256 results supplied during AVR-08. The data were not obtained by rerunning the experiment on the author's computer during preparation of the PDF.
