# Codelab: Building a Real-Time Motor Health Monitor on QNX Neutrino RTOS 8.0

**Estimated time:** 30 minutes  
**Level:** Intermediate (C / Embedded / Real-Time Systems)  
**Target OS:** QNX SDP 8.0 (`QNX Everywhere` non-commercial license) on QEMU `x86_64`  
**What you will build:** A deterministic 100 ms industrial motor fault monitor using QNX native timers & pulses (`ChannelCreate`, `timer_create`, `MsgReceivePulse`), KissFFT spectral analysis (MCSA), and `nanoMODBUS` telemetry — with **zero dynamic memory allocation** in the real-time loop.

---

## What You Will Learn

1. How to set up **QNX SDP 8.0** and boot the **QNX 8.0 QEMU Quick Start Target Image** on Linux.
2. How to cross-compile portable C99 code and open-source libraries (**KissFFT**, **nanoMODBUS**) with **`qcc`**.
3. How to build a **deterministic 100 ms periodic loop** using QNX Neutrino's native `ChannelCreate` + `SIGEV_PULSE_INIT` + `timer_create(CLOCK_MONOTONIC)` + `MsgReceivePulse`.
4. How **Motor Current Signature Analysis (MCSA)** detects a broken rotor bar by measuring FFT sidebands at $(1 \pm 2s)f_0$.
5. How to **inject a custom fault**, recompile, deploy to QNX 8.0 QEMU, and watch the live dashboard trigger `CRITICAL` / `EMERGENCY_STOP` and record the transition.

---

## Step 1: Prerequisites & Installing QNX SDP 8.0 + QEMU

### 1.1 Get your free QNX Everywhere license
1. Go to https://www.qnx.com/getqnx and create a free **myQNX** account.
2. Request and accept the **QNX Everywhere (Non-Commercial)** license in the myQNX License Manager.
3. Download and install **QNX Software Center (QSC)** for Linux.

### 1.2 Install QNX SDP 8.0 & the QEMU Quick Start Image
Open QNX Software Center, log in with your myQNX account, and install:
- **QNX Software Development Platform 8.0** (default path: `~/qnx800`)
- **QNX SDP 8.0 Quick Start Target Image for QEMU** (`com.qnx.qnx800.quickstart.qemu`)

### 1.3 Install QEMU on Ubuntu / Debian
```bash
sudo apt-get update
sudo apt-get install -y qemu-system-x86 qemu-utils bridge-utils
qemu-system-x86_64 --version
ls -l /dev/kvm   # confirms hardware KVM acceleration
```

### 1.4 Unpack the QNX QEMU Image
> **Disk space tip:** The uncompressed `disk-qemu` image is ~45 GB. If your root partition `/` is tight, extract onto a secondary SSD and symlink it back.

```bash
cd ~/qnx800/images/qemu
./unpack_qemu_image.sh
```

---

## Step 2: Clone MotorGuard-QNX & Cross-Compile with `qcc`

Clone the repository and load the QNX 8.0 SDP environment:

```bash
git clone https://github.com/cccharlesDevAI/motorguard-qnx.git
cd motorguard-qnx
source ~/qnx800/qnxsdp-env.sh
qcc -V
```

You should see `12.2.0,gcc_ntox86_64 (default)`. Now cross-compile all three QNX binaries (`motorguard_demo`, `test_motorguard`, and `motorguard_rt`):

```bash
make clean && make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64
```

Verify that the output binaries target QNX Neutrino 8.0 (`ldqnx-64.so.2`):

```bash
file build/motorguard_rt build/test_motorguard
```

Expected output:
```text
build/motorguard_rt:   ELF 64-bit LSB pie executable, x86-64, ..., interpreter /usr/lib/ldqnx-64.so.2
build/test_motorguard: ELF 64-bit LSB pie executable, x86-64, ..., interpreter /usr/lib/ldqnx-64.so.2
```

---

## Step 3: Boot QNX 8.0 in QEMU

Launch the QNX 8.0 image headlessly with KVM acceleration, `virtio-net-pci` networking, and SSH port forwarding (`127.0.0.1:22222 -> 22`):

```bash
qemu-system-x86_64 -enable-kvm -m 2G -smp 4 -cpu host \
  -drive file=~/qnx800/images/qemu/qemu/output/disk-qemu,format=raw,if=ide,index=0 \
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:22222-:22 \
  -device virtio-net-pci,netdev=net0 \
  -nographic
```

Wait ~10 seconds for the boot prompt, then in a **second terminal** verify SSH access (default credentials on the Quick Start image: `qnxuser` / `qnxuser`):

```bash
ssh -p 22222 qnxuser@127.0.0.1 "uname -a"
```

Expected output:
```text
QNX qnxqemu 8.0.0 ... x86pc x86_64
```

---

## Step 4: Understand the QNX 100 ms Native Timer/Pulse Loop

Why not just call `sleep()` or `usleep()`? In a real-time OS like QNX Neutrino, **timers deliver kernel pulses to a message-passing channel**, giving you priority inheritance and microsecond-level determinism without polling.

Open `src/motorguard_rt.c` and examine the QNX-native setup:

```c
#ifdef __QNX__
#define _QNX_SOURCE
#include <sys/neutrino.h>
#include <sys/netmgr.h>
#include <sys/siginfo.h>
#define PULSE_CODE_TICK (_PULSE_CODE_MINAVAIL + 1)
#endif
```

1. **Create a kernel channel & side-channel connection:**
   ```c
   int chid = ChannelCreate(0);
   int coid = ConnectAttach(ND_LOCAL_NODE, 0, chid, _NTO_SIDE_CHANNEL, 0);
   ```
2. **Bind a 100 ms `CLOCK_MONOTONIC` timer to a QNX pulse:**
   ```c
   struct sigevent ev;
   SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, PULSE_CODE_TICK, 0);
   timer_create(CLOCK_MONOTONIC, &ev, &timer_id);

   struct itimerspec its = {
       .it_value    = { .tv_sec = 0, .tv_nsec = 100000000L },
       .it_interval = { .tv_sec = 0, .tv_nsec = 100000000L }
   };
   timer_settime(timer_id, 0, &its, NULL);
   ```
3. **Block deterministically on each 100 ms pulse:**
   ```c
   struct _pulse pulse;
   MsgReceivePulse(chid, &pulse, sizeof(pulse), NULL);
   ```

At every tick, the loop runs:
`motor_sim_step_frame()` → `mcsa_detector_analyze()` (KissFFT 1024-pt real FFT) → `monitor_update()` (health score + 64-entry ring buffer) → `modbus_bank_sync_from_monitor()` → `rt_dashboard_render()`.

### How KissFFT Detects a Broken Rotor Bar (MCSA)
In a 3-phase induction motor running on a $f_0 = 60\,\text{Hz}$ supply with slip $s$, a broken rotor bar modulates the stator current at sideband frequencies:
$$f_{\text{sb}} = (1 \pm 2s) f_0$$
With $f_s = 1000\,\text{Hz}$ and $N = 1024$ samples ($\Delta f \approx 0.98\,\text{Hz}$), `src/mcsa_detector.c` applies a Hann window, runs `kiss_fftr`, and compares the peak energy in `[50..57] Hz` and `[63..70] Hz` against the `60 Hz` fundamental:
- **Healthy motor:** sideband ratio $\approx -39\,\text{dB}$ (`STATE_HEALTHY`)
- **Broken rotor bar:** sideband ratio jumps to $\approx -11\,\text{dB}$ ($\ge -26\,\text{dB}$ threshold → `ALERT_BROKEN_ROTOR_BAR` + `STATE_CRITICAL`)

---

## Step 5: Deploy & Run MotorGuard Inside QNX 8.0 QEMU

Copy the compiled QNX binaries into the VM and run both the automated test suite and the 100 ms real-time dashboard:

```bash
scp -P 22222 build/test_motorguard build/motorguard_rt qnxuser@127.0.0.1:/tmp/
ssh -p 22222 qnxuser@127.0.0.1 "/tmp/test_motorguard"
```

You should see **`Summary: 19 passed, 0 failed`**. Now launch the live 100 ms dashboard:

```bash
ssh -p 22222 qnxuser@127.0.0.1 "/tmp/motorguard_rt --ticks 35"
```

*(Add `--ansi` for a full-screen in-place refresh in an interactive terminal.)*

Watch the live output as the loop steps through all 5 scenarios and recovers:
```text
 MOTORGUARD-QNX 8.0 LIVE DASHBOARD | ID=QNX-MOTOR-01 | TICK=0005 (100ms, jitter=33us)
 STATE  : WARNING         | HEALTH:  75% [###############.....]
 SENSOR : RPM=1634.4 | I= 15.80 A | TEMP= 72.2 C | VIB= 3.37 mm/s | SB= -40.5 dB
 ALERTS : OVERLOAD
 MODBUS : unit=1 | reg[RPM]=1634 reg[I_cA]=1580 reg[T_dC]=722 reg[HLTH]=75 reg[ALRT]=0x0002
```

At the end of the run, inspect the 64-entry ring-buffer event journal showing all 8 transitions:
```text
=== Event Log (8 entries) ===
  [  1024ms] HEALTHY        (100%) Transition HEALTHY -> HEALTHY | alerts=NONE | I=10.0A T=48.0C SB=-39.4dB
  [  5120ms] WARNING        ( 75%) Transition HEALTHY -> WARNING | alerts=OVERLOAD | I=15.8A T=72.2C SB=-40.5dB
  [ 10240ms] HEALTHY        (100%) Transition WARNING -> HEALTHY | alerts=NONE | I=10.0A T=61.0C SB=-39.5dB
  [ 15360ms] CRITICAL       ( 60%) Transition HEALTHY -> CRITICAL | alerts=BROKEN_ROTOR_BAR | I=11.3A T=60.1C SB=-11.2dB
  [ 20480ms] WARNING        ( 70%) Transition CRITICAL -> WARNING | alerts=OVERHEAT | I=10.4A T=101.4C SB=-41.0dB
  [ 21504ms] CRITICAL       ( 50%) Transition WARNING -> CRITICAL | alerts=OVERHEAT | I=10.4A T=113.6C SB=-40.2dB
  [ 26624ms] EMERGENCY_STOP (  0%) Transition CRITICAL -> EMERGENCY_STOP | alerts=STALL|OVERHEAT | I=50.6A T=118.1C SB=-40.5dB
  [ 31744ms] HEALTHY        (100%) Transition EMERGENCY_STOP -> HEALTHY | alerts=NONE | I=10.0A T=72.2C SB=-38.6dB
```

---

## Step 6: Hands-On Exercise — Inject Your Own Fault Schedule

Try triggering an immediate **Broken Rotor Bar** followed by a **Locked-Rotor Stall**:

1. Open `src/motorguard_rt.c` and edit the `schedule[]` array (around line 66):
   ```c
   const fault_schedule_step_t schedule[] = {
       {  1, MOTOR_FAULT_NONE,             0.0f },
       {  4, MOTOR_FAULT_BROKEN_ROTOR_BAR, 0.95f },
       { 10, MOTOR_FAULT_STALL,            1.0f },
       { 15, MOTOR_FAULT_NONE,             0.0f }
   };
   ```
2. Recompile with `qcc`, redeploy, and run 20 ticks:
   ```bash
   source ~/qnx800/qnxsdp-env.sh
   make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64
   scp -P 22222 build/motorguard_rt qnxuser@127.0.0.1:/tmp/
   ssh -p 22222 qnxuser@127.0.0.1 "/tmp/motorguard_rt --ticks 20"
   ```
3. Verify that `TICK=0004` immediately detects `BROKEN_ROTOR_BAR` (`SB > -12 dB`, `CRITICAL`) and `TICK=0010` triggers `EMERGENCY_STOP` (`HEALTH=0%`, `ALERTS=STALL|OVERHEAT`).

---

## Troubleshooting

- **`SIGEV_PULSE_INIT` undeclared when compiling with `qcc`:** Make sure `#define _QNX_SOURCE` is defined **before** any `#include` on QNX (do not define `_POSIX_C_SOURCE` alone on `__QNX__`, as it hides QNX extensions).
- **SSH times out in QEMU:** Ensure you pass `-device virtio-net-pci,netdev=net0` (the QNX 8.0 Quick Start image brings up `vtnet0`, not `e1000`).
- **Disk full during `unpack_qemu_image.sh`:** Extract `qnx_sdp8.0_qemu_quickstart_*.tar.gz.*` onto a partition with at least 50 GB free using `tar -xzSf - -C /path/to/ssd`.

---

## Next Steps

- Connect `src/modbus_telemetry.c` (`nanoMODBUS`) directly to a real QNX serial port (`/dev/ser1`) or POSIX TCP socket (`io-sock`) to poll a physical VFD / PLC.
- Expose the monitor as a native **QNX Resource Manager** (`/dev/motorguard0`) so other QNX safety processes can read health status via standard POSIX `open()`/`read()`.
