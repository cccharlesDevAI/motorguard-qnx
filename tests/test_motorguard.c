#include <stdio.h>
#include <stdlib.h>
#include "motor_sim.h"
#include "mcsa_detector.h"
#include "machine_monitor.h"
#include "modbus_telemetry.h"

static int g_passed = 0;
static int g_failed = 0;

#define EXPECT(cond, msg) do { \
    if (cond) { \
        printf("  [PASS] %s\n", msg); \
        g_passed++; \
    } else { \
        fprintf(stderr, "  [FAIL] %s\n", msg); \
        g_failed++; \
    } \
} while (0)

static void run_frames(motor_sim_t *sim, mcsa_detector_t *det, machine_monitor_t *mon, int count, mcsa_result_t *last_out) {
    motor_frame_t frame;
    for (int i = 0; i < count; i++) {
        motor_sim_step_frame(sim, &frame);
        mcsa_detector_analyze(det, &frame, last_out);
        monitor_update(mon, last_out);
    }
}

int main(void) {
    motor_sim_t sim;
    mcsa_detector_t det;
    machine_monitor_t mon;
    modbus_reg_bank_t bank;
    mcsa_result_t res;

    printf("=== MotorGuard-QNX Automated Test Suite ===\n");
    EXPECT(mcsa_detector_init(&det, NULL) == 0, "KissFFT MCSA detector initialized");

    /* 1. Healthy baseline (0 false positives) */
    motor_sim_init(&sim, 101u);
    monitor_init(&mon, "TEST-MOTOR");
    modbus_bank_init(&bank, 1u);
    run_frames(&sim, &det, &mon, 5, &res);
    EXPECT(res.alert_mask == ALERT_NONE, "Healthy motor triggers 0 false-positive alerts");
    EXPECT(mon.state == STATE_HEALTHY && mon.health_score == 100, "Healthy motor reports STATE_HEALTHY (100%)");
    EXPECT(res.fund_freq_hz >= 58.5f && res.fund_freq_hz <= 61.5f, "KissFFT fundamental locks onto 60 Hz supply");
    EXPECT(res.sideband_ratio_db < -30.0f, "Healthy motor MCSA sidebands stay below -30 dB");

    /* 2. Fault: Overload */
    motor_sim_inject_fault(&sim, MOTOR_FAULT_OVERLOAD, 0.8f);
    run_frames(&sim, &det, &mon, 3, &res);
    EXPECT((res.alert_mask & ALERT_OVERLOAD) != 0, "Injected OVERLOAD detected by RMS threshold");
    EXPECT(mon.state == STATE_WARNING && mon.health_score < 100, "OVERLOAD sets monitor to WARNING");

    /* 3. Fault: Broken Rotor Bar (KissFFT MCSA sidebands at f0 +/- 2*s*f0) */
    motor_sim_inject_fault(&sim, MOTOR_FAULT_BROKEN_ROTOR_BAR, 0.8f);
    run_frames(&sim, &det, &mon, 4, &res);
    EXPECT((res.alert_mask & ALERT_BROKEN_ROTOR_BAR) != 0, "Injected BROKEN_ROTOR_BAR detected via KissFFT MCSA sidebands");
    EXPECT(res.sideband_ratio_db >= -26.0f, "Broken rotor bar sideband ratio exceeds -26 dB");
    EXPECT(mon.state == STATE_CRITICAL, "BROKEN_ROTOR_BAR escalates monitor to CRITICAL");

    /* 4. Fault: Overheat */
    motor_sim_inject_fault(&sim, MOTOR_FAULT_OVERHEAT, 0.9f);
    run_frames(&sim, &det, &mon, 6, &res);
    EXPECT((res.alert_mask & ALERT_OVERHEAT) != 0, "Injected OVERHEAT detected");
    EXPECT(res.temp_c >= 110.0f && mon.state == STATE_CRITICAL, "Critical overheat (>=110C) triggers CRITICAL");

    /* 5. Fault: Stall (Locked Rotor) */
    motor_sim_inject_fault(&sim, MOTOR_FAULT_STALL, 0.9f);
    run_frames(&sim, &det, &mon, 3, &res);
    EXPECT((res.alert_mask & ALERT_STALL) != 0, "Injected STALL (locked rotor) detected");
    EXPECT(mon.state == STATE_EMERGENCY_STOP && mon.health_score <= 20, "STALL triggers EMERGENCY_STOP");

    /* 6. nanoMODBUS RTU loopback protocol test */
    modbus_bank_sync_from_monitor(&bank, &mon);
    uint16_t rx_regs[MB_REG_COUNT] = {0};
    int mb_rc = modbus_telemetry_loopback_read(&bank, rx_regs);
    EXPECT(mb_rc == 0, "nanoMODBUS RTU client <-> server read holding registers succeeds (CRC16 valid)");
    EXPECT(rx_regs[MB_REG_MACHINE_STATE] == (uint16_t)STATE_EMERGENCY_STOP, "nanoMODBUS register reports EMERGENCY_STOP");
    EXPECT((rx_regs[MB_REG_ALERT_MASK] & ALERT_STALL) != 0, "nanoMODBUS register bitmask includes ALERT_STALL");

    /* 7. Recovery & Event Log verification */
    motor_sim_inject_fault(&sim, MOTOR_FAULT_NONE, 0.0f);
    run_frames(&sim, &det, &mon, 8, &res);
    EXPECT(mon.state == STATE_HEALTHY && mon.active_alerts == ALERT_NONE, "Motor recovers cleanly to STATE_HEALTHY");
    EXPECT(mon.event_count >= 6, "Event log recorded all state/alert transitions");

    mcsa_detector_free(&det);
    printf("\nSummary: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
