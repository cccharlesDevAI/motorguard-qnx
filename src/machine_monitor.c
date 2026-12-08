#include "machine_monitor.h"
#include <stdio.h>
#include <string.h>

void monitor_init(machine_monitor_t *mon, const char *machine_id) {
    memset(mon, 0, sizeof(*mon));
    snprintf(mon->machine_id, sizeof(mon->machine_id), "%s", machine_id ? machine_id : "MOTOR-01");
    mon->state = STATE_HEALTHY;
    mon->health_score = 100;
    mon->active_alerts = ALERT_NONE;
}

const char *monitor_state_name(machine_state_t state) {
    switch (state) {
        case STATE_HEALTHY:        return "HEALTHY";
        case STATE_WARNING:        return "WARNING";
        case STATE_CRITICAL:       return "CRITICAL";
        case STATE_EMERGENCY_STOP: return "EMERGENCY_STOP";
        default:                   return "UNKNOWN";
    }
}

void monitor_format_alerts(uint32_t mask, char *buf, size_t buf_len) {
    if (mask == ALERT_NONE) {
        snprintf(buf, buf_len, "NONE");
        return;
    }
    buf[0] = '\0';
    const struct { uint32_t bit; const char *label; } items[] = {
        { ALERT_STALL,            "STALL" },
        { ALERT_OVERLOAD,         "OVERLOAD" },
        { ALERT_BROKEN_ROTOR_BAR, "BROKEN_ROTOR_BAR" },
        { ALERT_OVERHEAT,         "OVERHEAT" },
        { ALERT_HIGH_VIBRATION,   "HIGH_VIBRATION" }
    };
    size_t pos = 0;
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (mask & items[i].bit) {
            int written = snprintf(buf + pos, buf_len - pos, "%s%s", pos > 0 ? "|" : "", items[i].label);
            if (written > 0 && (size_t)written < buf_len - pos) {
                pos += (size_t)written;
            }
        }
    }
}

static void monitor_push_event(machine_monitor_t *mon, uint64_t ts_ms, const char *msg) {
    monitor_event_t *ev = &mon->events[mon->event_head];
    ev->timestamp_ms = ts_ms;
    ev->state = mon->state;
    ev->alert_mask = mon->active_alerts;
    ev->health_score = mon->health_score;
    snprintf(ev->message, sizeof(ev->message), "%s", msg);

    mon->event_head = (mon->event_head + 1u) % MONITOR_EVENT_LOG_CAP;
    if (mon->event_count < MONITOR_EVENT_LOG_CAP) {
        mon->event_count++;
    }
}

void monitor_update(machine_monitor_t *mon, const mcsa_result_t *reading) {
    machine_state_t prev_state = mon->state;
    uint32_t prev_alerts = mon->active_alerts;

    mon->last_reading = *reading;
    mon->active_alerts = reading->alert_mask;
    mon->frames_processed++;

    /* Compute composite health score (0..100) */
    int score = 100;
    if (reading->alert_mask & ALERT_STALL)            score -= 80;
    if (reading->alert_mask & ALERT_OVERHEAT)         score -= (reading->temp_c >= 110.0f ? 50 : 30);
    if (reading->alert_mask & ALERT_BROKEN_ROTOR_BAR) score -= 40;
    if (reading->alert_mask & ALERT_OVERLOAD)         score -= 25;
    if (reading->alert_mask & ALERT_HIGH_VIBRATION)   score -= 15;
    if (score < 0) score = 0;
    mon->health_score = (uint8_t)score;

    /* Determine machine operational state */
    if (reading->alert_mask & ALERT_STALL) {
        mon->state = STATE_EMERGENCY_STOP;
    } else if ((reading->alert_mask & ALERT_BROKEN_ROTOR_BAR) ||
               ((reading->alert_mask & ALERT_OVERHEAT) && reading->temp_c >= 110.0f)) {
        mon->state = STATE_CRITICAL;
    } else if (reading->alert_mask != ALERT_NONE) {
        mon->state = STATE_WARNING;
    } else {
        mon->state = STATE_HEALTHY;
    }

    /* Record state or alert transitions in the ring buffer event log */
    if (mon->frames_processed == 1 || mon->state != prev_state || mon->active_alerts != prev_alerts) {
        char alert_str[64];
        char msg[160];
        monitor_format_alerts(mon->active_alerts, alert_str, sizeof(alert_str));
        snprintf(
            msg,
            sizeof(msg),
            "Transition %s -> %s | alerts=%s | I=%.1fA T=%.1fC SB=%.1fdB",
            monitor_state_name(prev_state),
            monitor_state_name(mon->state),
            alert_str,
            reading->i_rms_avg,
            reading->temp_c,
            reading->sideband_ratio_db
        );
        monitor_push_event(mon, reading->timestamp_ms, msg);
    }
}

void monitor_print_status(const machine_monitor_t *mon) {
    char alert_str[64];
    monitor_format_alerts(mon->active_alerts, alert_str, sizeof(alert_str));
    printf(
        "[%s] t=%llums | STATE=%-14s | HEALTH=%3u%% | I=%.2fA | RPM=%6.1f | T=%5.1fC | VIB=%.2fmm/s | SB=%6.1fdB | ALERTS=%s\n",
        mon->machine_id,
        (unsigned long long)mon->last_reading.timestamp_ms,
        monitor_state_name(mon->state),
        (unsigned)mon->health_score,
        mon->last_reading.i_rms_avg,
        mon->last_reading.rpm,
        mon->last_reading.temp_c,
        mon->last_reading.vib_rms_mms,
        mon->last_reading.sideband_ratio_db,
        alert_str
    );
}

void monitor_print_event_log(const machine_monitor_t *mon) {
    printf("=== Event Log (%zu entries) ===\n", mon->event_count);
    size_t start = (mon->event_count == MONITOR_EVENT_LOG_CAP) ? mon->event_head : 0u;
    for (size_t i = 0; i < mon->event_count; i++) {
        const monitor_event_t *ev = &mon->events[(start + i) % MONITOR_EVENT_LOG_CAP];
        printf("  [%6llums] %-14s (%3u%%) %s\n",
               (unsigned long long)ev->timestamp_ms,
               monitor_state_name(ev->state),
               (unsigned)ev->health_score,
               ev->message);
    }
}
