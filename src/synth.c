#include "synth.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Klatt (1980) 2nd-order digital resonator (Eqs. 1-2, SETABC.FOR):
 * y[n] = A*x[n] + B*y[n-1] + C*y[n-2] */
typedef struct {
    double a, b, c;
    double y1, y2;
} KlattResonator;

static void reson_reset(KlattResonator *r) {
    memset(r, 0, sizeof(*r));
}

static void reson_set(KlattResonator *r, double freq_hz, double bw_hz, int sr) {
    if (bw_hz < 10.0) bw_hz = 10.0;
    double nyq = 0.46 * (double)sr;
    if (freq_hz > nyq) freq_hz = nyq;
    if (freq_hz < 0.0) freq_hz = 0.0;

    double T = 1.0 / (double)sr;
    double rad = exp(-M_PI * bw_hz * T);
    r->c = -(rad * rad);
    r->b = 2.0 * rad * cos(2.0 * M_PI * freq_hz * T);
    r->a = 1.0 - r->b - r->c;
}

static double reson_tick(KlattResonator *r, double x) {
    double y = r->a * x + r->b * r->y1 + r->c * r->y2;
    r->y2 = r->y1;
    r->y1 = y;
    return y;
}

/* Deterministic pseudo-Gaussian noise (Klatt 1980: sum of 16 uniforms - 8.0, unit-ish RMS) */
static double next_noise(uint32_t *state) {
    double s = 0.0;
    for (int i = 0; i < 16; i++) {
        *state = (*state * 1664525u) + 1013904223u;
        s += (double)(*state >> 8) / 16777216.0;
    }
    return (s - 8.0) * 0.35;
}

static double chao_to_hz(double chao, double f0_min, double f0_max) {
    double min_span_max = f0_min * pow(2.0, 8.0 / 12.0);
    double eff_max = (f0_max > min_span_max) ? f0_max : min_span_max;
    double frac = (chao - 1.0) / 4.0;
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    return f0_min * pow(eff_max / f0_min, frac);
}

int synth_target_reference(const SpeakerProfile *profile,
                           const L2TargetNorm *target,
                           int sample_rate,
                           AudioBuffer *out_buf) {
    if (!profile || !target || !out_buf) return -1;
    if (sample_rate < 8000) sample_rate = 16000;

    audio_free(out_buf);

    double dur_sec = 0.38;
    if (target->pclass == PHONEME_VOWEL && target->ref_dur_ms > 40.0) {
        dur_sec = (target->ref_dur_ms / 1000.0) + 0.08;
    } else if (target->pclass == PHONEME_TONE) {
        dur_sec = 0.42;
    } else if (target->pclass == PHONEME_DIPHTHONG) {
        dur_sec = 0.36;
    } else if (target->pclass == PHONEME_FRICATIVE) {
        dur_sec = 0.32;
    } else if (target->pclass == PHONEME_STOP) {
        dur_sec = 0.38;
    }

    size_t n_frames = (size_t)round(dur_sec * (double)sample_rate);
    float *samples = (float *)calloc(n_frames, sizeof(float));
    if (!samples) return -1;

    double alpha = (profile->alpha_nearey > 0.5) ? profile->alpha_nearey : 1.0;
    double beta  = (profile->beta_sibilant > 0.5) ? profile->beta_sibilant : 1.0;
    double f0_min = (profile->f0_min_hz > 50.0) ? profile->f0_min_hz : 95.0;
    double f0_max = (profile->f0_max_hz > f0_min) ? profile->f0_max_hz : 190.0;
    double f0_mid = sqrt(f0_min * f0_max);

    /* Cascade resonators R5..R1 (Klatt 1980 descending order minimizes transients) */
    KlattResonator r1, r2, r3, r4, r5, rgp, r_tilt;
    reson_reset(&r1); reson_reset(&r2); reson_reset(&r3);
    reson_reset(&r4); reson_reset(&r5); reson_reset(&rgp); reson_reset(&r_tilt);

    /* Parallel noise branch for fricatives & stop bursts (Klatt 1980) */
    KlattResonator p2, p3, p4, p5, p6;
    reson_reset(&p2); reson_reset(&p3); reson_reset(&p4);
    reson_reset(&p5); reson_reset(&p6);

    /* Glottal shaping: RGP (0 Hz, 100 Hz) + Fant (1997) LF spectral tilt pole (Fa ~700 Hz M / 450 Hz F).
     * Avoids Klatt RGZ(1500, 6000) +26 dB Nyquist boost at 44.1/48 kHz. */
    reson_set(&rgp, 0.0, 100.0, sample_rate);
    reson_set(&r_tilt, 0.0, (alpha > 1.08) ? 900.0 : 1400.0, sample_rate);

    /* Sample-rate compensation for rgp(0,100) + r_tilt(0,1400) + first-difference radiation:
     * keeps voiced excitation RMS ~= 0.5 across 8, 16, 44.1 and 48 kHz so HNR stays > +30 dB. */
    double sr_ratio = (double)sample_rate / 10000.0;
    double glot_gain = 350.0 * sr_ratio * sr_ratio;

    double phase = 0.0;
    double prev_uglot = 0.0;
    uint32_t rng = 0x12345678u;
    size_t block = (size_t)(sample_rate / 200); /* 5 ms parameter update */
    if (block < 16) block = 16;

    double peak_amp = 1e-6;

    if (target->pclass == PHONEME_VOWEL || target->pclass == PHONEME_DIPHTHONG || target->pclass == PHONEME_TONE) {
        double f1_s, f2_s, f3_s, f1_e, f2_e, f3_e;
        if (target->pclass == PHONEME_TONE) {
            f1_s = f1_e = 638.0 * alpha;
            f2_s = f2_e = 1353.0 * alpha;
            f3_s = f3_e = 2500.0 * alpha;
        } else if (target->pclass == PHONEME_DIPHTHONG) {
            f1_s = target->ref_f1 * alpha;
            f2_s = target->ref_f2 * alpha;
            f3_s = target->ref_f3 * alpha;
            f1_e = target->ref_f1_end * alpha;
            f2_e = target->ref_f2_end * alpha;
            f3_e = (target->ref_f3_end > 500.0 ? target->ref_f3_end : target->ref_f3) * alpha;
        } else {
            f1_s = f1_e = target->ref_f1 * alpha;
            f2_s = f2_e = target->ref_f2 * alpha;
            f3_s = f3_e = target->ref_f3 * alpha;
        }
        double f4 = 3450.0 * alpha;
        double f5 = 4250.0 * alpha;
        int use_r4 = (f4 < 0.44 * (double)sample_rate);
        int use_r5 = (f5 < 0.44 * (double)sample_rate);

        for (size_t i = 0; i < n_frames; i++) {
            double frac = (double)i / (double)(n_frames - 1);

            if (i % block == 0) {
                double f1 = f1_s + (f1_e - f1_s) * frac;
                double f2 = f2_s + (f2_e - f2_s) * frac;
                double f3 = f3_s + (f3_e - f3_s) * frac;
                if (use_r5) reson_set(&r5, f5, 220.0, sample_rate);
                if (use_r4) reson_set(&r4, f4, 240.0, sample_rate);
                reson_set(&r3, f3, 140.0, sample_rate);
                reson_set(&r2, f2,  95.0, sample_rate);
                reson_set(&r1, f1,  65.0, sample_rate);
            }

            double f0;
            if (target->pclass == PHONEME_TONE) {
                double chao = (frac <= 0.5)
                                  ? (target->chao_start + (target->chao_mid - target->chao_start) * (frac * 2.0))
                                  : (target->chao_mid + (target->chao_end - target->chao_mid) * ((frac - 0.5) * 2.0));
                f0 = chao_to_hz(chao, f0_min, f0_max);
            } else {
                f0 = f0_mid * (1.04 - 0.10 * frac);
            }

            double env = 1.0;
            double t_sec = (double)i / (double)sample_rate;
            if (t_sec < 0.020) env = t_sec / 0.020;
            else if (t_sec > dur_sec - 0.035) env = (dur_sec - t_sec) / 0.035;
            if (env < 0.0) env = 0.0;

            /* Fractional-phase glottal pulse train; scale by sqrt(120/f0) for flat loudness across F0 */
            phase += f0 / (double)sample_rate;
            double imp = 0.0;
            if (phase >= 1.0) {
                phase -= 1.0;
                imp = sqrt(120.0 / (f0 > 40.0 ? f0 : 40.0)) * env * glot_gain;
            }

            double glot = reson_tick(&r_tilt, reson_tick(&rgp, imp));
            double rad = (glot - prev_uglot) * sr_ratio;
            prev_uglot = glot;

            /* Subtle physiological breathiness (~-35 dB relative to voiced source) */
            double asp = 0.0015 * env * next_noise(&rng);
            double x = rad + asp;

            double y = x;
            if (use_r5) y = reson_tick(&r5, y);
            if (use_r4) y = reson_tick(&r4, y);
            y = reson_tick(&r3, y);
            y = reson_tick(&r2, y);
            y = reson_tick(&r1, y);

            samples[i] = (float)y;
            if (fabs(y) > peak_amp) peak_amp = fabs(y);
        }
    } else if (target->pclass == PHONEME_FRICATIVE) {
        double cog = (target->ref_cog_hz > 500.0 ? target->ref_cog_hz : 4000.0) * beta;
        double pk  = (target->ref_peak_hz > 500.0 ? target->ref_peak_hz : cog) * beta;
        int is_sh  = (strcmp(target->ipa, "ʂ") == 0);
        int is_x_m = (strcmp(target->ipa, "ɕ") == 0);
        int is_vel = (strcmp(target->ipa, "x") == 0);

        reson_set(&p2, 1360.0 * alpha, 220.0, sample_rate);
        reson_set(&p3, is_vel ? pk : (2500.0 * alpha), 280.0, sample_rate);
        reson_set(&p4, is_sh ? (3300.0 * alpha) : pk, 380.0, sample_rate);
        reson_set(&p5, cog, 650.0, sample_rate);
        reson_set(&p6, 6200.0 * beta, 1000.0, sample_rate);

        for (size_t i = 0; i < n_frames; i++) {
            double t_sec = (double)i / (double)sample_rate;
            double env = 1.0;
            if (t_sec < 0.030) env = t_sec / 0.030;
            else if (t_sec > dur_sec - 0.040) env = (dur_sec - t_sec) / 0.040;
            if (env < 0.0) env = 0.0;

            double n_in = next_noise(&rng) * env;
            double y = 0.0;
            if (is_sh) {
                y = -0.35 * reson_tick(&p2, n_in) + 1.0 * reson_tick(&p3, n_in)
                    - 0.85 * reson_tick(&p4, n_in) + 0.45 * reson_tick(&p5, n_in);
            } else if (is_x_m) {
                y = 0.70 * reson_tick(&p3, n_in) - 1.0 * reson_tick(&p4, n_in)
                    + 0.90 * reson_tick(&p5, n_in) - 0.50 * reson_tick(&p6, n_in);
            } else if (is_vel) {
                y = 1.0 * reson_tick(&p3, n_in) - 0.35 * reson_tick(&p5, n_in) + 0.08 * n_in;
            } else {
                y = -0.75 * reson_tick(&p4, n_in) + 1.0 * reson_tick(&p5, n_in) - 0.45 * reson_tick(&p6, n_in);
            }

            samples[i] = (float)y;
            if (fabs(y) > peak_amp) peak_amp = fabs(y);
        }
    } else if (target->pclass == PHONEME_STOP) {
        /* Stop: 20 ms silence + 10 ms parallel burst + VOT aspiration + voiced carrier /a/ */
        double burst_start = 0.020;
        double vot_sec = 0.5 * (target->vot_min_ms + target->vot_max_ms) / 1000.0;
        if (vot_sec < 0.012) vot_sec = 0.012;
        if (vot_sec > 0.110) vot_sec = 0.110;
        double voice_start = burst_start + vot_sec;

        double f4 = 3450.0 * alpha;
        double f5 = 4250.0 * alpha;
        int use_r4 = (f4 < 0.44 * (double)sample_rate);
        int use_r5 = (f5 < 0.44 * (double)sample_rate);

        if (use_r5) reson_set(&r5, f5, 220.0, sample_rate);
        if (use_r4) reson_set(&r4, f4, 240.0, sample_rate);
        reson_set(&r3, 2500.0 * alpha, 150.0, sample_rate);
        reson_set(&r2, 1353.0 * alpha, 100.0, sample_rate);
        reson_set(&r1,  638.0 * alpha,  80.0, sample_rate);
        reson_set(&p4, 3000.0 * alpha, 700.0, sample_rate);

        for (size_t i = 0; i < n_frames; i++) {
            double t_sec = (double)i / (double)sample_rate;
            double cascade_in = 0.0;
            double parallel_out = 0.0;

            /* 10 ms release burst routed through parallel branch (Klatt 1980) */
            if (t_sec >= burst_start && t_sec < burst_start + 0.010) {
                parallel_out = 0.35 * reson_tick(&p4, next_noise(&rng));
            }
            /* Glottal aspiration during VOT interval */
            if (t_sec >= burst_start && t_sec < voice_start) {
                cascade_in += 0.08 * next_noise(&rng);
            }
            /* Voiced carrier /a/ after VOT */
            if (t_sec >= voice_start) {
                double env = 1.0;
                if (t_sec < voice_start + 0.015) env = (t_sec - voice_start) / 0.015;
                else if (t_sec > dur_sec - 0.040) env = (dur_sec - t_sec) / 0.040;
                if (env < 0.0) env = 0.0;

                phase += f0_mid / (double)sample_rate;
                double imp = 0.0;
                if (phase >= 1.0) {
                    phase -= 1.0;
                    imp = sqrt(120.0 / (f0_mid > 40.0 ? f0_mid : 40.0)) * env * glot_gain;
                }
                double glot = reson_tick(&r_tilt, reson_tick(&rgp, imp));
                cascade_in += (glot - prev_uglot) * sr_ratio;
                prev_uglot = glot;
            }

            double y = cascade_in;
            if (use_r5) y = reson_tick(&r5, y);
            if (use_r4) y = reson_tick(&r4, y);
            y = reson_tick(&r3, y);
            y = reson_tick(&r2, y);
            y = reson_tick(&r1, y);
            y += parallel_out;

            samples[i] = (float)y;
            if (fabs(y) > peak_amp) peak_amp = fabs(y);
        }
    }

    double gain = 0.70 / peak_amp;
    for (size_t i = 0; i < n_frames; i++) {
        samples[i] = (float)((double)samples[i] * gain);
    }

    out_buf->samples = samples;
    out_buf->num_frames = n_frames;
    out_buf->sample_rate = sample_rate;
    out_buf->orig_channels = 1;
    out_buf->duration = (double)n_frames / (double)sample_rate;
    snprintf(out_buf->file_name, sizeof(out_buf->file_name), "klatt_%s.wav", target->ipa);
    return 0;
}
