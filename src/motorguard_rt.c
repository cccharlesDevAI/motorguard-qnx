#ifdef __QNX__
#define _QNX_SOURCE
#elif !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/netmgr.h>
#include <sys/siginfo.h>
#define PULSE_CODE_TICK (_PULSE_CODE_MINAVAIL + 1)
#endif

#include "motor_sim.h"
#include "mcsa_detector.h"
#include "machine_monitor.h"
#include "modbus_telemetry.h"
#include "rt_dashboard.h"

#define SAMPLE_PERIOD_NS 100000000L /* 100 ms */

typedef struct {
    uint32_t tick_start;
    motor_fault_t fault;
    float severity;
} fault_schedule_step_t;

static long timespec_diff_us(const struct timespec *a, const struct timespec *b) {
    long sec = (long)(a->tv_sec - b->tv_sec);
    long nsec = a->tv_nsec - b->tv_nsec;
    return sec * 1000000L + nsec / 1000L;
}

int main(int argc, char **argv) {
    int ansi_clear = 0;
    uint32_t max_ticks = 35u;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ansi") == 0) {
            ansi_clear = 1;
        } else if (strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) {
            long v = strtol(argv[++i], NULL, 10);
            if (v > 0 && v <= 10000) max_ticks = (uint32_t)v;
        }
    }

    motor_sim_t sim;
    mcsa_detector_t det;
    machine_monitor_t mon;
    modbus_reg_bank_t bank;
    motor_frame_t frame;
    mcsa_result_t res;

    if (mcsa_detector_init(&det, NULL) != 0) {
        fprintf(stderr, "Failed to initialize KissFFT MCSA detector\n");
        return 1;
    }
    motor_sim_init(&sim, 2026u);
    monitor_init(&mon, "QNX-MOTOR-01");
    modbus_bank_init(&bank, 1u);

    /* Schedule of scenarios across the 100ms real-time loop:
     * Healthy -> Overload -> Healthy -> Broken Rotor Bar -> Overheat -> Stall -> Healthy
     */
    const fault_schedule_step_t schedule[] = {
        {  1, MOTOR_FAULT_NONE,             0.0f },
        {  5, MOTOR_FAULT_OVERLOAD,         0.8f },
        { 10, MOTOR_FAULT_NONE,             0.0f },
        { 15, MOTOR_FAULT_BROKEN_ROTOR_BAR, 0.85f },
        { 20, MOTOR_FAULT_OVERHEAT,         0.9f },
        { 26, MOTOR_FAULT_STALL,            0.9f },
        { 31, MOTOR_FAULT_NONE,             0.0f }
    };
    const size_t sched_len = sizeof(schedule) / sizeof(schedule[0]);

#ifdef __QNX__
    int chid = ChannelCreate(0);
    if (chid == -1) {
        perror("ChannelCreate");
        mcsa_detector_free(&det);
        return 1;
    }
    int coid = ConnectAttach(ND_LOCAL_NODE, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) {
        perror("ConnectAttach");
        ChannelDestroy(chid);
        mcsa_detector_free(&det);
        return 1;
    }
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, PULSE_CODE_TICK, 0);
    timer_t timer_id;
    if (timer_create(CLOCK_MONOTONIC, &ev, &timer_id) == -1) {
        perror("timer_create");
        ConnectDetach(coid);
        ChannelDestroy(chid);
        mcsa_detector_free(&det);
        return 1;
    }
    struct itimerspec its;
    its.it_value.tv_sec = 0;
    its.it_value.tv_nsec = SAMPLE_PERIOD_NS;
    its.it_interval.tv_sec = 0;
    its.it_interval.tv_nsec = SAMPLE_PERIOD_NS;
    if (timer_settime(timer_id, 0, &its, NULL) == -1) {
        perror("timer_settime");
        timer_delete(timer_id);
        ConnectDetach(coid);
        ChannelDestroy(chid);
        mcsa_detector_free(&det);
        return 1;
    }
    printf("MotorGuard-QNX RT Loop started (QNX timer_create + MsgReceivePulse @ 100ms, %u ticks)\n",
           (unsigned)max_ticks);
#else
    printf("MotorGuard-QNX RT Loop started (POSIX CLOCK_MONOTONIC @ 100ms, %u ticks)\n",
           (unsigned)max_ticks);
#endif

    struct timespec t_prev, t_now;
    clock_gettime(CLOCK_MONOTONIC, &t_prev);

    for (uint32_t tick = 1; tick <= max_ticks; tick++) {
        /* Apply scenario transitions dynamically during the live loop */
        for (size_t s = 0; s < sched_len; s++) {
            if (tick == schedule[s].tick_start) {
                motor_sim_inject_fault(&sim, schedule[s].fault, schedule[s].severity);
            }
        }

#ifdef __QNX__
        struct _pulse pulse;
        int rcvid = MsgReceivePulse(chid, &pulse, sizeof(pulse), NULL);
        if (rcvid == -1) {
            perror("MsgReceivePulse");
            break;
        }
#else
        struct timespec next_ts = t_prev;
        next_ts.tv_nsec += SAMPLE_PERIOD_NS;
        if (next_ts.tv_nsec >= 1000000000L) {
            next_ts.tv_sec += 1;
            next_ts.tv_nsec -= 1000000000L;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_ts, NULL);
#endif

        clock_gettime(CLOCK_MONOTONIC, &t_now);
        long elapsed_us = timespec_diff_us(&t_now, &t_prev);
        long jitter_us = elapsed_us - 100000L;
        t_prev = t_now;

        motor_sim_step_frame(&sim, &frame);
        mcsa_detector_analyze(&det, &frame, &res);
        monitor_update(&mon, &res);
        modbus_bank_sync_from_monitor(&bank, &mon);

        /* Render live dashboard at every 100 ms sample */
        rt_dashboard_render(&mon, &bank, tick, jitter_us, ansi_clear);
    }

#ifdef __QNX__
    timer_delete(timer_id);
    ConnectDetach(coid);
    ChannelDestroy(chid);
#endif

    printf("\n=== Final Summary after %u ticks ===\n", (unsigned)max_ticks);
    monitor_print_event_log(&mon);
    mcsa_detector_free(&det);
    return 0;
}
