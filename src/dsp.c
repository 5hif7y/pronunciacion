#include "dsp.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static size_t next_pow2(size_t n) {
    if (n > ((size_t)1 << (sizeof(size_t) * 8 - 1))) return n;
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static double median_of(double *vals, int n) {
    if (n <= 0) return 0.0;
    qsort(vals, (size_t)n, sizeof(double), cmp_double);
    if (n % 2 == 1) return vals[n / 2];
    return 0.5 * (vals[n / 2 - 1] + vals[n / 2]);
}

static double stddev_of(const double *vals, int n) {
    if (n < 2) return 0.0;
    double mean = 0.0;
    for (int i = 0; i < n; i++) mean += vals[i];
    mean /= (double)n;
    double v = 0.0;
    for (int i = 0; i < n; i++) {
        double d = vals[i] - mean;
        v += d * d;
    }
    return sqrt(v / (double)(n - 1));
}

void dsp_fft(DspComplex *buf, size_t n, int inverse) {
    if (n <= 1) return;

    /* Bit-reversal permutation */
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            DspComplex tmp = buf[i];
            buf[i] = buf[j];
            buf[j] = tmp;
        }
    }

    /* Cooley-Tukey butterflies */
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = 2.0 * M_PI / (double)len * (inverse ? 1.0 : -1.0);
        double wlen_re = cos(ang);
        double wlen_im = sin(ang);
        for (size_t i = 0; i < n; i += len) {
            double w_re = 1.0, w_im = 0.0;
            size_t half = len >> 1;
            for (size_t j = 0; j < half; j++) {
                DspComplex u = buf[i + j];
                DspComplex v = buf[i + j + half];
                double vr = v.re * w_re - v.im * w_im;
                double vi = v.re * w_im + v.im * w_re;
                buf[i + j].re = u.re + vr;
                buf[i + j].im = u.im + vi;
                buf[i + j + half].re = u.re - vr;
                buf[i + j + half].im = u.im - vi;
                double next_re = w_re * wlen_re - w_im * wlen_im;
                double next_im = w_re * wlen_im + w_im * wlen_re;
                w_re = next_re;
                w_im = next_im;
            }
        }
    }

    if (inverse) {
        for (size_t i = 0; i < n; i++) {
            buf[i].re /= (double)n;
            buf[i].im /= (double)n;
        }
    }
}

void dsp_window_hann(double *x, size_t n) {
    if (n <= 1) return;
    for (size_t i = 0; i < n; i++) {
        double w = 0.5 * (1.0 - cos(2.0 * M_PI * (double)i / (double)(n - 1)));
        x[i] *= w;
    }
}

void dsp_window_gaussian(double *x, size_t n, double edge_val) {
    if (n <= 1) return;
    if (edge_val <= 0.0 || edge_val >= 1.0) edge_val = exp(-12.0);
    double denom = 1.0 - edge_val;
    double mid = 0.5 * (double)(n - 1);
    for (size_t i = 0; i < n; i++) {
        double u = ((double)i - mid) / mid; /* [-1, 1] */
        double w = (exp(-12.0 * u * u) - edge_val) / denom;
        x[i] *= w;
    }
}

void dsp_preemphasis(double *x, size_t n, int sample_rate, double from_freq_hz) {
    if (n <= 1 || sample_rate <= 0 || from_freq_hz <= 0.0) return;
    double alpha = exp(-2.0 * M_PI * from_freq_hz / (double)sample_rate);
    for (size_t i = n - 1; i >= 1; i--) {
        x[i] = x[i] - alpha * x[i - 1];
    }
}

static void dsp_window_hamming(double *x, size_t n) {
    if (n <= 1) return;
    for (size_t i = 0; i < n; i++) {
        double w = 0.54 - 0.46 * cos(2.0 * M_PI * (double)i / (double)(n - 1));
        x[i] *= w;
    }
}

/* Spectral moments M1..M4 + peak_hz + <4kHz/>4kHz energy ratio:
 * - Follows Jongman, Wayland & Wong (2000) + Shadle (1991):
 *   40 ms Hamming windows averaged across the central 60% (20%-80%) to exclude
 *   fricative-vowel transition W4 (which drops M1 by 2-3 kHz) and reduce spectral variance.
 * - M1..M4 computed on linear power spectrum; peak_hz computed with 98% pre-emphasis (Jongman 2000).
 * - DCT-II C1/C2 computed on log-power spectrum (Jannedy & Weirich 2014, 2017) for /ç, x, ʃ/ slope/curvature.
 * - Stop-burst moments (Forrest et al. 1988) are implemented in dsp_stop_burst_moments(). */
SpectralMoments dsp_spectral_moments(const float *samples, size_t n, int sample_rate,
                                     double min_hz, double max_hz) {
    SpectralMoments res;
    memset(&res, 0, sizeof(res));
    if (!samples || n < 16 || sample_rate <= 0) return res;

    /* 40 ms Hamming window (Jongman 2000), or full segment if shorter */
    size_t win_n = (size_t)round(0.040 * (double)sample_rate);
    if (win_n > n) win_n = n;
    if (win_n < 16) win_n = n;

    size_t nfft = next_pow2(win_n < 512 ? 512 : win_n);
    if (nfft > 65536) nfft = 65536;
    size_t half = nfft / 2;

    double *win = (double *)calloc(win_n, sizeof(double));
    double *win_pe = (double *)calloc(win_n, sizeof(double));
    DspComplex *fft = (DspComplex *)calloc(nfft, sizeof(DspComplex));
    double *avg_pow = (double *)calloc(half + 1, sizeof(double));
    double *avg_pow_pe = (double *)calloc(half + 1, sizeof(double));
    if (!win || !win_pe || !fft || !avg_pow || !avg_pow_pe) {
        free(win); free(win_pe); free(fft); free(avg_pow); free(avg_pow_pe);
        return res;
    }

    /* Central 60% [20%, 80%] window offsets (up to 5 overlapping 40 ms frames) */
    size_t offsets[5];
    int n_frames = 0;
    size_t c_start = (size_t)floor(0.20 * (double)n);
    size_t c_end   = (size_t)ceil(0.80 * (double)n);
    if (n <= win_n + 16 || c_end <= c_start) {
        offsets[0] = (n - win_n) / 2;
        n_frames = 1;
    } else {
        for (int f = 0; f < 5; f++) {
            double frac = (double)f / 4.0;
            size_t center = c_start + (size_t)round(frac * (double)(c_end - c_start));
            size_t off = (center > win_n / 2) ? (center - win_n / 2) : 0;
            if (off + win_n > n) off = n - win_n;
            if (n_frames > 0 && off == offsets[n_frames - 1]) continue;
            offsets[n_frames++] = off;
        }
    }

    for (int f = 0; f < n_frames; f++) {
        const float *seg = samples + offsets[f];
        double mean = 0.0;
        for (size_t i = 0; i < win_n; i++) mean += (double)seg[i];
        mean /= (double)win_n;
        for (size_t i = 0; i < win_n; i++) {
            win[i] = (double)seg[i] - mean;
            win_pe[i] = win[i];
        }
        /* 98% pre-emphasis for spectral peak (Jongman 2000) */
        for (size_t i = win_n - 1; i >= 1; i--) {
            win_pe[i] = win_pe[i] - 0.98 * win_pe[i - 1];
        }

        dsp_window_hamming(win, win_n);
        memset(fft, 0, nfft * sizeof(DspComplex));
        for (size_t i = 0; i < win_n; i++) fft[i].re = win[i];
        dsp_fft(fft, nfft, 0);
        for (size_t k = 1; k <= half; k++) {
            avg_pow[k] += fft[k].re * fft[k].re + fft[k].im * fft[k].im;
        }

        dsp_window_hamming(win_pe, win_n);
        memset(fft, 0, nfft * sizeof(DspComplex));
        for (size_t i = 0; i < win_n; i++) fft[i].re = win_pe[i];
        dsp_fft(fft, nfft, 0);
        for (size_t k = 1; k <= half; k++) {
            avg_pow_pe[k] += fft[k].re * fft[k].re + fft[k].im * fft[k].im;
        }
    }

    double df = (double)sample_rate / (double)nfft;
    if (max_hz <= 0.0 || max_hz > 0.5 * sample_rate) max_hz = 0.5 * sample_rate;
    if (min_hz < 0.0) min_hz = 0.0;

    double total_p = 0.0;
    double m1 = 0.0;
    double max_p_pe = -1.0;
    double peak_f = 0.0;
    double e_low = 0.0;  /* < 4000 Hz */
    double e_high = 0.0; /* >= 4000 Hz */

    for (size_t k = 1; k <= half; k++) {
        double f = (double)k * df;
        if (f < min_hz || f > max_hz) continue;
        double p = avg_pow[k] / (double)n_frames;
        double p_pe = avg_pow_pe[k] / (double)n_frames;
        total_p += p;
        m1 += f * p;
        if (p_pe > max_p_pe) {
            max_p_pe = p_pe;
            peak_f = f;
        }
        if (f < 4000.0) e_low += p;
        else e_high += p;
    }

    res.peak_hz = peak_f;
    if (e_low > 1e-20 && e_high > 1e-20) {
        res.energy_ratio_low_high = 10.0 * log10(e_low / e_high);
    } else if (e_low > 1e-20) {
        res.energy_ratio_low_high = 40.0;
    } else if (e_high > 1e-20) {
        res.energy_ratio_low_high = -40.0;
    }

    if (total_p > 1e-20) {
        m1 /= total_p;
        double m2 = 0.0, m3 = 0.0, m4 = 0.0;
        for (size_t k = 1; k <= half; k++) {
            double f = (double)k * df;
            if (f < min_hz || f > max_hz) continue;
            double p = (avg_pow[k] / (double)n_frames) / total_p;
            double d = f - m1;
            double d2 = d * d;
            m2 += d2 * p;
            m3 += d2 * d * p;
            m4 += d2 * d2 * p;
        }
        res.cog = m1;
        res.std_dev = sqrt(m2 > 0.0 ? m2 : 0.0);
        if (res.std_dev > 1e-9) {
            double sd3 = res.std_dev * res.std_dev * res.std_dev;
            double sd4 = sd3 * res.std_dev;
            res.skewness = m3 / sd3;
            res.kurtosis = m4 / sd4 - 3.0;
        }

        /* DCT-II C1 (spectral slope) and C2 (curvature) on log-power spectrum (Jannedy & Weirich 2017) */
        size_t k_start = 0, k_end = 0;
        for (size_t k = 1; k <= half; k++) {
            double f = (double)k * df;
            if (f >= min_hz && f <= max_hz) {
                if (k_start == 0) k_start = k;
                k_end = k;
            }
        }
        if (k_start > 0 && k_end > k_start) {
            size_t nb = k_end - k_start + 1;
            double c1 = 0.0, c2 = 0.0;
            for (size_t i = 0; i < nb; i++) {
                double p = avg_pow[k_start + i] / (double)n_frames;
                double ldb = 10.0 * log10(p + 1e-20);
                double ang = M_PI * ((double)i + 0.5) / (double)nb;
                c1 += ldb * cos(ang);
                c2 += ldb * cos(2.0 * ang);
            }
            res.dct1_slope = (2.0 / (double)nb) * c1;
            res.dct2_curv  = (2.0 / (double)nb) * c2;
        }
    }

    free(win);
    free(win_pe);
    free(fft);
    free(avg_pow);
    free(avg_pow_pe);
    return res;
}

/* Weighted Bark-scale spectral moments per Forrest et al. (1988):
 * weights each bin by (b_k - b_{k-1}) * P(k) (98.3% M / 95.0% F sibilant discrimination). */
SpectralMoments dsp_spectral_moments_bark(const float *samples, size_t n, int sample_rate,
                                          double min_hz, double max_hz) {
    SpectralMoments res;
    memset(&res, 0, sizeof(res));
    if (!samples || n < 16 || sample_rate <= 0) return res;

    size_t win_n = (size_t)round(0.040 * (double)sample_rate);
    if (win_n > n) win_n = n;
    size_t offset = (n - win_n) / 2;
    size_t nfft = next_pow2(win_n < 512 ? 512 : win_n);
    if (nfft > 65536) nfft = 65536;
    size_t half = nfft / 2;

    double *win = (double *)calloc(win_n, sizeof(double));
    DspComplex *fft = (DspComplex *)calloc(nfft, sizeof(DspComplex));
    if (!win || !fft) { free(win); free(fft); return res; }

    double mean = 0.0;
    for (size_t i = 0; i < win_n; i++) mean += (double)samples[offset + i];
    mean /= (double)win_n;
    for (size_t i = 0; i < win_n; i++) win[i] = (double)samples[offset + i] - mean;
    dsp_window_hamming(win, win_n);
    for (size_t i = 0; i < win_n; i++) fft[i].re = win[i];
    dsp_fft(fft, nfft, 0);

    double df = (double)sample_rate / (double)nfft;
    if (max_hz <= 0.0 || max_hz > 0.5 * sample_rate) max_hz = 0.5 * sample_rate;
    if (min_hz < 0.0) min_hz = 0.0;

    double total_p = 0.0, m1 = 0.0;
    for (size_t k = 1; k <= half; k++) {
        double f = (double)k * df;
        if (f < min_hz || f > max_hz) continue;
        double f_prev = (double)(k - 1) * df;
        double bk = (26.81 * f) / (1960.0 + f) - 0.53;
        double bk_prev = (f_prev > 0.0) ? ((26.81 * f_prev) / (1960.0 + f_prev) - 0.53) : 0.0;
        double db = bk - bk_prev;
        if (db <= 0.0) continue;
        double p = (fft[k].re * fft[k].re + fft[k].im * fft[k].im) * db;
        total_p += p;
        m1 += bk * p;
    }

    if (total_p > 1e-20) {
        m1 /= total_p;
        double m2 = 0.0, m3 = 0.0, m4 = 0.0;
        for (size_t k = 1; k <= half; k++) {
            double f = (double)k * df;
            if (f < min_hz || f > max_hz) continue;
            double f_prev = (double)(k - 1) * df;
            double bk = (26.81 * f) / (1960.0 + f) - 0.53;
            double bk_prev = (f_prev > 0.0) ? ((26.81 * f_prev) / (1960.0 + f_prev) - 0.53) : 0.0;
            double db = bk - bk_prev;
            if (db <= 0.0) continue;
            double p = ((fft[k].re * fft[k].re + fft[k].im * fft[k].im) * db) / total_p;
            double d = bk - m1;
            double d2 = d * d;
            m2 += d2 * p;
            m3 += d2 * d * p;
            m4 += d2 * d2 * p;
        }
        res.cog = m1;
        res.std_dev = sqrt(m2 > 0.0 ? m2 : 0.0);
        if (res.std_dev > 1e-9) {
            double sd3 = res.std_dev * res.std_dev * res.std_dev;
            double sd4 = sd3 * res.std_dev;
            res.skewness = m3 / sd3;
            res.kurtosis = m4 / sd4 - 3.0;
        }
    }

    free(win);
    free(fft);
    return res;
}

/* Stop-burst linear spectral moments over the first 40 ms (Forrest et al. 1988):
 * 1st-order high-pass ~70 Hz + first differencing + up to 4 Hamming 20 ms windows (10 ms hop). */
SpectralMoments dsp_stop_burst_moments(const float *samples, size_t n, int sample_rate) {
    SpectralMoments res;
    memset(&res, 0, sizeof(res));
    if (!samples || n < 32 || sample_rate <= 0) return res;

    size_t max_len = (size_t)round(0.050 * (double)sample_rate);
    size_t use_n = n < max_len ? n : max_len;
    double *hp = (double *)calloc(use_n, sizeof(double));
    if (!hp) return res;

    /* High-pass 70 Hz (1st-order RC) + first differencing (Forrest 1988) */
    double rc = 1.0 / (2.0 * M_PI * 70.0);
    double dt = 1.0 / (double)sample_rate;
    double a_hp = rc / (rc + dt);
    double prev_x = (double)samples[0], prev_y = 0.0;
    for (size_t i = 0; i < use_n; i++) {
        double x = (double)samples[i];
        double y = a_hp * (prev_y + x - prev_x);
        prev_x = x;
        prev_y = y;
        hp[i] = y;
    }
    for (size_t i = use_n - 1; i >= 1; i--) hp[i] = hp[i] - hp[i - 1];

    size_t win_n = (size_t)round(0.020 * (double)sample_rate);
    size_t hop_n = (size_t)round(0.010 * (double)sample_rate);
    if (win_n > use_n) win_n = use_n;
    if (hop_n < 1) hop_n = 1;

    size_t nfft = next_pow2(win_n < 512 ? 512 : win_n);
    size_t half = nfft / 2;
    double *win = (double *)calloc(win_n, sizeof(double));
    DspComplex *fft = (DspComplex *)calloc(nfft, sizeof(DspComplex));
    double *avg_p = (double *)calloc(half + 1, sizeof(double));
    if (!win || !fft || !avg_p) {
        free(hp); free(win); free(fft); free(avg_p);
        return res;
    }

    int nf = 0;
    for (int f = 0; f < 4; f++) {
        size_t off = (size_t)f * hop_n;
        if (off + win_n > use_n) {
            if (nf == 0) off = 0;
            else break;
        }
        memcpy(win, hp + off, win_n * sizeof(double));
        dsp_window_hamming(win, win_n);
        memset(fft, 0, nfft * sizeof(DspComplex));
        for (size_t i = 0; i < win_n; i++) fft[i].re = win[i];
        dsp_fft(fft, nfft, 0);
        for (size_t k = 1; k <= half; k++) {
            avg_p[k] += fft[k].re * fft[k].re + fft[k].im * fft[k].im;
        }
        nf++;
    }

    double df = (double)sample_rate / (double)nfft;
    double total_p = 0.0, m1 = 0.0, max_p = -1.0;
    for (size_t k = 1; k <= half; k++) {
        double f = (double)k * df;
        double p = avg_p[k] / (double)nf;
        total_p += p;
        m1 += f * p;
        if (p > max_p) { max_p = p; res.peak_hz = f; }
    }
    if (total_p > 1e-20) {
        m1 /= total_p;
        double m2 = 0.0, m3 = 0.0, m4 = 0.0;
        for (size_t k = 1; k <= half; k++) {
            double f = (double)k * df;
            double p = (avg_p[k] / (double)nf) / total_p;
            double d = f - m1;
            double d2 = d * d;
            m2 += d2 * p;
            m3 += d2 * d * p;
            m4 += d2 * d2 * p;
        }
        res.cog = m1;
        res.std_dev = sqrt(m2 > 0.0 ? m2 : 0.0);
        if (res.std_dev > 1e-9) {
            double sd3 = res.std_dev * res.std_dev * res.std_dev;
            double sd4 = sd3 * res.std_dev;
            res.skewness = m3 / sd3;
            res.kurtosis = m4 / sd4 - 3.0;
        }
    }

    free(hp); free(win); free(fft); free(avg_p);
    return res;
}

/* Burg's method for AR/LPC coefficients (matches Praat NUMburg).
 * Returns mean squared prediction error.
 * Output a_out[0..order-1] holds a_1..a_p such that A(z) = 1 + sum_{k=1..p} a_k z^{-k}. */
double dsp_burg_lpc(const double *x, size_t n, int order, double *a_out) {
    if (!x || !a_out || order <= 0 || n <= (size_t)order + 1) return 0.0;

    double *b1 = (double *)calloc(n, sizeof(double));
    double *b2 = (double *)calloc(n, sizeof(double));
    double *aa = (double *)calloc((size_t)order + 1, sizeof(double));
    if (!b1 || !b2 || !aa) {
        free(b1); free(b2); free(aa);
        return 0.0;
    }

    double xms = 0.0;
    for (size_t i = 0; i < n; i++) xms += x[i] * x[i];
    xms /= (double)n;
    if (xms <= 1e-20) {
        memset(a_out, 0, (size_t)order * sizeof(double));
        free(b1); free(b2); free(aa);
        return 0.0;
    }

    b1[0] = x[0];
    b2[n - 2] = x[n - 1];
    for (size_t i = 1; i < n - 1; i++) {
        b1[i] = b2[i - 1] = x[i];
    }

    memset(a_out, 0, (size_t)order * sizeof(double));

    for (int m = 0; m < order; m++) {
        double num = 0.0, den = 0.0;
        size_t limit = n - 1 - (size_t)m;
        for (size_t j = 0; j < limit; j++) {
            num += b1[j] * b2[j];
            den += b1[j] * b1[j] + b2[j] * b2[j];
        }
        if (den <= 1e-20) break;

        double rc = 2.0 * num / den; /* reflection coefficient (with Praat sign) */
        a_out[m] = -rc;
        xms *= (1.0 - rc * rc);

        for (int j = 0; j < m; j++) {
            a_out[j] = aa[j] - rc * aa[m - 1 - j];
        }
        if (m < order - 1) {
            for (int j = 0; j <= m; j++) aa[j] = a_out[j];
            for (size_t j = 0; j < limit - 1; j++) {
                b1[j] -= rc * b2[j];
                b2[j] = b2[j + 1] - rc * b1[j + 1];
            }
        }
    }

    free(b1);
    free(b2);
    free(aa);
    return xms;
}

/* Complex helpers for Aberth-Ehrlich polynomial root finder */
static DspComplex c_add(DspComplex a, DspComplex b) { return (DspComplex){a.re + b.re, a.im + b.im}; }
static DspComplex c_sub(DspComplex a, DspComplex b) { return (DspComplex){a.re - b.re, a.im - b.im}; }
static DspComplex c_mul(DspComplex a, DspComplex b) {
    return (DspComplex){a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
}
static DspComplex c_div(DspComplex a, DspComplex b) {
    double d = b.re * b.re + b.im * b.im;
    if (d < 1e-30) return (DspComplex){0.0, 0.0};
    return (DspComplex){(a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d};
}
static double c_abs(DspComplex a) { return hypot(a.re, a.im); }

/* Find all roots of monic polynomial P(z) = z^p + a[0]*z^{p-1} + ... + a[p-1]
 * using Aberth-Ehrlich iteration. */
static void find_poly_roots(const double *a, int p, DspComplex *roots) {
    for (int i = 0; i < p; i++) {
        double ang = 2.0 * M_PI * ((double)i + 0.13) / (double)p;
        roots[i].re = 0.9 * cos(ang);
        roots[i].im = 0.9 * sin(ang);
    }

    for (int iter = 0; iter < 120; iter++) {
        double max_step = 0.0;
        for (int i = 0; i < p; i++) {
            DspComplex z = roots[i];
            DspComplex pz = {1.0, 0.0};
            DspComplex dpz = {0.0, 0.0};
            for (int k = 0; k < p; k++) {
                dpz = c_add(c_mul(dpz, z), pz);
                pz = c_mul(pz, z);
                pz.re += a[k];
            }
            if (c_abs(pz) < 1e-13) continue;
            DspComplex newton = c_div(pz, dpz);

            DspComplex sum = {0.0, 0.0};
            for (int j = 0; j < p; j++) {
                if (j == i) continue;
                DspComplex diff = c_sub(z, roots[j]);
                if (c_abs(diff) > 1e-15) {
                    sum = c_add(sum, c_div((DspComplex){1.0, 0.0}, diff));
                }
            }
            DspComplex denom = c_sub((DspComplex){1.0, 0.0}, c_mul(newton, sum));
            DspComplex step = c_div(newton, denom);
            roots[i] = c_sub(roots[i], step);
            double s = c_abs(step);
            if (s > max_step) max_step = s;
        }
        if (max_step < 1e-11) break;
    }
}

/* Linear-phase sinc lowpass resampler to target_sr (matches Praat's
 * resampling to 2 * max_formant_hz before Burg LPC). */
static double *resample_for_formants(const float *in, size_t in_n, int in_sr,
                                     int out_sr, size_t *out_n_ptr) {
    if (out_sr >= in_sr) {
        double *out = (double *)malloc(in_n * sizeof(double));
        if (!out) return NULL;
        for (size_t i = 0; i < in_n; i++) out[i] = (double)in[i];
        *out_n_ptr = in_n;
        return out;
    }

    double ratio = (double)in_sr / (double)out_sr;
    size_t out_n = (size_t)floor((double)in_n / ratio);
    if (out_n < 16) {
        *out_n_ptr = 0;
        return NULL;
    }
    double *out = (double *)calloc(out_n, sizeof(double));
    if (!out) return NULL;

    double cutoff = 0.45 / ratio;
    int half_win = (int)ceil(12.0 * ratio);
    if (half_win > 96) half_win = 96;

    for (size_t i = 0; i < out_n; i++) {
        double center = (double)i * ratio;
        long c_int = (long)floor(center);
        double acc = 0.0, wsum = 0.0;
        for (int k = -half_win; k <= half_win; k++) {
            long idx = c_int + (long)k;
            if (idx < 0 || (size_t)idx >= in_n) continue;
            double d = (double)idx - center;
            double sinc = (fabs(d) < 1e-9) ? 1.0 : sin(2.0 * M_PI * cutoff * d) / (2.0 * M_PI * cutoff * d);
            double u = d / (double)(half_win + 1);
            /* Blackman window: > -50 dB stopband attenuation (eliminates Nyquist aliasing) */
            double blk = 0.42 + 0.50 * cos(M_PI * u) + 0.08 * cos(2.0 * M_PI * u);
            double w = sinc * blk;
            acc += (double)in[idx] * w;
            wsum += w;
        }
        out[i] = (wsum > 1e-12) ? (acc / wsum) : 0.0;
    }

    *out_n_ptr = out_n;
    return out;
}

/* Extract formants from a single resampled frame with a given LPC order,
 * applying physiological bandwidth filters (Fant 1960, Tables 2.31-1 & 2.34-1). */
static FormantResult extract_formants_frame(const double *buf, size_t win_n, int target_sr,
                                            double max_formant_hz, int order, int num_formants) {
    FormantResult res;
    memset(&res, 0, sizeof(res));
    res.selected_lpc_order = order;
    if (!buf || win_n < 24 || order < 4 || order > 20) return res;
    if ((size_t)order >= win_n - 2) order = (int)win_n - 3;

    double *frame = (double *)malloc(win_n * sizeof(double));
    if (!frame) return res;
    memcpy(frame, buf, win_n * sizeof(double));

    double mean = 0.0;
    for (size_t i = 0; i < win_n; i++) mean += frame[i];
    mean /= (double)win_n;
    for (size_t i = 0; i < win_n; i++) frame[i] -= mean;

    /* Pre-emphasis from 50 Hz (+6 dB/oct compensates net -6 dB/oct source+radiation, Fant 1960) */
    dsp_preemphasis(frame, win_n, target_sr, 50.0);
    dsp_window_gaussian(frame, win_n, exp(-12.0));

    double a[24];
    DspComplex roots[24];
    dsp_burg_lpc(frame, win_n, order, a);
    free(frame);

    find_poly_roots(a, order, roots);

    double cand_f[24];
    double cand_bw[24];
    int cand_n = 0;

    double nyq_lim = 0.48 * (double)target_sr;
    if (max_formant_hz > nyq_lim) max_formant_hz = nyq_lim;

    for (int i = 0; i < order; i++) {
        if (!isfinite(roots[i].re) || !isfinite(roots[i].im) || roots[i].im <= 1e-6) continue;
        double r = c_abs(roots[i]);
        if (!isfinite(r) || r <= 1e-6) continue;
        if (r > 1.0) r = 1.0 / r;
        double ang = atan2(roots[i].im, roots[i].re);
        double freq = ang * (double)target_sr / (2.0 * M_PI);
        double bw = -(double)target_sr / M_PI * log(r);

        if (!isfinite(freq) || !isfinite(bw)) continue;
        /* Physical floor F1 >= 150 Hz (closed-tract wall resonance F1c ~180 Hz, Stevens 1998 Ec. 3.46) */
        if (freq < 150.0 || freq >= (max_formant_hz - 50.0)) continue;
        /* Frequency-dependent physiological bandwidth bounds (Stevens 1998 Table 3.1 & Ec. 3.43; Fant 1960) */
        double bw_min = (freq < 1000.0) ? 20.0 : ((freq < 2200.0) ? 25.0 : 30.0);
        double bw_max = (freq < 1000.0) ? 280.0 : ((freq < 2200.0) ? 340.0 : ((freq < 3500.0) ? 420.0 : 550.0));
        if (bw < bw_min || bw > bw_max) continue;

        cand_f[cand_n] = freq;
        cand_bw[cand_n] = bw;
        cand_n++;
    }

    for (int i = 0; i < cand_n - 1; i++) {
        for (int j = i + 1; j < cand_n; j++) {
            if (cand_f[j] < cand_f[i]) {
                double tf = cand_f[i]; cand_f[i] = cand_f[j]; cand_f[j] = tf;
                double tb = cand_bw[i]; cand_bw[i] = cand_bw[j]; cand_bw[j] = tb;
            }
        }
    }

    int out_c = cand_n < num_formants ? cand_n : num_formants;
    for (int i = 0; i < out_c; i++) {
        res.freq[i] = cand_f[i];
        res.bandwidth[i] = cand_bw[i];
    }
    res.count = out_c;
    return res;
}

/* Multi-order Burg LPC formant extractor:
 * - Evaluates orders p in {10, 12, 14} over the central 60% (20%-80%) of the segment.
 * - Selects p* minimizing RSS = sqrt(sd(F1)^2 + sd(F2)^2 + sd(F3)^2) (Gao et al. 2020).
 * - Aggregates per-formant medians over high-voicing frames (Eide & Gish 1996; Wakita 1977). */
FormantResult dsp_extract_formants_burg(const float *samples, size_t n, int sample_rate,
                                        double max_formant_hz, int num_formants) {
    FormantResult res;
    memset(&res, 0, sizeof(res));
    if (!samples || n < 32 || sample_rate <= 0) return res;
    if (max_formant_hz <= 1000.0) max_formant_hz = 5000.0;
    if (num_formants <= 0 || num_formants > PRON_MAX_FORMANTS) num_formants = 5;

    int target_sr = (int)round(2.0 * max_formant_hz);
    if (target_sr > sample_rate) target_sr = sample_rate;

    size_t rn = 0;
    double *buf = resample_for_formants(samples, n, sample_rate, target_sr, &rn);
    if (!buf || rn < 32) {
        free(buf);
        return res;
    }

    size_t win_n = (size_t)round(0.035 * (double)target_sr);
    if (win_n > rn) win_n = rn;
    if (win_n < 32) win_n = rn;

    /* Central 60% [20%, 80%] frame centers */
    const int MAX_FRAMES = 9;
    size_t c_start = (size_t)floor(0.20 * (double)rn);
    size_t c_end   = (size_t)ceil(0.80 * (double)rn);
    if (c_end <= c_start || rn < win_n + 16) {
        size_t offset = (rn - win_n) / 2;
        res = extract_formants_frame(buf + offset, win_n, target_sr, max_formant_hz, 2 * num_formants, num_formants);
        free(buf);
        return res;
    }

    size_t frame_offsets[9];
    double frame_voicing[9];
    int n_frames = 0;
    for (int f = 0; f < MAX_FRAMES; f++) {
        double frac = (MAX_FRAMES > 1) ? ((double)f / (double)(MAX_FRAMES - 1)) : 0.5;
        size_t center = c_start + (size_t)round(frac * (double)(c_end - c_start));
        size_t off = (center > win_n / 2) ? (center - win_n / 2) : 0;
        if (off + win_n > rn) off = rn - win_n;
        if (n_frames > 0 && off == frame_offsets[n_frames - 1]) continue;
        frame_offsets[n_frames] = off;

        /* Estimate voicing strength on corresponding original audio slice */
        double t_center = (double)(off + win_n / 2) / (double)target_sr;
        size_t orig_win = (size_t)round(0.045 * (double)sample_rate);
        if (orig_win > n) orig_win = n;
        size_t orig_c = (size_t)round(t_center * (double)sample_rate);
        size_t orig_off = (orig_c > orig_win / 2) ? (orig_c - orig_win / 2) : 0;
        if (orig_off + orig_win > n) orig_off = n - orig_win;
        PitchResult pr = dsp_extract_pitch_ac(samples + orig_off, orig_win, sample_rate, 75.0, 500.0);
        frame_voicing[n_frames] = pr.voiced ? pr.voicing_strength : 0.0;
        n_frames++;
    }

    if (n_frames < 2) {
        size_t offset = (rn - win_n) / 2;
        res = extract_formants_frame(buf + offset, win_n, target_sr, max_formant_hz, 2 * num_formants, num_formants);
        free(buf);
        return res;
    }

    /* Count high-voicing frames (pv > 0.65; Eide & Gish 1996 prefer pv > 0.8 when available) */
    int high_v_count = 0;
    for (int f = 0; f < n_frames; f++) {
        if (frame_voicing[f] > 0.65) high_v_count++;
    }
    int use_voicing_gate = (high_v_count >= 3);

    /* Multi-order selection: p in {10, 12, 14} minimizing RSS of (F1, F2, F3) */
    static const int ORDERS[3] = {10, 12, 14};
    double best_rss = 1e18;
    FormantResult best_res;
    memset(&best_res, 0, sizeof(best_res));

    for (int oi = 0; oi < 3; oi++) {
        int ord = ORDERS[oi];
        if ((size_t)ord >= win_n - 4) continue;

        double fvals[PRON_MAX_FORMANTS][9];
        double bvals[PRON_MAX_FORMANTS][9];
        int fcnt[PRON_MAX_FORMANTS] = {0};

        for (int f = 0; f < n_frames; f++) {
            if (use_voicing_gate && frame_voicing[f] <= 0.65) continue;
            FormantResult fr = extract_formants_frame(buf + frame_offsets[f], win_n,
                                                      target_sr, max_formant_hz, ord, num_formants);
            for (int k = 0; k < fr.count && k < num_formants; k++) {
                fvals[k][fcnt[k]] = fr.freq[k];
                bvals[k][fcnt[k]] = fr.bandwidth[k];
                fcnt[k]++;
            }
        }

        if (fcnt[0] < 2 || fcnt[1] < 2) continue;

        double sd1 = stddev_of(fvals[0], fcnt[0]);
        double sd2 = stddev_of(fvals[1], fcnt[1]);
        double sd3 = (fcnt[2] >= 2) ? stddev_of(fvals[2], fcnt[2]) : 250.0;
        /* Slightly penalize missing F3 so orders that capture F1..F3 win cleanly */
        double penalty = (fcnt[2] < 2) ? 150.0 : 0.0;
        double rss = sqrt(sd1 * sd1 + sd2 * sd2 + sd3 * sd3) + penalty;

        if (rss < best_rss) {
            best_rss = rss;
            memset(&best_res, 0, sizeof(best_res));
            best_res.selected_lpc_order = ord;
            int c = 0;
            for (int k = 0; k < num_formants; k++) {
                if (fcnt[k] > 0) {
                    best_res.freq[k] = median_of(fvals[k], fcnt[k]);
                    best_res.bandwidth[k] = median_of(bvals[k], fcnt[k]);
                    c = k + 1;
                } else {
                    break;
                }
            }
            best_res.count = c;
        }
    }

    if (best_res.count == 0) {
        size_t offset = (rn - win_n) / 2;
        best_res = extract_formants_frame(buf + offset, win_n, target_sr, max_formant_hz, 2 * num_formants, num_formants);
    }

    free(buf);
    return best_res;
}

/* Analytic normalized autocorrelation of a Hann window (Boersma 1993, Eq. 8):
 * r_w(tau) = (1 - u)*(2/3 + 1/3*cos(2*pi*u)) + 1/(2*pi)*sin(2*pi*u), where u = tau / T. */
static double hann_window_ac(double u) {
    if (u <= 0.0) return 1.0;
    if (u >= 1.0) return 1e-6;
    double val = (1.0 - u) * (2.0 / 3.0 + (1.0 / 3.0) * cos(2.0 * M_PI * u))
                 + (1.0 / (2.0 * M_PI)) * sin(2.0 * M_PI * u);
    return (val > 1e-4) ? val : 1e-4;
}

typedef struct {
    double f0_hz;    /* 0.0 = unvoiced candidate */
    double strength; /* R_voiced or R_unvoiced (Boersma 1993, Eqs. 23-24) */
} PitchCandidate;

/* Extract up to 4 pitch candidates for a single frame using Boersma (1993) Eqs. 5-9, 23-24:
 * - Window length T >= 3 / min_f0 (minimum 3 periods)
 * - Bias correction r_x(tau) = r_a(tau) / r_w(tau) for tau <= T/2
 * - SilenceThreshold & VoicingThreshold for unvoiced candidate
 * - OctaveCost favoring shorter lags (higher F0) against subharmonic/formant errors. */
static int extract_pitch_candidates_boersma(const float *samples, size_t n, int sample_rate,
                                            double min_f0, double max_f0, double global_peak,
                                            PitchCandidate cands[4]) {
    const double voicing_thresh = 0.42;
    const double silence_thresh = 0.03;
    const double octave_cost    = 0.01;

    cands[0].f0_hz = 0.0;
    cands[0].strength = voicing_thresh + 2.0;
    int n_cands = 1;

    if (!samples || n < 64 || sample_rate <= 0) return n_cands;

    double mean = 0.0;
    for (size_t i = 0; i < n; i++) mean += (double)samples[i];
    mean /= (double)n;

    double local_peak = 0.0;
    double *x = (double *)malloc(n * sizeof(double));
    if (!x) return n_cands;
    for (size_t i = 0; i < n; i++) {
        double v = (double)samples[i] - mean;
        if (fabs(v) > local_peak) local_peak = fabs(v);
        x[i] = v;
    }

    if (global_peak < 1e-9) global_peak = local_peak;
    double rel_peak = (global_peak > 1e-9) ? (local_peak / global_peak) : 0.0;
    double sil_pen = 2.0 - rel_peak / (silence_thresh * (1.0 + voicing_thresh));
    if (sil_pen < 0.0) sil_pen = 0.0;
    cands[0].strength = voicing_thresh + sil_pen; /* Eq. 23 */

    if (local_peak < 1e-6) {
        free(x);
        return n_cands;
    }

    dsp_window_hann(x, n);

    size_t min_lag = (size_t)floor((double)sample_rate / max_f0);
    size_t max_lag = (size_t)ceil((double)sample_rate / min_f0);
    size_t half_n  = n / 2;
    if (min_lag < 2) min_lag = 2;
    if (max_lag > half_n) max_lag = half_n;
    if (max_lag <= min_lag + 2) {
        free(x);
        return n_cands;
    }

    /* Fast FFT autocorrelation (Boersma 1993 Steps 3.5-3.9: zero-pad >= n/2 to pow2) */
    size_t nfft = next_pow2(n + max_lag + 2);
    DspComplex *fft = (DspComplex *)calloc(nfft, sizeof(DspComplex));
    double *rx = (double *)calloc(max_lag + 2, sizeof(double));
    if (!fft || !rx) {
        free(x); free(fft); free(rx);
        return n_cands;
    }

    for (size_t i = 0; i < n; i++) fft[i].re = x[i];
    dsp_fft(fft, nfft, 0);
    for (size_t k = 0; k < nfft; k++) {
        double p = fft[k].re * fft[k].re + fft[k].im * fft[k].im;
        fft[k].re = p;
        fft[k].im = 0.0;
    }
    dsp_fft(fft, nfft, 1);

    double r0 = fft[0].re;
    if (r0 <= 1e-12) {
        free(x); free(fft); free(rx);
        return n_cands;
    }

    for (size_t lag = min_lag - 1; lag <= max_lag + 1; lag++) {
        double ra = fft[lag].re / r0;
        double rw = hann_window_ac((double)lag / (double)(n > 1 ? n - 1 : 1));
        /* Do NOT clamp rx[lag] before local-maximum detection (clamping creates flat plateaus
         * that suppress the true F0 peak!). Clamp peak_val to 1.0 after peak picking. */
        rx[lag] = ra / rw; /* Eq. 9: unbiased autocorrelation */
    }

    /* Collect top-3 local peaks ranked by Boersma Eq. 24 (r_x - OctaveCost * log2(min_f0 * tau)) */
    PitchCandidate voiced_top[3] = {{0, -1e9}, {0, -1e9}, {0, -1e9}};
    for (size_t lag = min_lag; lag <= max_lag; lag++) {
        if (rx[lag] > rx[lag - 1] && rx[lag] >= rx[lag + 1] && rx[lag] > 0.20) {
            double y0 = rx[lag - 1], y1 = rx[lag], y2 = rx[lag + 1];
            double denom = (y0 - 2.0 * y1 + y2);
            double delta = (fabs(denom) > 1e-12) ? 0.5 * (y0 - y2) / denom : 0.0;
            if (delta < -0.5) delta = -0.5;
            if (delta > 0.5) delta = 0.5;
            double exact_lag = (double)lag + delta;
            double peak_val = y1 - 0.25 * (y0 - y2) * delta;
            if (peak_val > 1.0) peak_val = 1.0;

            double tau_sec = exact_lag / (double)sample_rate;
            double f0 = 1.0 / tau_sec;
            if (f0 < min_f0 || f0 > max_f0) continue;

            double r_score = peak_val - octave_cost * log2(min_f0 * tau_sec);
            for (int k = 0; k < 3; k++) {
                if (r_score > voiced_top[k].strength) {
                    for (int m = 2; m > k; m--) voiced_top[m] = voiced_top[m - 1];
                    voiced_top[k].f0_hz = f0;
                    voiced_top[k].strength = r_score;
                    break;
                }
            }
        }
    }

    for (int k = 0; k < 3; k++) {
        if (voiced_top[k].f0_hz > 0.0) {
            cands[n_cands++] = voiced_top[k];
        }
    }

    free(x);
    free(fft);
    free(rx);
    return n_cands;
}

/* Extract pitch F0 via Boersma (1993) unbiased normalized autocorrelation (r_a / r_w) */
PitchResult dsp_extract_pitch_ac(const float *samples, size_t n, int sample_rate,
                                 double min_f0, double max_f0) {
    PitchResult res = {0.0, 0.0, 0};
    if (!samples || n < 64 || sample_rate <= 0) return res;
    if (min_f0 <= 20.0) min_f0 = 75.0;
    if (max_f0 <= min_f0) max_f0 = 500.0;

    /* Boersma (1993) Step 3.1: window >= 3 periods of min_f0 */
    size_t win_n = (size_t)ceil(3.0 * (double)sample_rate / min_f0);
    if (win_n < (size_t)round(0.050 * (double)sample_rate))
        win_n = (size_t)round(0.050 * (double)sample_rate);
    if (win_n > n) win_n = n;
    size_t offset = (n - win_n) / 2;

    double global_peak = 0.0;
    for (size_t i = 0; i < n; i++) {
        double v = fabs((double)samples[i]);
        if (v > global_peak) global_peak = v;
    }

    PitchCandidate cands[4];
    int nc = extract_pitch_candidates_boersma(samples + offset, win_n, sample_rate,
                                              min_f0, max_f0, global_peak, cands);
    int best = 0;
    for (int i = 1; i < nc; i++) {
        if (cands[i].strength > cands[best].strength) best = i;
    }
    if (best > 0 && cands[best].f0_hz > 0.0) {
        res.f0_hz = cands[best].f0_hz;
        double vs = cands[best].strength;
        if (vs < 0.0) vs = 0.0;
        if (vs > 1.0) vs = 1.0;
        res.voicing_strength = vs;
        res.voiced = 1;
    }
    return res;
}

/* Extract time-normalized F0(tau) contour using Boersma (1993) multi-candidate Viterbi DP
 * (Eqs. 23, 24, 26, 27) — robust against octave jumps and Mandarin Tone 3 creaky voice. */
PitchContour dsp_extract_pitch_contour(const float *samples, size_t n, int sample_rate,
                                       double min_f0, double max_f0) {
    PitchContour pc;
    memset(&pc, 0, sizeof(pc));
    if (!samples || n < 64 || sample_rate <= 0) return pc;
    if (min_f0 <= 20.0) min_f0 = 50.0; /* Allow creaky Tone 3 down to 50 Hz (Boersma 1993) */
    if (max_f0 <= min_f0) max_f0 = 500.0;

    size_t win_n = (size_t)ceil(3.0 * (double)sample_rate / min_f0);
    if (win_n > n) win_n = n;

    double global_peak = 0.0;
    for (size_t i = 0; i < n; i++) {
        double v = fabs((double)samples[i]);
        if (v > global_peak) global_peak = v;
    }

    PitchCandidate cands[PRON_CONTOUR_POINTS][4];
    int ncands[PRON_CONTOUR_POINTS];

    for (int i = 0; i < PRON_CONTOUR_POINTS; i++) {
        /* Sample from 10% to 90% to avoid post-stop +10-15% F0 perturbation (Stevens 1998 Sec. 8.4) */
        double frac = 0.10 + 0.80 * ((double)i / (double)(PRON_CONTOUR_POINTS - 1));
        size_t center = (size_t)round(frac * (double)n);
        size_t off = (center > win_n / 2) ? (center - win_n / 2) : 0;
        if (off + win_n > n) off = n - win_n;
        ncands[i] = extract_pitch_candidates_boersma(samples + off, win_n, sample_rate,
                                                     min_f0, max_f0, global_peak, cands[i]);
    }

    /* Viterbi DP (Boersma 1993, Eqs. 26-27) with time-step scaling (0.01 / dt) */
    double dur_sec = (double)n / (double)sample_rate;
    double dt_step = (0.80 * dur_sec) / (double)(PRON_CONTOUR_POINTS - 1);
    double dt_scale = (dt_step > 1e-4) ? (0.01 / dt_step) : 1.0;
    if (dt_scale < 0.25) dt_scale = 0.25;
    if (dt_scale > 3.0)  dt_scale = 3.0;
    const double vuv_cost = 0.18 * dt_scale;
    const double oct_jump_cost = 0.25 * dt_scale;
    double dp[PRON_CONTOUR_POINTS][4];
    int back[PRON_CONTOUR_POINTS][4];

    for (int c = 0; c < ncands[0]; c++) {
        dp[0][c] = -cands[0][c].strength;
        back[0][c] = 0;
    }

    for (int t = 1; t < PRON_CONTOUR_POINTS; t++) {
        for (int c = 0; c < ncands[t]; c++) {
            double best_cost = 1e18;
            int best_prev = 0;
            double f_cur = cands[t][c].f0_hz;
            for (int p = 0; p < ncands[t - 1]; p++) {
                double f_prev = cands[t - 1][p].f0_hz;
                double tcost = 0.0;
                if (f_prev <= 0.0 && f_cur <= 0.0) {
                    tcost = 0.0;
                } else if (f_prev <= 0.0 || f_cur <= 0.0) {
                    tcost = vuv_cost;
                } else {
                    tcost = oct_jump_cost * fabs(log2(f_prev / f_cur));
                }
                double cand_cost = dp[t - 1][p] + tcost - cands[t][c].strength;
                if (cand_cost < best_cost) {
                    best_cost = cand_cost;
                    best_prev = p;
                }
            }
            dp[t][c] = best_cost;
            back[t][c] = best_prev;
        }
    }

    int best_last = 0;
    for (int c = 1; c < ncands[PRON_CONTOUR_POINTS - 1]; c++) {
        if (dp[PRON_CONTOUR_POINTS - 1][c] < dp[PRON_CONTOUR_POINTS - 1][best_last]) {
            best_last = c;
        }
    }

    int path[PRON_CONTOUR_POINTS];
    path[PRON_CONTOUR_POINTS - 1] = best_last;
    for (int t = PRON_CONTOUR_POINTS - 2; t >= 0; t--) {
        path[t] = back[t + 1][path[t + 1]];
    }

    int n_valid = 0;
    for (int i = 0; i < PRON_CONTOUR_POINTS; i++) {
        double f = cands[i][path[i]].f0_hz;
        if (f > 0.0) {
            pc.f0_hz[i] = f;
            pc.voiced[i] = 1;
            n_valid++;
        }
    }
    pc.count_voiced = n_valid;
    return pc;
}

/* Internal VOT estimator also reporting burst sample index for post-VOT locus & burst moments.
 * Uses 40 ms voicing window (3 periods at 75 Hz, Boersma 1993) to support low male voices. */
static double estimate_vot_with_burst(const float *samples, size_t n, int sample_rate,
                                      size_t *out_burst_sample) {
    if (out_burst_sample) *out_burst_sample = 0;
    if (!samples || sample_rate < 1000 || n < (size_t)(sample_rate / 25)) return PRON_VOT_NA;

    size_t step = (size_t)(sample_rate / 500); /* 2 ms */
    if (step < 8) step = 8;
    size_t n_frames = n / step;
    if (n_frames < 5) return PRON_VOT_NA;

    double max_hf = 0.0;
    double max_rms = 0.0;
    double *hf_rms = (double *)calloc(n_frames, sizeof(double));
    double *full_rms = (double *)calloc(n_frames, sizeof(double));
    if (!hf_rms || !full_rms) {
        free(hf_rms); free(full_rms);
        return PRON_VOT_NA;
    }

    for (size_t f = 0; f < n_frames; f++) {
        double s_hf = 0.0, s_full = 0.0;
        for (size_t i = 0; i < step; i++) {
            size_t idx = f * step + i;
            double v = (double)samples[idx];
            double dv = (idx > 0) ? (v - (double)samples[idx - 1]) : 0.0;
            s_full += v * v;
            s_hf += dv * dv;
        }
        full_rms[f] = sqrt(s_full / (double)step);
        hf_rms[f] = sqrt(s_hf / (double)step);
        if (full_rms[f] > max_rms) max_rms = full_rms[f];
        if (hf_rms[f] > max_hf) max_hf = hf_rms[f];
    }

    if (max_hf < 1e-5 || max_rms < 1e-5) {
        free(hf_rms); free(full_rms);
        return PRON_VOT_NA;
    }

    int burst_frame = -1;
    for (size_t f = 0; f < n_frames; f++) {
        if (hf_rms[f] > 0.18 * max_hf) {
            burst_frame = (int)f;
            break;
        }
    }
    if (burst_frame < 0) {
        free(hf_rms); free(full_rms);
        return PRON_VOT_NA;
    }

    size_t win = (size_t)(sample_rate / 25); /* 40 ms (3 periods @ 75 Hz) */
    size_t hop = (size_t)(sample_rate / 200); /* 5 ms */
    if (hop < 1) hop = 1;
    size_t burst_sample = (size_t)burst_frame * step;
    if (out_burst_sample) *out_burst_sample = burst_sample;

    /* Check for voicing lead (negative VOT, e.g. Spanish /b,d,g/) before burst */
    if (burst_sample >= win) {
        for (size_t pos = 0; pos + win <= burst_sample; pos += hop) {
            size_t f_idx = pos / step;
            if (f_idx < n_frames && full_rms[f_idx] > 0.04 * max_rms) {
                PitchResult pr = dsp_extract_pitch_ac(samples + pos, win, sample_rate, 75.0, 400.0);
                if (pr.voiced && pr.voicing_strength > 0.50) {
                    double lead_ms = -((double)(burst_sample - pos) / (double)sample_rate) * 1000.0;
                    free(hf_rms); free(full_rms);
                    return lead_ms;
                }
            }
        }
    }

    /* Positive VOT (voicing lag): scan forward for first audible periodic frame */
    for (size_t pos = burst_sample; pos + win <= n; pos += hop) {
        size_t f_idx = pos / step;
        if (f_idx < n_frames && full_rms[f_idx] < 0.08 * max_rms) continue;
        PitchResult pr = dsp_extract_pitch_ac(samples + pos, win, sample_rate, 75.0, 450.0);
        if (pr.voiced && pr.voicing_strength > 0.45) {
            double vot_sec = (double)(pos - burst_sample) / (double)sample_rate;
            free(hf_rms); free(full_rms);
            return vot_sec * 1000.0;
        }
    }

    free(hf_rms);
    free(full_rms);
    return PRON_VOT_NA;
}

double dsp_estimate_vot_ms(const float *samples, size_t n, int sample_rate) {
    return estimate_vot_with_burst(samples, n, sample_rate, NULL);
}

/* Adaptive RMS Voice Activity Detector: locates the main spoken island in a short recording
 * (e.g. 2-3s calibration or L2 practice take) to auto-select the active utterance. */
int dsp_find_active_segment(const float *samples, size_t n, int sample_rate,
                            double *out_start_sec, double *out_end_sec) {
    if (!samples || n < 64 || sample_rate <= 0 || !out_start_sec || !out_end_sec) return 0;

    size_t step = (size_t)(sample_rate / 100); /* 10 ms frames */
    if (step < 16) step = 16;
    size_t n_frames = n / step;
    if (n_frames < 3) return 0;

    double *rms = (double *)calloc(n_frames, sizeof(double));
    if (!rms) return 0;

    double max_rms = 0.0;
    double min_rms = 1e9;
    for (size_t f = 0; f < n_frames; f++) {
        double s = 0.0;
        for (size_t i = 0; i < step; i++) {
            double v = (double)samples[f * step + i];
            s += v * v;
        }
        rms[f] = sqrt(s / (double)step);
        if (rms[f] > max_rms) max_rms = rms[f];
        if (rms[f] < min_rms) min_rms = rms[f];
    }

    if (max_rms < 1e-4) {
        free(rms);
        return 0;
    }

    /* 3-frame moving average to smooth micro-dips */
    double *sm = (double *)calloc(n_frames, sizeof(double));
    if (!sm) { free(rms); return 0; }
    for (size_t f = 0; f < n_frames; f++) {
        double acc = rms[f];
        int cnt = 1;
        if (f > 0) { acc += rms[f - 1]; cnt++; }
        if (f + 1 < n_frames) { acc += rms[f + 1]; cnt++; }
        sm[f] = acc / (double)cnt;
    }

    /* Adaptive threshold: noise floor + 15% of dynamic range */
    double thresh = min_rms + 0.15 * (max_rms - min_rms);
    if (thresh < 0.08 * max_rms) thresh = 0.08 * max_rms;

    /* Find longest/strongest contiguous active island (bridging <= 40 ms internal dips) */
    size_t best_s = 0, best_e = 0;
    double best_energy = 0.0;
    size_t f = 0;
    while (f < n_frames) {
        if (sm[f] < thresh) { f++; continue; }
        size_t s = f;
        size_t e = f;
        double energy = 0.0;
        size_t gap = 0;
        while (f < n_frames) {
            if (sm[f] >= thresh) {
                energy += sm[f];
                e = f + 1;
                gap = 0;
            } else {
                gap++;
                if (gap > 4) break; /* > 40 ms gap ends island */
            }
            f++;
        }
        if (energy > best_energy) {
            best_energy = energy;
            best_s = s;
            best_e = e;
        }
    }

    free(rms);
    free(sm);

    if (best_e <= best_s) return 0;

    /* Small 15 ms safety pad on both edges without exceeding buffer */
    double t_start = ((double)(best_s * step) / (double)sample_rate) - 0.015;
    double t_end   = ((double)(best_e * step) / (double)sample_rate) + 0.015;
    double dur = (double)n / (double)sample_rate;
    if (t_start < 0.0) t_start = 0.0;
    if (t_end > dur) t_end = dur;
    if (t_end - t_start < 0.03) return 0;

    *out_start_sec = t_start;
    *out_end_sec = t_end;
    return 1;
}

int dsp_find_speech_islands(const float *samples, size_t n, int sample_rate,
                            double *starts_sec, double *ends_sec, int max_islands) {
    if (!samples || n < 64 || sample_rate <= 0 || !starts_sec || !ends_sec || max_islands <= 0) return 0;

    size_t step = (size_t)(sample_rate / 100); /* 10 ms */
    if (step < 16) step = 16;
    size_t n_frames = n / step;
    if (n_frames < 3) return 0;

    double *rms = (double *)calloc(n_frames, sizeof(double));
    double *sm = (double *)calloc(n_frames, sizeof(double));
    if (!rms || !sm) { free(rms); free(sm); return 0; }

    double max_rms = 0.0, min_rms = 1e9;
    for (size_t f = 0; f < n_frames; f++) {
        double s = 0.0;
        for (size_t i = 0; i < step; i++) {
            double v = (double)samples[f * step + i];
            s += v * v;
        }
        rms[f] = sqrt(s / (double)step);
        if (rms[f] > max_rms) max_rms = rms[f];
        if (rms[f] < min_rms) min_rms = rms[f];
    }
    if (max_rms < 1e-4) { free(rms); free(sm); return 0; }

    for (size_t f = 0; f < n_frames; f++) {
        double acc = rms[f];
        int cnt = 1;
        if (f > 0) { acc += rms[f - 1]; cnt++; }
        if (f + 1 < n_frames) { acc += rms[f + 1]; cnt++; }
        sm[f] = acc / (double)cnt;
    }

    double thresh = min_rms + 0.14 * (max_rms - min_rms);
    if (thresh < 0.07 * max_rms) thresh = 0.07 * max_rms;

    double dur = (double)n / (double)sample_rate;
    int count = 0;
    size_t f = 0;
    while (f < n_frames && count < max_islands) {
        if (sm[f] < thresh) { f++; continue; }
        size_t s = f, e = f, gap = 0;
        while (f < n_frames) {
            if (sm[f] >= thresh) { e = f + 1; gap = 0; }
            else { gap++; if (gap > 6) break; /* > 60 ms pause splits islands */ }
            f++;
        }
        double ts = (double)(s * step) / (double)sample_rate - 0.015;
        double te = (double)(e * step) / (double)sample_rate + 0.015;
        if (ts < 0.0) ts = 0.0;
        if (te > dur) te = dur;
        if (te - ts >= 0.04) {
            starts_sec[count] = ts;
            ends_sec[count] = te;
            count++;
        }
    }

    free(rms);
    free(sm);
    return count;
}

void dsp_spectrogram_free(Spectrogram *s) {
    if (!s) return;
    free(s->mag_db);
    memset(s, 0, sizeof(*s));
}

int dsp_compute_spectrogram(const float *samples, size_t total_frames, int sample_rate,
                            double start_sec, double end_sec, double max_freq_hz,
                            int n_cols, Spectrogram *out) {
    if (!samples || total_frames < 64 || sample_rate <= 0 || !out || n_cols < 8) return -1;
    dsp_spectrogram_free(out);

    double dur = (double)total_frames / (double)sample_rate;
    if (start_sec < 0.0) start_sec = 0.0;
    if (end_sec > dur) end_sec = dur;
    if (end_sec <= start_sec + 1e-4) return -1;
    if (max_freq_hz <= 500.0 || max_freq_hz > 0.5 * (double)sample_rate)
        max_freq_hz = 0.5 * (double)sample_rate;

    /* Praat-style wideband spectrogram: 8 ms Gaussian window resolves formants & glottal pulses */
    size_t win_n = (size_t)round(0.008 * (double)sample_rate);
    if (win_n < 32) win_n = 32;
    size_t nfft = next_pow2(win_n < 512 ? 512 : win_n);
    if (nfft < win_n) nfft = next_pow2(win_n);

    double df = (double)sample_rate / (double)nfft;
    int n_bins = (int)floor(max_freq_hz / df) + 1;
    if (n_bins > (int)(nfft / 2)) n_bins = (int)(nfft / 2);
    if (n_bins < 8) return -1;

    float *mag = (float *)calloc((size_t)n_cols * (size_t)n_bins, sizeof(float));
    double *win = (double *)malloc(win_n * sizeof(double));
    DspComplex *fft = (DspComplex *)calloc(nfft, sizeof(DspComplex));
    if (!mag || !win || !fft) {
        free(mag); free(win); free(fft);
        return -1;
    }

    double max_db = -120.0;
    for (int col = 0; col < n_cols; col++) {
        double t = start_sec + ((double)col + 0.5) / (double)n_cols * (end_sec - start_sec);
        long center = (long)round(t * (double)sample_rate);
        long off = center - (long)(win_n / 2);
        for (size_t i = 0; i < win_n; i++) {
            long idx = off + (long)i;
            win[i] = (idx >= 0 && (size_t)idx < total_frames) ? (double)samples[idx] : 0.0;
        }
        dsp_preemphasis(win, win_n, sample_rate, 50.0);
        dsp_window_gaussian(win, win_n, exp(-12.0));

        memset(fft, 0, nfft * sizeof(DspComplex));
        for (size_t i = 0; i < win_n; i++) fft[i].re = win[i];
        dsp_fft(fft, nfft, 0);

        for (int b = 0; b < n_bins; b++) {
            double p = fft[b].re * fft[b].re + fft[b].im * fft[b].im;
            double db = (p > 1e-20) ? (10.0 * log10(p)) : -120.0;
            mag[(size_t)col * (size_t)n_bins + (size_t)b] = (float)db;
            if (db > max_db) max_db = db;
        }
    }

    /* Normalize into [0, 1] over a 55 dB dynamic range below peak; pure silence stays black (0.0) */
    const double dyn_db = 55.0;
    size_t total_cells = (size_t)n_cols * (size_t)n_bins;
    if (max_db <= -119.0) {
        memset(mag, 0, total_cells * sizeof(float));
    } else {
        double floor_db = max_db - dyn_db;
        for (size_t i = 0; i < total_cells; i++) {
            double v = ((double)mag[i] - floor_db) / dyn_db;
            if (v < 0.0) v = 0.0;
            if (v > 1.0) v = 1.0;
            mag[i] = (float)v;
        }
    }

    free(win);
    free(fft);

    out->n_cols = n_cols;
    out->n_bins = n_bins;
    out->start_sec = start_sec;
    out->end_sec = end_sec;
    out->max_freq_hz = max_freq_hz;
    out->mag_db = mag;
    return 0;
}

AcousticAnalysis dsp_analyze_segment(const float *samples, size_t total_frames, int sample_rate,
                                     double start_sec, double end_sec, double max_formant_hz) {
    AcousticAnalysis out;
    memset(&out, 0, sizeof(out));
    out.vot_ms = PRON_VOT_NA;
    if (!samples || total_frames == 0 || sample_rate <= 0) return out;

    if (start_sec < 0.0) start_sec = 0.0;
    if (end_sec <= start_sec) return out;
    size_t s_idx = (size_t)floor(start_sec * (double)sample_rate);
    size_t e_idx = (size_t)ceil(end_sec * (double)sample_rate);
    if (e_idx > total_frames) e_idx = total_frames;
    if (s_idx >= e_idx || (e_idx - s_idx) < 32) return out;

    const float *seg = samples + s_idx;
    size_t len = e_idx - s_idx;
    out.duration_ms = (double)len * 1000.0 / (double)sample_rate;

    /* RMS dB and Zero-Crossing Rate */
    double sum_sq = 0.0;
    size_t zc = 0;
    for (size_t i = 0; i < len; i++) {
        double v = (double)seg[i];
        sum_sq += v * v;
        if (i > 0 && ((seg[i] >= 0.0f && seg[i - 1] < 0.0f) || (seg[i] < 0.0f && seg[i - 1] >= 0.0f))) {
            zc++;
        }
    }
    double rms = sqrt(sum_sq / (double)len);
    out.rms_db = (rms > 1e-10) ? 20.0 * log10(rms) : -100.0;
    out.zcr = (double)zc / (double)len;

    out.formants = dsp_extract_formants_burg(seg, len, sample_rate, max_formant_hz, 5);
    out.moments = dsp_spectral_moments(seg, len, sample_rate, 300.0, 0.48 * (double)sample_rate);
    out.moments_bark = dsp_spectral_moments_bark(seg, len, sample_rate, 300.0, 0.48 * (double)sample_rate);
    out.pitch = dsp_extract_pitch_ac(seg, len, sample_rate, 75.0, 500.0);
    /* Allow 50 Hz floor for Mandarin Tone 3 creaky voice (Boersma 1993) */
    out.pitch_contour = dsp_extract_pitch_contour(seg, len, sample_rate, 50.0, 500.0);

    size_t burst_sample = 0;
    out.vot_ms = estimate_vot_with_burst(seg, len, sample_rate, &burst_sample);

    /* Diphthong onset (+20 ms) and offset (-20 ms) formants (Patzold & Simpson 1997) */
    size_t win_40ms = (size_t)round(0.040 * (double)sample_rate);
    if (len >= win_40ms * 2) {
        out.formants_onset = dsp_extract_formants_burg(seg, win_40ms, sample_rate, max_formant_hz, 4);
        out.formants_offset = dsp_extract_formants_burg(seg + (len - win_40ms), win_40ms, sample_rate, max_formant_hz, 4);
    } else {
        out.formants_onset = out.formants;
        out.formants_offset = out.formants;
    }

    /* VISC 20% and 80% formant slices (Strange & Bohn 1998; Hillenbrand et al. 1995) */
    if (len >= win_40ms * 2) {
        size_t c20 = (size_t)round(0.20 * (double)len);
        size_t c80 = (size_t)round(0.80 * (double)len);
        size_t s20 = (c20 > win_40ms / 2) ? (c20 - win_40ms / 2) : 0;
        size_t s80 = (c80 > win_40ms / 2) ? (c80 - win_40ms / 2) : 0;
        if (s20 + win_40ms > len) s20 = len - win_40ms;
        if (s80 + win_40ms > len) s80 = len - win_40ms;
        out.formants_20 = dsp_extract_formants_burg(seg + s20, win_40ms, sample_rate, max_formant_hz, 4);
        out.formants_80 = dsp_extract_formants_burg(seg + s80, win_40ms, sample_rate, max_formant_hz, 4);
    } else {
        out.formants_20 = out.formants;
        out.formants_80 = out.formants;
    }

    /* Post-burst stop moments (Forrest 1988) & F2 onset at first glottal pulse post-VOT (Sussman 1993) */
    if (out.vot_ms > (PRON_VOT_NA + 10.0) && burst_sample < len) {
        out.burst_moments = dsp_stop_burst_moments(seg + burst_sample, len - burst_sample, sample_rate);
        if (out.vot_ms >= 0.0) {
            size_t onset_idx = burst_sample + (size_t)round((out.vot_ms / 1000.0) * (double)sample_rate);
            size_t win_25ms = (size_t)round(0.025 * (double)sample_rate);
            if (onset_idx + win_25ms <= len) {
                FormantResult fr_on = dsp_extract_formants_burg(seg + onset_idx, win_25ms, sample_rate, max_formant_hz, 4);
                if (fr_on.count >= 2) out.f2_onset_hz = fr_on.freq[1];
            }
        }
    }

    return out;
}
