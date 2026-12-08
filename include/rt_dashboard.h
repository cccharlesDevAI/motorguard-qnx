#ifndef MOTORGUARD_RT_DASHBOARD_H
#define MOTORGUARD_RT_DASHBOARD_H

#include "machine_monitor.h"
#include "modbus_telemetry.h"

void rt_dashboard_render(
    const machine_monitor_t *mon,
    const modbus_reg_bank_t *bank,
    uint32_t tick_idx,
    long jitter_us,
    int use_ansi_clear
);

#endif /* MOTORGUARD_RT_DASHBOARD_H */
