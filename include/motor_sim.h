#ifndef MOTORGUARD_MOTOR_SIM_H
#define MOTORGUARD_MOTOR_SIM_H

#include <stdint.h>

#define MOTOR_SAMPLE_RATE_HZ   1000.0f
#define MOTOR_WINDOW_SAMPLES   1024
#define MOTOR_LINE_FREQ_HZ     60.0f
#define MOTOR_NOMINAL_CURR_A   10.0f
#define MOTOR_SYNC_RPM         1800.0f

typedef enum {
    MOTOR_FAULT_NONE = 0,
    MOTOR_FAULT_STALL,
    MOTOR_FAULT_OVERLOAD,
    MOTOR_FAULT_BROKEN_ROTOR_BAR,
    MOTOR_FAULT_OVERHEAT
} motor_fault_t;

typedef struct {
    float current_a[MOTOR_WINDOW_SAMPLES];
    float current_b[MOTOR_WINDOW_SAMPLES];
    float current_c[MOTOR_WINDOW_SAMPLES];
    float vibration[MOTOR_WINDOW_SAMPLES];
    float rpm;
    float temp_c;
    float slip;
    uint64_t timestamp_ms;
    motor_fault_t injected_fault;
} motor_frame_t;

typedef struct {
    motor_fault_t active_fault;
    float fault_severity;     /* 0.0 .. 1.0 */
    float temp_c;
    float rpm;
    float slip;
    double phase_rad;
    uint64_t sim_time_ms;
    uint32_t rng_state;
} motor_sim_t;

void motor_sim_init(motor_sim_t *sim, uint32_t seed);
void motor_sim_inject_fault(motor_sim_t *sim, motor_fault_t fault, float severity);
void motor_sim_step_frame(motor_sim_t *sim, motor_frame_t *out_frame);
const char *motor_fault_name(motor_fault_t fault);

#endif /* MOTORGUARD_MOTOR_SIM_H */
