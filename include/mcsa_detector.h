#ifndef MOTORGUARD_MCSA_DETECTOR_H
#define MOTORGUARD_MCSA_DETECTOR_H

#include <stdint.h>
#include "motor_sim.h"
#include "kiss_fftr.h"

/* Bitmask of detected motor/machine alerts */
#define ALERT_NONE              0x0000u
#define ALERT_STALL             (1u << 0)
#define ALERT_OVERLOAD          (1u << 1)
#define ALERT_BROKEN_ROTOR_BAR  (1u << 2)
#define ALERT_OVERHEAT          (1u << 3)
#define ALERT_HIGH_VIBRATION    (1u << 4)

typedef struct {
    float stall_curr_min_a;
    float stall_rpm_max;
    float overload_curr_a;
    float brb_sideband_db;     /* MCSA (1 +/- 2s)*f0 sideband threshold in dB */
    float overheat_warn_c;
    float overheat_crit_c;
    float vibration_warn_mms;
} mcsa_thresholds_t;

typedef struct {
    float i_rms_a;
    float i_rms_b;
    float i_rms_c;
    float i_rms_avg;
    float vib_rms_mms;
    float fund_freq_hz;
    float fund_mag;
    float sideband_mag;
    float sideband_ratio_db;
    float rpm;
    float temp_c;
    uint32_t alert_mask;
    uint64_t timestamp_ms;
} mcsa_result_t;

typedef struct {
    kiss_fftr_cfg fft_cfg;
    float hann_window[MOTOR_WINDOW_SAMPLES];
    float windowed_in[MOTOR_WINDOW_SAMPLES];
    kiss_fft_cpx fft_out[(MOTOR_WINDOW_SAMPLES / 2) + 1];
    mcsa_thresholds_t thresholds;
} mcsa_detector_t;

int mcsa_detector_init(mcsa_detector_t *det, const mcsa_thresholds_t *custom_thresholds);
void mcsa_detector_free(mcsa_detector_t *det);
void mcsa_detector_analyze(mcsa_detector_t *det, const motor_frame_t *frame, mcsa_result_t *out);
mcsa_thresholds_t mcsa_default_thresholds(void);

#endif /* MOTORGUARD_MCSA_DETECTOR_H */
