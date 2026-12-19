# Third-Party Notices

PerfMonitor is licensed under the MIT License (see LICENSE). It references the following
third-party projects and formulas. No source code from these projects is copied into this
repository; only register maps / conversion formulas are re-implemented.

## Linux k10temp (drivers/hwmon/k10temp.c)
- License: GPL-2.0
- Used for: AMD CPU temperature register map and decode (SMN 0x00059800, range adjustment −49 °C,
  per-CCD temperature offsets).
- Source: https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/drivers/hwmon/k10temp.c

## LibreHardwareMonitor (Amd17Cpu.cs)
- License: MPL-2.0
- Used for: AMD SVI2 TFN voltage formula (V = 1.550 − 0.00625 × code, SMN 0x0005A008 / 0x0005A010).
- Source: https://github.com/LibreHardwareMonitor/LibreHardwareMonitor

## inpoutx64 (InpOut32, Highresolution Enterprises)
- Kernel driver + user DLL shipped unmodified with the installer for port / physical memory access.
- Source: http://www.highrez.co.uk/downloads/inpout32/default.htm
- Files: inpoutx64.sys, inpoutx64.dll (x64, v1.2)

## AMD uProf
- Proprietary AMD tool, NOT bundled. Required separately for PMU metrics.
- This project is not affiliated with AMD.

## AMD processor specifications
- Model → max boost clock table in src/amd_models.h generated from
  https://www.amd.com/zh-cn/products/specifications/processors.html
