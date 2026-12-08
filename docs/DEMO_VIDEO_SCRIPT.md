# Demo Video Script — MotorGuard-QNX (< 3 Minutes, Public YouTube)

**Target duration:** 2 min 40 sec  
**Category:** Robotics & Medical (QNX Global Hackathon)  
**Resolution:** 1920×1080 terminal screen recording (large readable font, 16–18 pt)

---

## Pre-Recording Setup (Before Hitting Record)

Have **one clean terminal** open on the Tour (or SSH to the Tour) with QNX 8.0 QEMU already booted (`127.0.0.1:22222`), and the repo ready in `/home/brey/motorguard-qnx`:

```bash
# Confirm QNX 8.0 VM is running before recording:
ssh -p 22222 qnxuser@127.0.0.1 "uname -a"
```

---

## Shot-by-Shot Storyboard

### Shot 1 — Hook & Problem (0:00 – 0:25)
- **Visual:** Show `README.md` or title banner in terminal, then `uname -a` inside QNX 8.0.
- **Command:**
  ```bash
  ssh -p 22222 qnxuser@127.0.0.1 "uname -a"
  ```
- **Narration:**
  > "Hi! This is **MotorGuard-QNX**, a real-time motor and industrial machine health monitor built for **QNX Neutrino RTOS 8.0** in the **Robotics & Medical** category. When an industrial motor or robotic actuator suffers a broken rotor bar, overheating, or a locked-rotor stall, every millisecond counts — unplanned downtime and hardware damage happen fast."

### Shot 2 — Cross-Compilation with `qcc` & QNX-Native Architecture (0:25 – 0:55)
- **Visual:** Show clean cross-compilation with `qcc` (0 errors, 0 warnings) and highlight `ChannelCreate` / `timer_create` / `MsgReceivePulse` in `src/motorguard_rt.c`.
- **Commands:**
  ```bash
  cd /home/brey/motorguard-qnx
  source ~/qnx800/qnxsdp-env.sh
  make clean && make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64
  file build/motorguard_rt
  grep -n -E "ChannelCreate|SIGEV_PULSE_INIT|timer_create|MsgReceivePulse" src/motorguard_rt.c
  ```
- **Narration:**
  > "MotorGuard is pure C99 with zero dynamic memory allocation in the real-time loop, using **KissFFT** for spectral MCSA analysis and **nanoMODBUS** for industrial telemetry. It cross-compiles cleanly with `qcc` for QNX `x86_64`, and uses QNX's native microkernel `ChannelCreate`, `timer_create(CLOCK_MONOTONIC)`, and `MsgReceivePulse` for a deterministic 100 ms loop."

### Shot 3 — Automated Verification Suite in QNX 8.0 QEMU (0:55 – 1:20)
- **Visual:** Run `test_motorguard` inside QNX 8.0 QEMU showing `19 passed, 0 failed`.
- **Command:**
  ```bash
  ssh -p 22222 qnxuser@127.0.0.1 "/tmp/mg/test_motorguard"
  ```
- **Narration:**
  > "Running our automated test suite directly inside QNX 8.0 under QEMU: all **19 out of 19 tests pass** — zero false positives on a healthy motor, detection of all four fault modes, and live CRC16-verified `nanoMODBUS` RTU holding-register readback."

### Shot 4 — Live 100 ms Dashboard & All 5 Scenarios in QNX 8.0 (1:20 – 2:20)
- **Visual:** Run the live full-screen ANSI dashboard (`--ansi`) inside QNX 8.0 QEMU so viewers see the health bar, RPM, current, temperature, MCSA sideband dB, Modbus registers, jitter (µs), and event log updating every 100 ms across all fault injections!
- **Command:**
  ```bash
  ssh -t -p 22222 qnxuser@127.0.0.1 "/tmp/mg/motorguard_rt --ansi --ticks 35"
  ```
- **Narration (timed to the 3.5-second live run, or pause briefly on key transitions):**
  > "Now let's watch the live 100 ms QNX dashboard. We start **HEALTHY** at 100%, 1746 RPM, 10 Amps, with sub-millisecond timer jitter.  
  > At tick 5, **OVERLOAD** hits — current jumps to 15.8 Amps, state drops to **WARNING (75%)**, and then recovers cleanly back to **HEALTHY**.  
  > At tick 15, a **BROKEN ROTOR BAR** is injected — KissFFT catches the MCSA sidebands jumping from -39 dB to **-11.2 dB**, escalating to **CRITICAL**.  
  > Next, **OVERHEAT** climbs past 110 °C, followed by a locked-rotor **STALL** at 50.6 Amps and 2 RPM — triggering an immediate **EMERGENCY_STOP (0% health)** and updating the Modbus alert register `0x0009`. Finally, the motor clears and returns to **HEALTHY**."

### Shot 5 — Event Journal, Codelab & Wrap-Up (2:20 – 2:40)
- **Visual:** Scroll / pause on the final `Event Log (8 entries)` summary at the bottom of the run, and briefly show `CODELAB.md` / repo URL.
- **Narration:**
  > "Every single state transition is recorded in our zero-`malloc` 64-entry ring buffer. Everything — source code, QNX 8.0 test logs, and a full step-by-step **`CODELAB.md`** tutorial — is open source on GitHub at `github.com/cccharlesDevAI/motorguard-qnx`. Thanks for watching!"
