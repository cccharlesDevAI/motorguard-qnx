# MotorGuard-QNX Architecture (Day 2 Core)

## Pipeline

```
[Virtual 3-Phase Induction Motor Simulator] (src/motor_sim.c)
        │  1000 Hz, 1024-sample window (Ia, Ib, Ic, Vibration, RPM, Temp)
        ▼
[MCSA + Vibration Fault Detector] (src/mcsa_detector.c + vendor/kissfft)
        │  Hann window + 1024-pt Real FFT (zero malloc in loop)
        │  Sidebands (1 ± 2s)*f0, RMS Current, Thermal & Stall thresholds
        ▼
[Machine Health Monitor] (src/machine_monitor.c)
        │  Global state (HEALTHY / WARNING / CRITICAL / EMERGENCY_STOP)
        │  Health score (0..100), Active Alerts bitmask, 64-entry Ring-Buffer Event Log
        ▼
[Modbus Telemetry Layer] (src/modbus_telemetry.c + vendor/nanomodbus)
           Holding Registers 0..7 exposed via C99 malloc-free Modbus RTU/TCP
```

## QNX 8.0 Portability Design

- Pure **C99** (`-std=c99 -Wall -Wextra`) with zero Linux-specific headers or syscalls.
- **Zero dynamic allocation** inside the real-time analysis, monitoring, event-log, and Modbus paths.
- Ready to cross-compile with `qcc -Vgcc_ntox86_64` once QNX 8.0 SDP is activated on the Tour.

## Vendored Third-Party Libraries

- **nanoMODBUS** (`vendor/nanomodbus/`) — MIT License — https://github.com/debevv/nanoMODBUS
- **KissFFT** (`vendor/kissfft/`) — BSD-3-Clause License — https://github.com/mborgerding/kissfft
- **Reference simulator physics** — inspired by `motor-fault-bench` (https://github.com/Mjrovai/motor-fault-bench)
