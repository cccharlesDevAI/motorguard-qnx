# MotorGuard-QNX

**Real-Time Motor & Industrial Machine Health Monitor for QNX 8.0**  
*QNX Global Hackathon (Deadline: Dec 15, 2026 — 14:00 EST)*

## Overview

**MotorGuard-QNX** is a deterministic, real-time motor and industrial machine monitoring system targeting **QNX Neutrino RTOS 8.0** (running on the official QNX 8.0 QEMU Quick Start Target Image).

Planned architecture (to be built after Day 1 environment setup):
- **Deterministic Acquisition & Protocol Layer (C/C++ on QNX 8.0):** Polling industrial motor/drive telemetry (e.g., Modbus RTU/TCP, CANopen) with strict real-time scheduling and zero dynamic allocation in the control loop.
- **Real-Time Signal Processing & Fault Detection:** Spectral analysis (FFT / MCSA / vibration RMS & envelope) to detect bearing faults, rotor bar anomalies, over-current, thermal drift, and mechanical imbalance.
- **Safety & Watchdog Layer:** Hard real-time threshold watchdogs, structured fault telemetry, and QNX native IPC / resource manager integration.

## Target Platform & Toolchain

- **OS:** QNX SDP 8.0 (`QNX Everywhere` non-commercial license)
- **Target:** `QNX SDP 8.0 Quick Start Target Image for QEMU` (`x86_64`)
- **Compiler:** `qcc` (`gcc_ntox86_64`)

### Build & Run (Linux Host — Days 2–5)

```bash
make && make test && make rt
```

### Build & Run (QNX 8.0 + QEMU — Days 1–5)

```bash
# 1. Load QNX 8.0 SDP environment & cross-compile with qcc
source ~/qnx800/qnxsdp-env.sh
make clean && make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64

# 2. Launch QNX 8.0 in QEMU (KVM + virtio-net + serial console)
qemu-system-x86_64 -enable-kvm -m 2G -smp 4 -cpu host \
  -drive file=~/qnx800/images/qemu/qemu/output/disk-qemu,format=raw,if=ide,index=0 \
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:22222-:22 \
  -device virtio-net-pci,netdev=net0 -nographic

# 3. Inside QNX 8.0 (qnxuser/qnxuser), run the 100ms RT loop + live dashboard:
/tmp/mg/test_motorguard
/tmp/mg/motorguard_rt --ticks 35        # serial log mode (add --ansi for full-screen refresh)
```

## Reusable Open-Source Code Survey (Day 1)

### 1. Machine / Motor Communication Protocols

| Library | Protocol | Language | License | QNX 8.0 Compatibility | Repository |
|---|---|---|---|---|---|
| **nanoMODBUS** | Modbus RTU / TCP (Client & Server) | C99 (`malloc`-free) | **MIT** | **Direct / Trivial port** — user-supplied `read`/`write` callbacks map directly to QNX `/dev/ser*` or POSIX sockets | https://github.com/debevv/nanoMODBUS |
| **libmodbus** | Modbus RTU / TCP | C | **LGPL-2.1+** | **High** — standard POSIX sockets/termios; cross-compilable with `qcc` | https://github.com/stephane/libmodbus |
| **CANopenNode** | CANopen (NMT, SDO, PDO, EMCY) | ANSI C | **Apache-2.0** | **Medium** — core stack is OS-agnostic; requires QNX CAN driver (`dev-can-*`) adapter instead of Linux SocketCAN | https://github.com/CANopenNode/CANopenNode |
| **open62541** | OPC UA (IEC 62541) | C99 | **MPL-2.0** | **High** — modular POSIX network/clock plugins cross-compilable for QNX | https://github.com/open62541/open62541 |
| **SOEM** | EtherCAT Master | C | **GPL-2.0** (with linking exception) | **Medium** — requires QNX OSAL / raw Ethernet (`bpf` / `io-sock`) adapter | https://github.com/OpenEtherCATsociety/SOEM |

### 2. Motor & Machine Fault Detection / DSP

| Project / Library | Focus | Language | License | QNX 8.0 Compatibility | Repository |
|---|---|---|---|---|---|
| **KissFFT** | Lightweight Real & Complex FFT | C | **BSD-3-Clause** | **Usable as-is** — pure portable C, zero external dependencies, ideal for `qcc` on QNX 8.0 | https://github.com/mborgerding/kissfft |
| **ARM CMSIS-DSP** | Optimized FFT, filters, RMS, stats | C / C++ | **Apache-2.0** | **ARM / portable C** — portable C reference kernels usable on x86_64 QEMU; optimized intrinsics for ARM targets | https://github.com/ARM-software/CMSIS-DSP |
| **motor-fault-bench** | 3-phase induction motor simulator + spectral fault benchmark | C / Python | Check repo `LICENSE` | **Reference / Simulator** — great physics-inspired motor fault generator & feature pipeline reference | https://github.com/Mjrovai/motor-fault-bench |
| **statorscope** | Motor Current Signature Analysis (MCSA — rotor bars, stator, eccentricity) | Python | Check repo `LICENSE` | **Algorithm reference** — port harmonic sideband / MCSA formulas to C + KissFFT for QNX 8.0 | https://github.com/ali-kin4/statorscope |

## Status

- **Day 1:** Repository created (`https://github.com/cccharlesDevAI/motorguard-qnx`), QEMU 8.2.2 + KVM configured, QNX SDP 8.0 + Quick Start Target Image installed, open-source survey completed (`nanoMODBUS` MIT + `KissFFT` BSD-3-Clause).
- **Day 2 (Core C99):** Virtual 3-phase motor simulator, KissFFT MCSA spectral detector, Machine Health Monitor + ring-buffer event log, and nanoMODBUS RTU telemetry built (`19/19` tests passing).
- **Day 3 (QNX 8.0 Execution):** Cross-compiled cleanly with `qcc -Vgcc_ntox86_64` (0 errors, 0 warnings) and verified natively inside `QNX qnxqemu 8.0.0 x86pc x86_64` (`19/19` tests passing, all 5 fault scenarios detected).
- **Day 4 (100 ms Real-Time Loop):** Periodic 100 ms QNX Neutrino timer (`ChannelCreate` + `timer_create(CLOCK_MONOTONIC)` + `MsgReceivePulse`) with dynamic fault transitions (`NONE -> OVERLOAD -> NONE -> BROKEN_ROTOR_BAR -> OVERHEAT -> STALL -> NONE`).
- **Day 5 (Live Dashboard):** Real-time serial/terminal dashboard (`motorguard_rt`) displaying machine state, health score bar, RPM, current, temperature, vibration, MCSA sideband dB, active alerts, nanoMODBUS registers, and the 64-entry event log at every 100 ms tick.
