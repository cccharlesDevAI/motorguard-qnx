#include <stdio.h>
#include "motor_sim.h"
#include "mcsa_detector.h"
#include "machine_monitor.h"
#include "modbus_telemetry.h"

static void run_phase(
    motor_sim_t *sim,
    mcsa_detector_t *det,
    machine_monitor_t *mon,
    modbus_reg_bank_t *bank,
    motor_fault_t fault,
    float severity,
    int frames
) {
    motor_frame_t frame;
    mcsa_result_t result;
    motor_sim_inject_fault(sim, fault, severity);
    printf("\n--- Scenario: %s (severity=%.2f) ---\n", motor_fault_name(fault), severity);
    for (int i = 0; i < frames; i++) {
        motor_sim_step_frame(sim, &frame);
        mcsa_detector_analyze(det, &frame, &result);
        monitor_update(mon, &result);
        modbus_bank_sync_from_monitor(bank, mon);
    }
    monitor_print_status(mon);

    uint16_t mb_regs[MB_REG_COUNT];
    if (modbus_telemetry_loopback_read(bank, mb_regs) == 0) {
        printf("  [nanoMODBUS RTU] unit=%u | reg[RPM]=%u reg[I_cA]=%u reg[T_dC]=%u reg[HEALTH]=%u reg[ALERTS]=0x%04X\n",
               (unsigned)bank->unit_id,
               (unsigned)mb_regs[MB_REG_RPM],
               (unsigned)mb_regs[MB_REG_CURRENT_CA],
               (unsigned)mb_regs[MB_REG_TEMP_DC],
               (unsigned)mb_regs[MB_REG_HEALTH_SCORE],
               (unsigned)mb_regs[MB_REG_ALERT_MASK]);
    }
}

int main(void) {
    motor_sim_t sim;
    mcsa_detector_t det;
    machine_monitor_t mon;
    modbus_reg_bank_t bank;

    printf("MotorGuard-QNX Core Demo (C99 + KissFFT MCSA + nanoMODBUS RTU)\n");
    if (mcsa_detector_init(&det, NULL) != 0) {
        fprintf(stderr, "Failed to initialize KissFFT MCSA detector\n");
        return 1;
    }

    motor_sim_init(&sim, 42u);
    monitor_init(&mon, "IND-MOTOR-01");
    modbus_bank_init(&bank, 1u);

    run_phase(&sim, &det, &mon, &bank, MOTOR_FAULT_NONE,             0.0f, 3);
    run_phase(&sim, &det, &mon, &bank, MOTOR_FAULT_OVERLOAD,         0.8f, 3);
    run_phase(&sim, &det, &mon, &bank, MOTOR_FAULT_BROKEN_ROTOR_BAR, 0.8f, 3);
    run_phase(&sim, &det, &mon, &bank, MOTOR_FAULT_OVERHEAT,         0.9f, 5);
    run_phase(&sim, &det, &mon, &bank, MOTOR_FAULT_STALL,            0.9f, 3);
    run_phase(&sim, &det, &mon, &bank, MOTOR_FAULT_NONE,             0.0f, 6);

    printf("\n");
    monitor_print_event_log(&mon);

    mcsa_detector_free(&det);
    return 0;
}
