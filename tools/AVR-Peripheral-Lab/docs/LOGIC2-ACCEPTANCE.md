# Logic 2 Automation — host-only acceptance

07.12.2026 · Monitor firmware 0.1.1 remains unchanged. Prior manual CTC visual pass on five timers is not numerical API acceptance.

## Environment

Use the previously verified Saleae Automation virtual environment (Windows: Tools/Saleae-Automation/.venv/Scripts/python.exe under user profile). Logic 2 API listens locally on 10430; enable Automation Server in Logic 2 settings. No concurrent manual recording or MCP capture. Saleae MCP 10530 is independent and not needed here.

Start-Logic2-Lab.ps1 downloads only host files from a specified immutable Git revision into a new local directory. Does not compile, upload or alter the loader/fuses. If pyserial is missing in the Saleae environment, optional -InstallMissingPyserial installs only pyserial into the new project's .deps, not the existing venv. No Saleae reinstall. Check exact Python/package versions, core tests, gRPC and exactly one physical device before opening COM. No simulated-device fallback.

## First acceptance

1. Stop old Lab Service with Ctrl+C, leave Logic 2 open and idle, retain current eight-channel wiring and common ground.
2. Run host-only launcher with revision and COM port (historically COM4). Expect LOGIC2_API_PREFLIGHT_PASS and monitor INFO/VERSION 0.1.1.
3. In GUI Timer0, 1000 Hz, press «Выполнить и измерить» (not «Применить»). Capture all 8 digital channels at 2 MS/s for 4 s; firmware marker CH7/D7 defines the steady-state measurement window.
4. Save capture.sal, digital.csv, report.json in a unique runs directory. Capture closes after export to avoid leaking Logic 2 tabs; open saved SAL in Logic 2 to inspect. Report includes computed frequency, period, duty, number of complete periods, marker edges, command/response log, post-window register readback (sequential), and hashes of raw artifacts. If command or capture fails, preserve available evidence, do not automatically repeat writes.
5. For the requested CTC waveform, numerical criterion: frequency error relative to calculated frequency <= 1%, duty within 2 percentage points of 50%, complete marker and at least two full periods. Report ctc_criterion PASS is narrow, not a full timer HARDWARE PASS.
6. Only after first successful automated run, repeat Timer1, Timer2, Timer3, Timer4. Corrected host preset sets PORTD2 for Timer3/4. Use physical CH0/2/4/6/6. Do not change wiring or firmware. For shared CH6, register readback helps document which timer was configured, but does not independently prove pin routing.

Documentation: [Saleae Manager](https://docs.saleae.com/automation/api/automation/Manager), [Capture](https://docs.saleae.com/automation/api/automation/Capture), [Getting Started](https://docs.saleae.com/automation/guides/getting-started).

Status update 08.12.2026: **API_ACCEPTANCE_PASS for five separate CTC 1000 Hz configurations** on host revision 5237c9c and Monitor 0.1.1. Four host tests passed; all five captures have numerical verification and raw artifact hashes. [Acceptance record](../../../labs/NANO-03-Timers/AVR-PERIPHERAL-LAB-STATUS.md). This is not full timer feature coverage. [Pinned release baseline](../releases/0.1.1/README.md) and [roadmap](../ROADMAP.md).
