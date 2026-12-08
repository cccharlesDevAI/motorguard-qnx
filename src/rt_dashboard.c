#include "rt_dashboard.h"
#include <stdio.h>

static void health_bar(uint8_t score, char *buf, size_t len) {
    int filled = (int)(score / 5u); /* 20 chars wide */
    if (filled > 20) filled = 20;
    size_t pos = 0;
    if (pos + 23 > len) return;
    buf[pos++] = '[';
    for (int i = 0; i < 20; i++) {
        buf[pos++] = (i < filled) ? '#' : '.';
    }
    buf[pos++] = ']';
    buf[pos] = '\0';
}

void rt_dashboard_render(
    const machine_monitor_t *mon,
    const modbus_reg_bank_t *bank,
    uint32_t tick_idx,
    long jitter_us,
    int use_ansi_clear
) {
    char alert_str[64];
    char bar[24];
    monitor_format_alerts(mon->active_alerts, alert_str, sizeof(alert_str));
    health_bar(mon->health_score, bar, sizeof(bar));

    if (use_ansi_clear) {
        printf("\033[2J\033[H");
    } else {
        printf("------------------------------------------------------------------------\n");
    }

    printf(" MOTORGUARD-QNX 8.0 LIVE DASHBOARD | ID=%-12s | TICK=%04u (100ms, jitter=%ldus)\n",
           mon->machine_id, (unsigned)tick_idx, jitter_us);
    printf(" STATE  : %-15s | HEALTH: %3u%% %s\n",
           monitor_state_name(mon->state), (unsigned)mon->health_score, bar);
    printf(" SENSOR : RPM=%6.1f | I=%6.2f A | TEMP=%5.1f C | VIB=%5.2f mm/s | SB=%6.1f dB\n",
           mon->last_reading.rpm,
           mon->last_reading.i_rms_avg,
           mon->last_reading.temp_c,
           mon->last_reading.vib_rms_mms,
           mon->last_reading.sideband_ratio_db);
    printf(" ALERTS : %s\n", alert_str);
    printf(" MODBUS : unit=%u | reg[RPM]=%u reg[I_cA]=%u reg[T_dC]=%u reg[HLTH]=%u reg[ALRT]=0x%04X\n",
           (unsigned)bank->unit_id,
           (unsigned)bank->regs[MB_REG_RPM],
           (unsigned)bank->regs[MB_REG_CURRENT_CA],
           (unsigned)bank->regs[MB_REG_TEMP_DC],
           (unsigned)bank->regs[MB_REG_HEALTH_SCORE],
           (unsigned)bank->regs[MB_REG_ALERT_MASK]);

    printf(" RECENT EVENT LOG (%zu/%d):\n", mon->event_count, MONITOR_EVENT_LOG_CAP);
    size_t show = (mon->event_count < 5u) ? mon->event_count : 5u;
    size_t oldest = (mon->event_count == MONITOR_EVENT_LOG_CAP) ? mon->event_head : 0u;
    size_t start_off = mon->event_count - show;
    for (size_t i = 0; i < show; i++) {
        size_t idx = (oldest + start_off + i) % MONITOR_EVENT_LOG_CAP;
        const monitor_event_t *ev = &mon->events[idx];
        printf("   [%6llums] %-14s (%3u%%) %s\n",
               (unsigned long long)ev->timestamp_ms,
               monitor_state_name(ev->state),
               (unsigned)ev->health_score,
               ev->message);
    }
    fflush(stdout);
}
