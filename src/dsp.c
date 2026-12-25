#include "dsp.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static size_t next_pow2(size_t n) {
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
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

SpectralMoments dsp_spectral_moments(const float *samples, size_t n, int sample_rate,
                                     double min_hz, double max_hz) {
    SpectralMoments res = {0.0, 0.0, 0.0, 0.0};
    if (!samples || n < 16 || sample_rate <= 0) return res;

    size_t nfft = next_pow2(n < 256 ? 256 : n);
    if (nfft > 65536) nfft = 65536;
    size_t use_n = n < nfft ? n : nfft;

    double *win = (double *)calloc(use_n, sizeof(double));
    DspComplex *fft = (DspComplex *)calloc(nfft, sizeof(DspComplex));
    if (!win || !fft) {
        free(win);
        free(fft);
        return res;
    }

    double mean = 0.0;
    for (size_t i = 0; i < use_n; i++) mean += (double)samples[i];
    mean /= (double)use_n;
    for (size_t i = 0; i < use_n; i++) win[i] = (double)samples[i] - mean;
    dsp_window_hann(win, use_n);
    for (size_t i = 0; i < use_n; i++) {
        fft[i].re = win[i];
        fft[i].im = 0.0;
    }
    dsp_fft(fft, nfft, 0);

    size_t half = nfft / 2;
    double df = (double)sample_rate / (double)nfft;
    if (max_hz <= 0.0 || max_hz > 0.5 * sample_rate) max_hz = 0.5 * sample_rate;
    if (min_hz < 0.0) min_hz = 0.0;

    double total_p = 0.0;
    double m1 = 0.0;
    for (size_t k = 1; k <= half; k++) {
        double f = (double)k * df;
        if (f < min_hz || f > max_hz) continue;
        double p = fft[k].re * fft[k].re + fft[k].im * fft[k].im;
        total_p += p;
        m1 += f * p;
    }

    if (total_p > 1e-20) {
        m1 /= total_p;
        double m2 = 0.0, m3 = 0.0, m4 = 0.0;
        for (size_t k = 1; k <= half; k++) {
            double f = (double)k * df;
            if (f < min_hz || f > max_hz) continue;
            double p = (fft[k].re * fft[k].re + fft[k].im * fft[k].im) / total_p;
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

    free(win);
    free(fft);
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
    /* Initial guesses on a circle of radius 0.9 with asymmetric phase offset */
    for (int i = 0; i < p; i++) {
        double ang = 2.0 * M_PI * ((double)i + 0.13) / (double)p;
        roots[i].re = 0.9 * cos(ang);
        roots[i].im = 0.9 * sin(ang);
    }

    for (int iter = 0; iter < 120; iter++) {
        double max_step = 0.0;
        for (int i = 0; i < p; i++) {
            DspComplex z = roots[i];
            /* Horner evaluation of P(z) and P'(z) */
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

/* Simple linear-phase sinc lowpass resampler to target_sr (matches Praat's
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

    double cutoff = 0.48 / ratio; /* normalized to in_sr */
    int half_win = (int)ceil(8.0 * ratio);
    if (half_win > 64) half_win = 64;

    for (size_t i = 0; i < out_n; i++) {
        double center = (double)i * ratio;
        int c_int = (int)floor(center);
        double acc = 0.0, wsum = 0.0;
        for (int k = -half_win; k <= half_win; k++) {
            int idx = c_int + k;
            if (idx < 0 || (size_t)idx >= in_n) continue;
            double d = (double)idx - center;
            double sinc = (fabs(d) < 1e-9) ? 1.0 : sin(2.0 * M_PI * cutoff * d) / (2.0 * M_PI * cutoff * d);
            double hann = 0.5 * (1.0 + cos(M_PI * d / (double)(half_win + 1)));
            double w = sinc * hann;
            acc += (double)in[idx] * w;
            wsum += w;
        }
        out[i] = (wsum > 1e-12) ? (acc / wsum) : 0.0;
    }

    *out_n_ptr = out_n;
    return out;
}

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

    /* Take a central 40 ms analysis window (or full segment if shorter) */
    size_t win_n = (size_t)round(0.040 * (double)target_sr);
    if (win_n > rn) win_n = rn;
    if (win_n < 32) win_n = rn;
    size_t offset = (rn - win_n) / 2;

    double *frame = (double *)malloc(win_n * sizeof(double));
    if (!frame) {
        free(buf);
        return res;
    }
    memcpy(frame, buf + offset, win_n * sizeof(double));
    free(buf);

    /* Remove DC, pre-emphasis from 50 Hz, Gaussian window (Praat standard) */
    double mean = 0.0;
    for (size_t i = 0; i < win_n; i++) mean += frame[i];
    mean /= (double)win_n;
    for (size_t i = 0; i < win_n; i++) frame[i] -= mean;

    dsp_preemphasis(frame, win_n, target_sr, 50.0);
    dsp_window_gaussian(frame, win_n, exp(-12.0));

    int order = 2 * num_formants;
    if ((size_t)order >= win_n - 2) order = (int)win_n - 3;
    if (order < 4) {
        free(frame);
        return res;
    }

    double a[2 * PRON_MAX_FORMANTS + 2];
    DspComplex roots[2 * PRON_MAX_FORMANTS + 2];
    dsp_burg_lpc(frame, win_n, order, a);
    free(frame);

    find_poly_roots(a, order, roots);

    /* Extract candidate formants from complex conjugate pairs in upper half-plane */
    double cand_f[2 * PRON_MAX_FORMANTS];
    double cand_bw[2 * PRON_MAX_FORMANTS];
    int cand_n = 0;

    for (int i = 0; i < order; i++) {
        if (roots[i].im <= 1e-6) continue;
        double r = c_abs(roots[i]);
        if (r <= 1e-6) continue;
        /* Reflect unstable poles inside unit circle (Praat convention) */
        if (r > 1.0) r = 1.0 / r;
        double ang = atan2(roots[i].im, roots[i].re);
        double freq = ang * (double)target_sr / (2.0 * M_PI);
        double bw = -(double)target_sr / M_PI * log(r);

        if (freq > 90.0 && freq < (max_formant_hz - 50.0) && bw > 0.0 && bw < 700.0) {
            cand_f[cand_n] = freq;
            cand_bw[cand_n] = bw;
            cand_n++;
        }
    }

    /* Sort candidates ascending by frequency */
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

PitchResult dsp_extract_pitch_ac(const float *samples, size_t n, int sample_rate,
                                 double min_f0, double max_f0) {
    PitchResult res = {0.0, 0.0, 0};
    if (!samples || n < 64 || sample_rate <= 0) return res;
    if (min_f0 <= 20.0) min_f0 = 75.0;
    if (max_f0 <= min_f0) max_f0 = 500.0;

    /* Analyze central 60 ms window if segment is longer */
    size_t win_n = (size_t)round(0.060 * (double)sample_rate);
    if (win_n > n) win_n = n;
    size_t offset = (n - win_n) / 2;

    size_t min_lag = (size_t)floor((double)sample_rate / max_f0);
    size_t max_lag = (size_t)ceil((double)sample_rate / min_f0);
    if (min_lag < 2) min_lag = 2;
    if (max_lag >= win_n - 2) max_lag = win_n - 3;
    if (max_lag <= min_lag) return res;

    double *x = (double *)malloc(win_n * sizeof(double));
    double *ac = (double *)calloc(max_lag + 2, sizeof(double));
    if (!x || !ac) {
        free(x); free(ac);
        return res;
    }

    double mean = 0.0;
    for (size_t i = 0; i < win_n; i++) mean += (double)samples[offset + i];
    mean /= (double)win_n;
    for (size_t i = 0; i < win_n; i++) x[i] = (double)samples[offset + i] - mean;
    dsp_window_hann(x, win_n);

    double r0 = 0.0;
    for (size_t i = 0; i < win_n; i++) r0 += x[i] * x[i];
    if (r0 <= 1e-12) {
        free(x); free(ac);
        return res;
    }

    /* Normalized autocorrelation (divided by window autocorrelation for unbiasedness) */
    size_t best_lag = 0;
    double best_val = -1.0;
    for (size_t lag = min_lag; lag <= max_lag; lag++) {
        double sum = 0.0;
        for (size_t i = 0; i + lag < win_n; i++) {
            sum += x[i] * x[i + lag];
        }
        double norm = sum / r0;
        ac[lag] = norm;
        if (norm > best_val) {
            best_val = norm;
            best_lag = lag;
        }
    }

    if (best_lag > min_lag && best_lag < max_lag && best_val > 0.35) {
        /* Parabolic interpolation around peak */
        double y0 = ac[best_lag - 1];
        double y1 = ac[best_lag];
        double y2 = ac[best_lag + 1];
        double denom = (y0 - 2.0 * y1 + y2);
        double delta = (fabs(denom) > 1e-12) ? 0.5 * (y0 - y2) / denom : 0.0;
        if (delta < -0.5) delta = -0.5;
        if (delta > 0.5) delta = 0.5;
        double exact_lag = (double)best_lag + delta;
        res.f0_hz = (double)sample_rate / exact_lag;
        res.voicing_strength = best_val;
        res.voiced = 1;
    }

    free(x);
    free(ac);
    return res;
}

double dsp_estimate_vot_ms(const float *samples, size_t n, int sample_rate) {
    if (!samples || n < (size_t)(sample_rate / 25) || sample_rate <= 0) return -1.0;

    /* Find burst onset: first 2 ms frame exceeding 15% of peak RMS */
    size_t step = (size_t)(sample_rate / 500); /* 2 ms */
    if (step < 8) step = 8;
    size_t n_frames = n / step;
    if (n_frames < 5) return -1.0;

    double max_rms = 0.0;
    double *rms = (double *)calloc(n_frames, sizeof(double));
    if (!rms) return -1.0;

    for (size_t f = 0; f < n_frames; f++) {
        double s = 0.0;
        for (size_t i = 0; i < step; i++) {
            double v = (double)samples[f * step + i];
            s += v * v;
        }
        rms[f] = sqrt(s / (double)step);
        if (rms[f] > max_rms) max_rms = rms[f];
    }

    if (max_rms < 1e-5) {
        free(rms);
        return -1.0;
    }

    int burst_frame = -1;
    for (size_t f = 0; f < n_frames; f++) {
        if (rms[f] > 0.15 * max_rms) {
            burst_frame = (int)f;
            break;
        }
    }
    free(rms);
    if (burst_frame < 0) return -1.0;

    /* Scan forward from burst in 5 ms steps for first periodic voiced window (20 ms) */
    size_t win = (size_t)(sample_rate / 50); /* 20 ms */
    size_t hop = (size_t)(sample_rate / 200); /* 5 ms */
    size_t burst_sample = (size_t)burst_frame * step;

    for (size_t pos = burst_sample; pos + win <= n; pos += hop) {
        PitchResult pr = dsp_extract_pitch_ac(samples + pos, win, sample_rate, 75.0, 450.0);
        if (pr.voiced && pr.voicing_strength > 0.45) {
            double vot_sec = (double)(pos - burst_sample) / (double)sample_rate;
            return vot_sec * 1000.0;
        }
    }
    return -1.0;
}

AcousticAnalysis dsp_analyze_segment(const float *samples, size_t total_frames, int sample_rate,
                                     double start_sec, double end_sec, double max_formant_hz) {
    AcousticAnalysis out;
    memset(&out, 0, sizeof(out));
    out.vot_ms = -1.0;
    if (!samples || total_frames == 0 || sample_rate <= 0) return out;

    if (start_sec < 0.0) start_sec = 0.0;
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
    out.pitch = dsp_extract_pitch_ac(seg, len, sample_rate, 75.0, 500.0);
    out.vot_ms = dsp_estimate_vot_ms(seg, len, sample_rate);

    return out;
}
