"""Host C++17 regression; no Arduino Core or MCU/toolchain required."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/("test.exe" if os.name=="nt" else "test")
    subprocess.run([os.environ.get("CXX","g++"),"-std=c++17","-DP03_HOST_TEST","-DF_CPU=16000000UL","-Itests","-Wall","-Wextra","-Wpedantic","-O2","tests/test_firmware.cpp","firmware/uart0.cpp","firmware/twi0.cpp","-o",str(exe)],cwd=root,check=True)
    subprocess.run([str(exe)],cwd=root,check=True)
    twi=Path(d)/("twi.exe" if os.name=="nt" else "twi")
    subprocess.run([os.environ.get("CXX","g++"),"-std=c++17","-DP03_HOST_TEST","-DP03_TWI_REGISTER_TEST","-DF_CPU=16000000UL","-Itests","-Wall","-Wextra","-Wpedantic","-O2","tests/test_twi_registers.cpp","firmware/twi0.cpp","-o",str(twi)],cwd=root,check=True)
    subprocess.run([str(twi)],cwd=root,check=True)
