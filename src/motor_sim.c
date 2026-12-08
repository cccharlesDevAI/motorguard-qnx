#include "motor_sim.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float xorshift_unit(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0u) x = 0x6d2b79f5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    /* Map to [-1.0, +1.0] */
    return ((float)(x & 0x00ffffffu) / 8388608.0f) - 1.0f;
}

void motor_sim_init(motor_sim_t *sim, uint32_t seed) {
    memset(sim, 0, sizeof(*sim));
    sim->active_fault = MOTOR_FAULT_NONE;
    sim->fault_severity = 0.0f;
    sim->temp_c = 48.0f;
    sim->slip = 0.03f;
    sim->rpm = MOTOR_SYNC_RPM * (1.0f - sim->slip);
    sim->phase_rad = 0.0;
    sim->sim_time_ms = 0;
    sim->rng_state = seed ? seed : 0x12345678u;
}

void motor_sim_inject_fault(motor_sim_t *sim, motor_fault_t fault, float severity) {
    if (severity < 0.0f) severity = 0.0f;
    if (severity > 1.0f) severity = 1.0f;
    sim->active_fault = fault;
    sim->fault_severity = (fault == MOTOR_FAULT_NONE) ? 0.0f : (severity > 0.0f ? severity : 0.8f);
}

const char *motor_fault_name(motor_fault_t fault) {
    switch (fault) {
        case MOTOR_FAULT_NONE:             return "NONE (HEALTHY)";
        case MOTOR_FAULT_STALL:            return "STALL (LOCKED ROTOR)";
        case MOTOR_FAULT_OVERLOAD:         return "OVERLOAD";
        case MOTOR_FAULT_BROKEN_ROTOR_BAR: return "BROKEN_ROTOR_BAR";
        case MOTOR_FAULT_OVERHEAT:         return "OVERHEAT";
        default:                           return "UNKNOWN";
    }
}

void motor_sim_step_frame(motor_sim_t *sim, motor_frame_t *out) {
    const float fs = MOTOR_SAMPLE_RATE_HZ;
    const float f0 = MOTOR_LINE_FREQ_HZ;
    const float sev = sim->fault_severity;
    const float sqrt2 = 1.41421356f;

    float target_curr_rms = MOTOR_NOMINAL_CURR_A;
    float target_slip = 0.03f;
    float target_temp = 48.0f;
    float sideband_rel = 0.002f;   /* Healthy: ~-54 dB */
    float vib_base_amp = 1.2f;     /* mm/s */
    float vib_fault_amp = 0.0f;

    switch (sim->active_fault) {
        case MOTOR_FAULT_NONE:
            break;

        case MOTOR_FAULT_STALL:
            target_curr_rms = MOTOR_NOMINAL_CURR_A * (3.8f + 1.4f * sev); /* ~49 A */
            target_slip = 0.99f;
            target_temp = 90.0f + 30.0f * sev;
            vib_base_amp = 0.6f;
            vib_fault_amp = 3.2f * sev; /* 2*f0 electromagnetic hum */
            break;

        case MOTOR_FAULT_OVERLOAD:
            target_curr_rms = MOTOR_NOMINAL_CURR_A * (1.30f + 0.35f * sev); /* ~15.8 A */
            target_slip = 0.06f + 0.04f * sev;
            target_temp = 74.0f + 14.0f * sev;
            vib_base_amp = 2.4f + 1.2f * sev;
            break;

        case MOTOR_FAULT_BROKEN_ROTOR_BAR:
            target_curr_rms = MOTOR_NOMINAL_CURR_A * (1.03f + 0.05f * sev);
            target_slip = 0.045f; /* 2*s*f0 = 5.4 Hz -> sidebands at 54.6 Hz & 65.4 Hz */
            target_temp = 58.0f + 10.0f * sev;
            sideband_rel = 0.14f + 0.12f * sev; /* ~-17 dB to -12 dB */
            vib_base_amp = 1.8f;
            vib_fault_amp = 2.5f * sev;
            break;

        case MOTOR_FAULT_OVERHEAT:
            target_curr_rms = MOTOR_NOMINAL_CURR_A * 1.04f;
            target_slip = 0.032f;
            target_temp = 104.0f + 18.0f * sev; /* > 95 C warn, > 110 C crit */
            vib_base_amp = 1.5f;
            break;
    }

    /* Smooth first-order dynamics for temperature and mechanical slip */
    sim->temp_c = sim->temp_c * 0.35f + target_temp * 0.65f;
    sim->slip = target_slip;
    sim->rpm = (sim->active_fault == MOTOR_FAULT_STALL)
        ? (20.0f * (1.0f - sev))
        : (MOTOR_SYNC_RPM * (1.0f - sim->slip));

    const float i_peak = target_curr_rms * sqrt2;
    const float f_sb_low = f0 * (1.0f - 2.0f * sim->slip);
    const float f_sb_high = f0 * (1.0f + 2.0f * sim->slip);
    const float f_rot = sim->rpm / 60.0f;
    const double two_pi = 2.0 * M_PI;
    const double phase_shift_b = -2.0 * M_PI / 3.0;
    const double phase_shift_c = +2.0 * M_PI / 3.0;

    for (int n = 0; n < MOTOR_WINDOW_SAMPLES; n++) {
        double t = (double)n / (double)fs;
        double w0 = two_pi * (double)f0 * t + sim->phase_rad;
        double w_low = two_pi * (double)f_sb_low * t;
        double w_high = two_pi * (double)f_sb_high * t;

        float sb_mod = sideband_rel * i_peak * (float)(sin(w_low) + sin(w_high));
        float noise_a = 0.04f * xorshift_unit(&sim->rng_state);
        float noise_b = 0.04f * xorshift_unit(&sim->rng_state);
        float noise_c = 0.04f * xorshift_unit(&sim->rng_state);

        out->current_a[n] = i_peak * (float)sin(w0) + sb_mod + noise_a;
        out->current_b[n] = i_peak * (float)sin(w0 + phase_shift_b) + sb_mod + noise_b;
        out->current_c[n] = i_peak * (float)sin(w0 + phase_shift_c) + sb_mod + noise_c;

        /* Mechanical + electromagnetic vibration (mm/s) */
        double vib = (double)(vib_base_amp * sqrt2) * sin(two_pi * (double)(f_rot > 1.0f ? f_rot : 2.0f * f0) * t);
        if (vib_fault_amp > 0.0f) {
            vib += (double)(vib_fault_amp * sqrt2) * sin(two_pi * (double)(2.0f * f0) * t);
        }
        vib += 0.12 * (double)xorshift_unit(&sim->rng_state);
        out->vibration[n] = (float)vib;
    }

    sim->phase_rad = fmod(sim->phase_rad + two_pi * (double)f0 * ((double)MOTOR_WINDOW_SAMPLES / (double)fs), two_pi);
    sim->sim_time_ms += (uint64_t)((1000.0f * (float)MOTOR_WINDOW_SAMPLES) / fs);

    out->rpm = sim->rpm;
    out->temp_c = sim->temp_c;
    out->slip = sim->slip;
    out->timestamp_ms = sim->sim_time_ms;
    out->injected_fault = sim->active_fault;
}
