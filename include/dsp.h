#ifndef PRON_DSP_H
#define PRON_DSP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PRON_MAX_FORMANTS 5

typedef struct {
    double re;
    double im;
} DspComplex;

typedef struct {
    double cog;       /* M1: Center of Gravity (Hz) */
    double std_dev;   /* M2: Spectral standard deviation (Hz) */
    double skewness;  /* M3: Spectral skewness */
    double kurtosis;  /* M4: Excess spectral kurtosis */
} SpectralMoments;

typedef struct {
    double freq[PRON_MAX_FORMANTS];      /* F1..F5 in Hz (0 if unavailable) */
    double bandwidth[PRON_MAX_FORMANTS]; /* Bandwidths in Hz */
    int count;
} FormantResult;

typedef struct {
    double f0_hz;           /* Fundamental frequency in Hz (0 if unvoiced) */
    double voicing_strength;/* Autocorrelation peak in [0, 1] */
    int voiced;
} PitchResult;

typedef struct {
    FormantResult formants;
    SpectralMoments moments;
    PitchResult pitch;
    double rms_db;
    double zcr;             /* Zero-crossing rate */
    double vot_ms;          /* Estimated Voice Onset Time in ms (-1 if N/A) */
    double duration_ms;
} AcousticAnalysis;

/* Power-of-two radix-2 Cooley-Tukey FFT (in-place). n must be a power of 2. */
void dsp_fft(DspComplex *buf, size_t n, int inverse);

/* Apply Hann / Gaussian window in-place */
void dsp_window_hann(double *x, size_t n);
void dsp_window_gaussian(double *x, size_t n, double edge_val);

/* Pre-emphasis filter: y[n] = x[n] - alpha * x[n-1] (Praat uses 50 Hz cutoff) */
void dsp_preemphasis(double *x, size_t n, int sample_rate, double from_freq_hz);

/* Spectral moments M1..M4 over [min_hz, max_hz] (Forrest 1988, Jongman 2000) */
SpectralMoments dsp_spectral_moments(const float *samples, size_t n, int sample_rate,
                                     double min_hz, double max_hz);

/* Burg LPC algorithm (ported from Praat Sound_to_Formant_burg / Marple)
 * Computes LPC coefficients a[0..order-1] (where A(z) = 1 + sum a[k] z^{-(k+1)}) */
double dsp_burg_lpc(const double *x, size_t n, int order, double *a_out);

/* Extract formants F1..F5 from a speech segment via pre-emphasis + Burg LPC + root finding */
FormantResult dsp_extract_formants_burg(const float *samples, size_t n, int sample_rate,
                                        double max_formant_hz, int num_formants);

/* Extract pitch F0 via normalized autocorrelation (Praat Boersma 1993 style) */
PitchResult dsp_extract_pitch_ac(const float *samples, size_t n, int sample_rate,
                                 double min_f0, double max_f0);

/* Estimate Voice Onset Time (ms) in a stop-vowel segment: burst onset -> first voiced frame */
double dsp_estimate_vot_ms(const float *samples, size_t n, int sample_rate);

/* Full acoustic analysis on a segment [start_sec, end_sec] */
AcousticAnalysis dsp_analyze_segment(const float *samples, size_t total_frames, int sample_rate,
                                     double start_sec, double end_sec, double max_formant_hz);

#ifdef __cplusplus
}
#endif

#endif /* PRON_DSP_H */
