# Devpost Submission — MotorGuard-QNX

- **Project Name:** MotorGuard-QNX
- **Tagline:** Deterministic 100 ms Real-Time Motor & Industrial Machine Health Monitor on QNX Neutrino RTOS 8.0
- **Primary Category:** **Robotics & Medical** *(safety-critical real-time actuation & motor protection)*
- **Bonus Tracks Targeted:**
  1. **Best Use of QNX-specific Technologies**
  2. **Best Codelab / Tutorial** (`CODELAB.md`)
- **Repository:** https://github.com/cccharlesDevAI/motorguard-qnx

---

## Inspiration & The Real-World Problem

Industrial induction motors, robotic actuators, and medical/lab rotary equipment fail silently before they fail catastrophically. A broken rotor bar, a cooling blockage, or a locked-rotor stall can destroy windings in seconds, halt an entire production line, or compromise safety-critical robotic/medical motion. Unplanned industrial downtime costs thousands of dollars per minute — yet many monitoring setups rely on non-deterministic Linux/cloud polling that misses transient current surges or stalls when garbage collection or background I/O spikes.

**MotorGuard-QNX** solves this at the edge with a **hard real-time, zero-`malloc` C99 monitoring loop running natively on QNX Neutrino RTOS 8.0**.

---

## Why QNX 8.0?

Safety-critical motor protection requires **predictable timing, microkernel isolation, and zero jitter spikes** when issuing an `EMERGENCY_STOP`:

1. **Native QNX Microkernel IPC & Timers (`src/motorguard_rt.c`):**
   - Uses QNX-specific `ChannelCreate(0)` and `ConnectAttach(ND_LOCAL_NODE, 0, chid, _NTO_SIDE_CHANNEL, 0)` to create a dedicated real-time pulse channel.
   - Configures a monotonic periodic kernel timer with `SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, PULSE_CODE_TICK, 0)` and `timer_create(CLOCK_MONOTONIC, &ev, &timer_id)` / `timer_settime(...)` firing every **100 ms**.
   - Blocks deterministically on `MsgReceivePulse(chid, &pulse, sizeof(pulse), NULL)` — achieving **sub-millisecond jitter (observed down to 6–33 µs inside QNX 8.0 QEMU)**.
2. **Zero Dynamic Allocation in the Real-Time Loop:**
   - Pre-allocated KissFFT real FFT plan (`kiss_fftr_alloc` once at startup), fixed-size 64-entry ring-buffer event log, and `malloc`-free `nanoMODBUS` RTU register bank.
3. **Native QNX 8.0 ELF64 Toolchain (`qcc -Vgcc_ntox86_64`):**
   - Cross-compiles cleanly with **0 errors and 0 warnings** (`-std=c99 -O2 -Wall -Wextra`), linking directly against `/usr/lib/ldqnx-64.so.2`.

---

## What It Does

Every **100 ms** on QNX 8.0, `motorguard_rt` executes a complete deterministic protection cycle:
1. **3-Phase Motor Telemetry Acquisition (`src/motor_sim.c`):** Acquires 1,024-sample windows at 1,000 Hz (3-phase currents $I_a, I_b, I_c$, vibration, RPM, winding temperature) with live fault injection (`NONE`, `OVERLOAD`, `BROKEN_ROTOR_BAR`, `OVERHEAT`, `STALL`).
2. **Spectral MCSA + Vibration Fault Detection (`src/mcsa_detector.c` + `vendor/kissfft`):** Applies a Hann window and 1,024-point Real FFT (`kiss_fftr`) to detect **Broken Rotor Bar** sidebands at $(1 \pm 2s)f_0$ (jumping from `-39.4 dB` healthy to `-11.2 dB` faulted, a +28 dB signature), alongside RMS overload, thermal runaway, and locked-rotor stall thresholds.
3. **Machine Health Monitor & Event Journal (`src/machine_monitor.c`):** Computes composite health (`0..100%`), operational state (`HEALTHY` → `WARNING` → `CRITICAL` → `EMERGENCY_STOP`), alert bitmask, and logs every state transition in a 64-entry ring buffer.
4. **Industrial Modbus RTU Telemetry (`src/modbus_telemetry.c` + `vendor/nanomodbus`):** Synchronizes 8 Modbus Holding Registers (RPM, current, temp, vibration, sideband dB, health score, state, alert bitmask) validated via CRC16 RTU loopback.
5. **Live Real-Time Dashboard (`src/rt_dashboard.c`):** Renders live telemetry, health bar, Modbus registers, timer jitter (µs), and recent journal transitions at every 100 ms tick.

---

## Proof of QNX 8.0 Usage

- **QNX-Specific Source Code:**
  - `src/motorguard_rt.c` (lines 1–16, 78–164): `#ifdef __QNX__`, `#define _QNX_SOURCE`, `<sys/neutrino.h>`, `<sys/netmgr.h>`, `<sys/siginfo.h>`, `ChannelCreate`, `ConnectAttach`, `SIGEV_PULSE_INIT`, `SIGEV_PULSE_PRIO_INHERIT`, `timer_create(CLOCK_MONOTONIC)`, `timer_settime`, `MsgReceivePulse`, `timer_delete`, `ConnectDetach`, `ChannelDestroy`.
  - `Makefile`: `TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64`.
- **Verified Execution Evidence (captured directly inside `QNX qnxqemu 8.0.0 x86pc x86_64`):**
  - `docs/evidence/qnx8_tests.log`: **19 passed, 0 failed** (`test_motorguard`, 0 false positives on healthy motor, all 4 fault classes + nanoMODBUS RTU CRC16 + recovery verified).
  - `docs/evidence/qnx8_e2e_run.log`: Full 35-tick 100 ms QNX pulse-timer run (`motorguard_rt --ticks 35`) capturing all 8 state transitions (`HEALTHY → WARNING (OVERLOAD) → HEALTHY → CRITICAL (BROKEN_ROTOR_BAR) → WARNING/CRITICAL (OVERHEAT) → EMERGENCY_STOP (STALL|OVERHEAT) → HEALTHY`).
- **Complete Step-by-Step Codelab:** `CODELAB.md` (guides any developer from QNX SDP 8.0 installation to compiling with `qcc`, running in QEMU, understanding QNX pulse timers, and injecting a custom fault).

---

## Build & Run Instructions (QNX SDP 8.0 + QEMU)

```bash
# 1. Source QNX SDP 8.0 environment
source ~/qnx800/qnxsdp-env.sh

# 2. Cross-compile for QNX 8.0 x86_64 (0 errors, 0 warnings)
make clean && make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64

# 3. Boot QNX 8.0 Quick Start Target Image in QEMU
qemu-system-x86_64 -enable-kvm -m 2G -smp 4 -cpu host \
  -drive file=~/qnx800/images/qemu/qemu/output/disk-qemu,format=raw,if=ide,index=0 \
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:22222-:22 \
  -device virtio-net-pci,netdev=net0 -nographic

# 4. Copy binaries into QNX 8.0 VM and run
scp -P 22222 build/test_motorguard build/motorguard_rt qnxuser@127.0.0.1:/tmp/
ssh -p 22222 qnxuser@127.0.0.1 "/tmp/test_motorguard && /tmp/motorguard_rt --ticks 35"
```

---

## Open-Source Libraries & Licenses

- **KissFFT** (`vendor/kissfft/`, BSD-3-Clause) — https://github.com/mborgerding/kissfft
- **nanoMODBUS** (`vendor/nanomodbus/`, MIT) — https://github.com/debevv/nanoMODBUS
- Simulator physics inspired by **motor-fault-bench** — https://github.com/Mjrovai/motor-fault-bench
