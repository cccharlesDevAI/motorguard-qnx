#include "mcsa_detector.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

mcsa_thresholds_t mcsa_default_thresholds(void) {
    mcsa_thresholds_t t;
    t.stall_curr_min_a   = 30.0f;
    t.stall_rpm_max      = 150.0f;
    t.overload_curr_a    = 12.5f;
    t.brb_sideband_db    = -26.0f;
    t.overheat_warn_c    = 95.0f;
    t.overheat_crit_c    = 110.0f;
    t.vibration_warn_mms = 5.5f;
    return t;
}

int mcsa_detector_init(mcsa_detector_t *det, const mcsa_thresholds_t *custom_thresholds) {
    memset(det, 0, sizeof(*det));
    det->fft_cfg = kiss_fftr_alloc(MOTOR_WINDOW_SAMPLES, 0, NULL, NULL);
    if (!det->fft_cfg) {
        return -1;
    }
    for (int n = 0; n < MOTOR_WINDOW_SAMPLES; n++) {
        det->hann_window[n] = 0.5f * (1.0f - (float)cos((2.0 * M_PI * (double)n) / (double)(MOTOR_WINDOW_SAMPLES - 1)));
    }
    det->thresholds = custom_thresholds ? *custom_thresholds : mcsa_default_thresholds();
    return 0;
}

void mcsa_detector_free(mcsa_detector_t *det) {
    if (det && det->fft_cfg) {
        kiss_fft_free(det->fft_cfg);
        det->fft_cfg = NULL;
    }
}

static float compute_rms(const float *buf, int n) {
    double sum_sq = 0.0;
    for (int i = 0; i < n; i++) {
        double v = (double)buf[i];
        sum_sq += v * v;
    }
    return (float)sqrt(sum_sq / (double)n);
}

void mcsa_detector_analyze(mcsa_detector_t *det, const motor_frame_t *frame, mcsa_result_t *out) {
    memset(out, 0, sizeof(*out));

    /* 1. Time-domain RMS metrics */
    out->i_rms_a = compute_rms(frame->current_a, MOTOR_WINDOW_SAMPLES);
    out->i_rms_b = compute_rms(frame->current_b, MOTOR_WINDOW_SAMPLES);
    out->i_rms_c = compute_rms(frame->current_c, MOTOR_WINDOW_SAMPLES);
    out->i_rms_avg = (out->i_rms_a + out->i_rms_b + out->i_rms_c) / 3.0f;
    out->vib_rms_mms = compute_rms(frame->vibration, MOTOR_WINDOW_SAMPLES);
    out->rpm = frame->rpm;
    out->temp_c = frame->temp_c;
    out->timestamp_ms = frame->timestamp_ms;

    /* 2. Hann-windowed real FFT via KissFFT (zero dynamic allocation) */
    for (int n = 0; n < MOTOR_WINDOW_SAMPLES; n++) {
        det->windowed_in[n] = frame->current_a[n] * det->hann_window[n];
    }
    kiss_fftr(det->fft_cfg, det->windowed_in, det->fft_out);

    const int n_bins = (MOTOR_WINDOW_SAMPLES / 2) + 1;
    const float bin_hz = MOTOR_SAMPLE_RATE_HZ / (float)MOTOR_WINDOW_SAMPLES;

    /* 3. Find fundamental peak around 60 Hz (58..62 Hz) */
    int fund_bin = 0;
    float fund_mag = 1e-6f;
    for (int k = 1; k < n_bins; k++) {
        float freq = (float)k * bin_hz;
        if (freq >= 58.0f && freq <= 62.0f) {
            float mag = hypotf(det->fft_out[k].r, det->fft_out[k].i);
            if (mag > fund_mag) {
                fund_mag = mag;
                fund_bin = k;
            }
        }
    }

    /* 4. MCSA Broken Rotor Bar sideband energy in [50..57] Hz and [63..70] Hz */
    float sb_mag = 1e-6f;
    for (int k = 1; k < n_bins; k++) {
        float freq = (float)k * bin_hz;
        if ((freq >= 50.0f && freq <= 57.0f) || (freq >= 63.0f && freq <= 70.0f)) {
            float mag = hypotf(det->fft_out[k].r, det->fft_out[k].i);
            if (mag > sb_mag) {
                sb_mag = mag;
            }
        }
    }

    out->fund_freq_hz = (float)fund_bin * bin_hz;
    out->fund_mag = fund_mag;
    out->sideband_mag = sb_mag;
    out->sideband_ratio_db = 20.0f * log10f(sb_mag / fund_mag);

    /* 5. Deterministic fault classification */
    uint32_t mask = ALERT_NONE;
    const mcsa_thresholds_t *th = &det->thresholds;

    if (out->i_rms_avg >= th->stall_curr_min_a && out->rpm <= th->stall_rpm_max) {
        mask |= ALERT_STALL;
    } else if (out->i_rms_avg >= th->overload_curr_a) {
        mask |= ALERT_OVERLOAD;
    }

    if (!(mask & ALERT_STALL) && out->sideband_ratio_db >= th->brb_sideband_db) {
        mask |= ALERT_BROKEN_ROTOR_BAR;
    }

    if (out->temp_c >= th->overheat_warn_c) {
        mask |= ALERT_OVERHEAT;
    }

    if (out->vib_rms_mms >= th->vibration_warn_mms) {
        mask |= ALERT_HIGH_VIBRATION;
    }

    out->alert_mask = mask;
}
