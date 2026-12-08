#ifndef MOTORGUARD_MACHINE_MONITOR_H
#define MOTORGUARD_MACHINE_MONITOR_H

#include <stdint.h>
#include <stddef.h>
#include "mcsa_detector.h"

#define MONITOR_EVENT_LOG_CAP 64

typedef enum {
    STATE_HEALTHY = 0,
    STATE_WARNING,
    STATE_CRITICAL,
    STATE_EMERGENCY_STOP
} machine_state_t;

typedef struct {
    uint64_t timestamp_ms;
    machine_state_t state;
    uint32_t alert_mask;
    uint8_t health_score;
    char message[160];
} monitor_event_t;

typedef struct {
    char machine_id[32];
    machine_state_t state;
    uint8_t health_score;       /* 0 .. 100 */
    uint32_t active_alerts;
    uint32_t frames_processed;
    mcsa_result_t last_reading;

    /* Fixed-size ring buffer event log (zero dynamic allocation) */
    monitor_event_t events[MONITOR_EVENT_LOG_CAP];
    size_t event_head;
    size_t event_count;
} machine_monitor_t;

void monitor_init(machine_monitor_t *mon, const char *machine_id);
void monitor_update(machine_monitor_t *mon, const mcsa_result_t *reading);
const char *monitor_state_name(machine_state_t state);
void monitor_format_alerts(uint32_t mask, char *buf, size_t buf_len);
void monitor_print_status(const machine_monitor_t *mon);
void monitor_print_event_log(const machine_monitor_t *mon);

#endif /* MOTORGUARD_MACHINE_MONITOR_H */
