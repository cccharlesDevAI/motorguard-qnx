# MotorGuard-QNX

**Real-Time Motor & Industrial Machine Health Monitor for QNX Neutrino RTOS 8.0**  
*QNX Global Hackathon (Deadline: Dec 15, 2026 — 14:00 EST)*  
**Category:** **Robotics & Medical** | **Bonus Tracks:** *Best Use of QNX-specific Technologies* & *Best Codelab / Tutorial*

---

## Overview

Industrial induction motors, robotic actuators, and medical rotary systems can suffer catastrophic winding or mechanical failures within seconds of a stall, thermal runaway, or broken rotor bar. **MotorGuard-QNX** is a deterministic, **zero-`malloc` C99** real-time motor health monitor running natively on **QNX 8.0** (verified in QEMU `x86_64`):

- **100 ms QNX Native Pulse-Timer Loop (`src/motorguard_rt.c`):** Uses QNX microkernel `ChannelCreate`, `ConnectAttach`, `SIGEV_PULSE_INIT` (`SIGEV_PULSE_PRIO_INHERIT`), `timer_create(CLOCK_MONOTONIC)`, and `MsgReceivePulse` — achieving **sub-millisecond jitter (6–33 µs observed in QEMU)**.
- **3-Phase Motor Simulator (`src/motor_sim.c`):** Generates 1,000 Hz / 1,024-sample 3-phase current ($I_a, I_b, I_c$), vibration, RPM, and thermal telemetry with live fault injection (`NONE`, `OVERLOAD`, `BROKEN_ROTOR_BAR`, `OVERHEAT`, `STALL`).
- **Real-Time Spectral MCSA Detection (`src/mcsa_detector.c` + `vendor/kissfft`):** Hann-windowed 1,024-point Real FFT (`kiss_fftr`) detects broken rotor bar sidebands at $(1 \pm 2s)f_0$ (`-39.4 dB` healthy → `-11.2 dB` faulted) plus RMS overload, thermal runaway, and locked-rotor stall.
- **Machine Health Monitor (`src/machine_monitor.c`):** Tracks global state (`HEALTHY` / `WARNING` / `CRITICAL` / `EMERGENCY_STOP`), health score (`0..100%`), active alert bitmask, and a fixed 64-entry ring-buffer event log.
- **Industrial Modbus RTU Telemetry (`src/modbus_telemetry.c` + `vendor/nanomodbus`):** Exposes 8 Holding Registers (`RPM`, `I_cA`, `T_dC`, `VIB`, `SB_dB`, `HEALTH`, `STATE`, `ALERTS`) with CRC16 RTU loopback verification.
- **Live Real-Time Dashboard (`src/rt_dashboard.c`):** Updates at every 100 ms sample (serial log mode or `--ansi` full-screen mode).

---

## Documentation & Hackathon Deliverables

- **Step-by-Step Tutorial (Best Codelab / Tutorial):** [CODELAB.md](CODELAB.md)
- **Devpost Submission Text:** [docs/DEVPOST_SUBMISSION.md](docs/DEVPOST_SUBMISSION.md)
- **Demo Video Storyboard (< 3 min):** [docs/DEMO_VIDEO_SCRIPT.md](docs/DEMO_VIDEO_SCRIPT.md)
- **Architecture Overview:** [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- **Live QNX 8.0 QEMU Test & E2E Logs:** [docs/evidence/qnx8_tests.log](docs/evidence/qnx8_tests.log) & [docs/evidence/qnx8_e2e_run.log](docs/evidence/qnx8_e2e_run.log)

---

## Build & Run

### On QNX SDP 8.0 + QEMU (`x86_64`)

```bash
# 1. Load QNX 8.0 SDP environment & cross-compile with qcc (0 errors, 0 warnings)
source ~/qnx800/qnxsdp-env.sh
make clean && make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64

# 2. Launch QNX 8.0 Quick Start Target Image in QEMU (KVM + virtio-net)
qemu-system-x86_64 -enable-kvm -m 2G -smp 4 -cpu host \
  -drive file=~/qnx800/images/qemu/qemu/output/disk-qemu,format=raw,if=ide,index=0 \
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:22222-:22 \
  -device virtio-net-pci,netdev=net0 -nographic

# 3. Deploy & run inside QNX 8.0 (default credentials: qnxuser / qnxuser)
scp -P 22222 build/test_motorguard build/motorguard_rt qnxuser@127.0.0.1:/tmp/
ssh -p 22222 qnxuser@127.0.0.1 "/tmp/test_motorguard"
ssh -t -p 22222 qnxuser@127.0.0.1 "/tmp/motorguard_rt --ansi --ticks 35"
```

### On Linux Host (`gcc`)

```bash
make clean && make && make test && make rt
```

---

## Verified Test Results in QNX 8.0.0 QEMU (`QNX qnxqemu 8.0.0 x86pc x86_64`)

- **Cross-compilation (`qcc -std=c99 -O2 -Wall -Wextra -Vgcc_ntox86_64`):** **0 errors, 0 warnings** (`interpreter /usr/lib/ldqnx-64.so.2`).
- **Automated Test Suite (`/tmp/mg/test_motorguard`):** **`19 passed, 0 failed`** (`0` false positives on healthy motor, all 4 fault classes + `nanoMODBUS` RTU CRC16 + recovery + event log verified).
- **End-to-End 100 ms RT Loop (`/tmp/mg/motorguard_rt --ticks 35`):** All 8 state transitions captured (`HEALTHY → WARNING (OVERLOAD) → HEALTHY → CRITICAL (BROKEN_ROTOR_BAR, SB=-11.2 dB) → WARNING/CRITICAL (OVERHEAT, 113.6 °C) → EMERGENCY_STOP (STALL|OVERHEAT, 50.6 A, 2 RPM) → HEALTHY`).

---

## QNX-Specific Code Locations

- `src/motorguard_rt.c`: `#define _QNX_SOURCE`, `<sys/neutrino.h>`, `ChannelCreate`, `ConnectAttach`, `SIGEV_PULSE_INIT`, `SIGEV_PULSE_PRIO_INHERIT`, `timer_create(CLOCK_MONOTONIC)`, `timer_settime`, `MsgReceivePulse`.
- `Makefile`: `TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64`.

---

## Open-Source Libraries & Licenses

| Library | Role | License | Repository |
|---|---|---|---|
| **KissFFT** (`vendor/kissfft/`) | 1024-pt Real FFT for MCSA | **BSD-3-Clause** | https://github.com/mborgerding/kissfft |
| **nanoMODBUS** (`vendor/nanomodbus/`) | `malloc`-free C99 Modbus RTU/TCP | **MIT** | https://github.com/debevv/nanoMODBUS |
| **motor-fault-bench** *(reference)* | 3-phase induction motor physics | See upstream | https://github.com/Mjrovai/motor-fault-bench |

---

## Progress (Days 1–6)

- **Day 1:** Repo setup, QEMU 8.2.2 + KVM, QNX SDP 8.0 + Quick Start image, open-source survey.
- **Day 2:** Portable C99 motor simulator, KissFFT MCSA detector, Machine Monitor, nanoMODBUS telemetry (`19/19` tests).
- **Day 3:** Cross-compiled with `qcc` (0 warnings) and verified natively in QNX 8.0.0 QEMU (`19/19` tests).
- **Day 4:** Native QNX 100 ms `timer_create` + `MsgReceivePulse` periodic loop with live fault transitions.
- **Day 5:** Live real-time serial/ANSI dashboard (`motorguard_rt`).
- **Day 6:** Full QNX 8.0 E2E evidence capture (`docs/evidence/`), Devpost submission (`Robotics & Medical`), `CODELAB.md`, and demo video script (`docs/DEMO_VIDEO_SCRIPT.md`).
