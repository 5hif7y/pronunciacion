#ifndef PRON_DSP_H
#define PRON_DSP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PRON_MAX_FORMANTS   5
#define PRON_CONTOUR_POINTS 11
#define PRON_VOT_NA        (-1000.0) /* Sentinel for unavailable VOT (negative VOT = voicing lead) */

typedef struct {
    double re;
    double im;
} DspComplex;

typedef struct {
    double cog;                   /* M1: Center of Gravity (Hz) */
    double std_dev;               /* M2: Spectral standard deviation (Hz) */
    double skewness;              /* M3: Spectral skewness */
    double kurtosis;              /* M4: Excess spectral kurtosis */
    double peak_hz;               /* Main spectral peak frequency (Hz) (Fant 1960) */
    double energy_ratio_low_high; /* Energy ratio (<4 kHz vs >4 kHz) in dB */
    double dct1_slope;            /* DCT-II C1 spectral slope (dB): >0 falling (/x/), <0 rising (/ç,s/) (Jannedy & Weirich 2017) */
    double dct2_curv;             /* DCT-II C2 spectral curvature (dB) (Jannedy & Weirich 2017) */
} SpectralMoments;

typedef struct {
    double freq[PRON_MAX_FORMANTS];      /* F1..F5 in Hz (0 if unavailable) */
    double bandwidth[PRON_MAX_FORMANTS]; /* Bandwidths in Hz */
    int count;
    int selected_lpc_order;              /* Optimal Burg LPC order p* in {10, 12, 14} (Gao 2020) */
} FormantResult;

typedef struct {
    double f0_hz;            /* Fundamental frequency in Hz (0 if unvoiced) */
    double voicing_strength; /* Autocorrelation peak in [0, 1] */
    int voiced;
} PitchResult;

typedef struct {
    double f0_hz[PRON_CONTOUR_POINTS]; /* Time-normalized F0(tau) contour, octave-filtered */
    int voiced[PRON_CONTOUR_POINTS];
    int count_voiced;
} PitchContour;

typedef struct {
    FormantResult formants;        /* Steady-state formants (central 60%, multi-order median) */
    FormantResult formants_onset;  /* +20 ms from start (diphthongs, Patzold & Simpson 1997) */
    FormantResult formants_offset; /* -20 ms from end (diphthongs, Patzold & Simpson 1997) */
    FormantResult formants_20;     /* VISC 20% slice (Strange & Bohn 1998; Hillenbrand 1995) */
    FormantResult formants_80;     /* VISC 80% slice */
    double f2_onset_hz;            /* F2 at first glottal pulse post-VOT (Sussman 1993 locus) */
    SpectralMoments moments;       /* Linear moments M1..M4 + peak (Jongman 2000) */
    SpectralMoments moments_bark;  /* Weighted Bark moments for sibilants (Forrest 1988) */
    SpectralMoments burst_moments; /* First-40ms stop-burst linear moments (Forrest 1988) */
    PitchResult pitch;
    PitchContour pitch_contour;
    double rms_db;
    double zcr;                    /* Zero-crossing rate */
    double vot_ms;                 /* Estimated Voice Onset Time in ms (negative=lead, PRON_VOT_NA if N/A) */
    double duration_ms;
} AcousticAnalysis;

/* Power-of-two radix-2 Cooley-Tukey FFT (in-place). n must be a power of 2. */
void dsp_fft(DspComplex *buf, size_t n, int inverse);

/* Apply Hann / Gaussian window in-place */
void dsp_window_hann(double *x, size_t n);
void dsp_window_gaussian(double *x, size_t n, double edge_val);

/* Pre-emphasis filter: y[n] = x[n] - alpha * x[n-1] (Praat uses 50 Hz cutoff) */
void dsp_preemphasis(double *x, size_t n, int sample_rate, double from_freq_hz);

/* Spectral moments M1..M4 + peak + <4kHz/>4kHz energy ratio over [min_hz, max_hz] */
SpectralMoments dsp_spectral_moments(const float *samples, size_t n, int sample_rate,
                                     double min_hz, double max_hz);

/* Weighted Bark-scale spectral moments (b_k - b_{k-1})*P(k) for sibilants (Forrest et al. 1988) */
SpectralMoments dsp_spectral_moments_bark(const float *samples, size_t n, int sample_rate,
                                          double min_hz, double max_hz);

/* Stop-burst linear spectral moments over first 40 ms (70 Hz HP + first diff + 20 ms Hamming/10 ms hop,
 * Forrest et al. 1988: M1, M3, M4 give 92-94% cross-gender /p,t,k/ discrimination). */
SpectralMoments dsp_stop_burst_moments(const float *samples, size_t n, int sample_rate);

/* Burg LPC algorithm (ported from Praat Sound_to_Formant_burg / Marple)
 * Computes LPC coefficients a[0..order-1] (where A(z) = 1 + sum a[k] z^{-(k+1)}) */
double dsp_burg_lpc(const double *x, size_t n, int order, double *a_out);

/* Extract formants F1..F5 via multi-order Burg LPC (p in {10,12,14}) over central 60%,
 * physiological bandwidth filtering (Fant 1960) and voiced-frame median (Eide & Gish 1996). */
FormantResult dsp_extract_formants_burg(const float *samples, size_t n, int sample_rate,
                                        double max_formant_hz, int num_formants);

/* Extract pitch F0 via normalized autocorrelation (Praat Boersma 1993 style) */
PitchResult dsp_extract_pitch_ac(const float *samples, size_t n, int sample_rate,
                                 double min_f0, double max_f0);

/* Extract time-normalized F0(tau) contour with octave-jump filtering (Chao 1930) */
PitchContour dsp_extract_pitch_contour(const float *samples, size_t n, int sample_rate,
                                       double min_f0, double max_f0);

/* Estimate Voice Onset Time (ms) in a stop-vowel segment: burst onset -> first voiced frame */
double dsp_estimate_vot_ms(const float *samples, size_t n, int sample_rate);

/* Detect the primary active speech segment [out_start_sec, out_end_sec] via adaptive RMS VAD.
 * Returns 1 if an active segment is found, 0 otherwise. */
int dsp_find_active_segment(const float *samples, size_t n, int sample_rate,
                            double *out_start_sec, double *out_end_sec);

/* Detect multiple speech islands (words/phrases) via adaptive RMS VAD.
 * Returns number of islands written (up to max_islands). */
int dsp_find_speech_islands(const float *samples, size_t n, int sample_rate,
                            double *starts_sec, double *ends_sec, int max_islands);

/* Wideband STFT spectrogram (Praat-style 8 ms Gaussian/Hamming window, pre-emphasized) */
typedef struct {
    int n_cols;
    int n_bins;
    double start_sec;
    double end_sec;
    double max_freq_hz;
    float *mag_db; /* [n_cols * n_bins], normalized to [0..1] over 55 dB dynamic range */
} Spectrogram;

int dsp_compute_spectrogram(const float *samples, size_t total_frames, int sample_rate,
                            double start_sec, double end_sec, double max_freq_hz,
                            int n_cols, Spectrogram *out);
void dsp_spectrogram_free(Spectrogram *s);

/* Full acoustic analysis on a segment [start_sec, end_sec] */
AcousticAnalysis dsp_analyze_segment(const float *samples, size_t total_frames, int sample_rate,
                                     double start_sec, double end_sec, double max_formant_hz);

#ifdef __cplusplus
}
#endif

#endif /* PRON_DSP_H */
