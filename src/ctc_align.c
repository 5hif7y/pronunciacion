#include "ctc_align.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Pure C11 port of refs/ctc-forced-aligner/ctc_forced_aligner/forced_align_impl.cpp */

static inline int bit_get(const uint8_t *arr, size_t idx) {
    return (arr[idx >> 3] >> (idx & 7)) & 1;
}

static inline void bit_set(uint8_t *arr, size_t idx) {
    arr[idx >> 3] |= (uint8_t)(1u << (idx & 7));
}

int ctc_forced_align(const float *log_probs, int T, int V,
                     const int32_t *targets, int L,
                     int32_t blank, int32_t *out_paths) {
    if (!log_probs || !targets || !out_paths || T <= 0 || V <= 0 || L <= 0) {
        return -1;
    }
    if (blank < 0 || blank >= V) return -1;
    for (int i = 0; i < L; i++) {
        if (targets[i] < 0 || targets[i] >= V) return -1;
    }

    int R = 0;
    for (int i = 1; i < L; i++) {
        if (targets[i] == targets[i - 1]) R++;
    }
    if (T < L + R) return -2; /* targets length too long for CTC */

    const int S = 2 * L + 1;
    const float kNegInf = -INFINITY;

    float *alphas = (float *)malloc((size_t)(2 * S) * sizeof(float));
    size_t *bp_offset = (size_t *)calloc((size_t)(T > 1 ? T - 1 : 1), sizeof(size_t));
    size_t *bp_seek = (size_t *)calloc((size_t)(T > 1 ? T - 1 : 1), sizeof(size_t));

    /* Safe upper bound on total backpointer entries */
    size_t max_bp = (size_t)(S + 1) * (size_t)(T > L ? (T - L + 1) : 1) + (size_t)S;
    size_t bp_bytes = (max_bp + 7) / 8;
    uint8_t *bp_bit0 = (uint8_t *)calloc(bp_bytes, 1);
    uint8_t *bp_bit1 = (uint8_t *)calloc(bp_bytes, 1);

    if (!alphas || !bp_offset || !bp_seek || !bp_bit0 || !bp_bit1) {
        free(alphas); free(bp_offset); free(bp_seek); free(bp_bit0); free(bp_bit1);
        return -3;
    }

    for (int i = 0; i < 2 * S; i++) alphas[i] = kNegInf;

    int start = (T - (L + R) > 0) ? 0 : 1;
    int end = (S == 1) ? 1 : 2;
    for (int i = start; i < end; i++) {
        int32_t lbl = (i % 2 == 0) ? blank : targets[i / 2];
        alphas[i] = log_probs[lbl];
    }

    size_t seek = 0;
    for (int t = 1; t < T; t++) {
        if (T - t <= L + R) {
            if ((start % 2 == 1) && (start / 2 + 1 < L) &&
                targets[start / 2] != targets[start / 2 + 1]) {
                start += 1;
            }
            start += 1;
        }
        if (t <= L + R) {
            if ((end % 2 == 0) && (end < 2 * L) &&
                targets[end / 2 - 1] != targets[end / 2]) {
                end += 1;
            }
            end += 1;
        }

        int start_loop = start;
        int cur_off = (t % 2) * S;
        int prev_off = ((t - 1) % 2) * S;
        for (int i = 0; i < S; i++) alphas[cur_off + i] = kNegInf;

        bp_seek[t - 1] = seek;
        bp_offset[t - 1] = (size_t)start;

        if (start == 0) {
            alphas[cur_off] = alphas[prev_off] + log_probs[(size_t)t * (size_t)V + (size_t)blank];
            start_loop += 1;
            seek += 1;
        }

        for (int i = start_loop; i < end; i++) {
            float x0 = alphas[prev_off + i];
            float x1 = alphas[prev_off + i - 1];
            float x2 = kNegInf;
            int32_t lbl = (i % 2 == 0) ? blank : targets[i / 2];

            if ((i % 2 != 0) && (i != 1) && (targets[i / 2] != targets[i / 2 - 1])) {
                x2 = alphas[prev_off + i - 2];
            }

            float best = x0;
            size_t bp_idx = seek + (size_t)(i - start_loop);
            if (x2 >= x1 && x2 > x0) {
                best = x2;
                bit_set(bp_bit1, bp_idx);
            } else if (x1 > x0) {
                best = x1;
                bit_set(bp_bit0, bp_idx);
            }
            alphas[cur_off + i] = best + log_probs[(size_t)t * (size_t)V + (size_t)lbl];
        }
        seek += (size_t)(end - start_loop);
    }

    int last_off = ((T - 1) % 2) * S;
    int ltr_idx = (S >= 2 && alphas[last_off + S - 1] > alphas[last_off + S - 2]) ? (S - 1) : (S - 2);
    if (ltr_idx < 0) ltr_idx = 0;

    for (int t = T - 1; t >= 0; t--) {
        int32_t lbl = (ltr_idx % 2 == 0) ? blank : targets[ltr_idx / 2];
        out_paths[t] = lbl;
        if (t == 0) break;

        if ((size_t)ltr_idx < bp_offset[t - 1]) break;
        size_t idx = bp_seek[t - 1] + ((size_t)ltr_idx - bp_offset[t - 1]);
        if (idx >= max_bp) break;
        int step = (bit_get(bp_bit1, idx) << 1) | bit_get(bp_bit0, idx);
        ltr_idx -= step;
        if (ltr_idx < 0) ltr_idx = 0;
    }

    free(alphas);
    free(bp_offset);
    free(bp_seek);
    free(bp_bit0);
    free(bp_bit1);
    return 0;
}

int ctc_merge_spans(const int32_t *paths, const float *log_probs, int T, int V,
                    int32_t blank, CtcSpan *out_spans, int max_spans) {
    if (!paths || !out_spans || T <= 0 || max_spans <= 0) return 0;
    int count = 0;
    int i = 0;
    while (i < T && count < max_spans) {
        int32_t tok = paths[i];
        int j = i + 1;
        while (j < T && paths[j] == tok) j++;
        if (tok != blank) {
            float sum = 0.0f;
            if (log_probs && V > 0 && tok >= 0 && tok < V) {
                for (int k = i; k < j; k++) sum += log_probs[(size_t)k * (size_t)V + (size_t)tok];
            }
            out_spans[count].token_id = tok;
            out_spans[count].start_frame = i;
            out_spans[count].end_frame = j;
            out_spans[count].score = (j > i) ? expf(sum / (float)(j - i)) : 0.0f;
            count++;
        }
        i = j;
    }
    return count;
}

int ctc_align_words_from_posteriors(const float *log_probs, int T, int V,
                                    const int32_t *targets, const int *word_token_counts,
                                    int word_count, int32_t blank,
                                    double frame_hop_sec, double audio_duration,
                                    AlignWord *words) {
    if (!log_probs || !targets || !word_token_counts || !words ||
        T <= 0 || V <= 0 || word_count <= 0 || frame_hop_sec <= 0.0) {
        return 0;
    }

    int total_L = 0;
    for (int w = 0; w < word_count; w++) {
        if (word_token_counts[w] < 0) return 0;
        total_L += word_token_counts[w];
    }
    if (total_L <= 0) return 0;

    int32_t *paths = (int32_t *)calloc((size_t)T, sizeof(int32_t));
    CtcSpan *spans = (CtcSpan *)calloc((size_t)(total_L + 4), sizeof(CtcSpan));
    if (!paths || !spans) {
        free(paths); free(spans);
        return 0;
    }

    if (ctc_forced_align(log_probs, T, V, targets, total_L, blank, paths) != 0) {
        free(paths); free(spans);
        return 0;
    }

    int n_spans = ctc_merge_spans(paths, log_probs, T, V, blank, spans, total_L + 4);
    free(paths);

    if (n_spans < total_L) {
        free(spans);
        return 0;
    }

    int s_idx = 0;
    int aligned = 0;
    for (int w = 0; w < word_count; w++) {
        int cnt = word_token_counts[w];
        if (cnt <= 0 || s_idx + cnt > n_spans) {
            words[w].has_time = 0;
            continue;
        }
        int f_start = spans[s_idx].start_frame;
        int f_end   = spans[s_idx + cnt - 1].end_frame;
        double ts = (double)f_start * frame_hop_sec;
        double te = (double)f_end * frame_hop_sec;
        if (te <= ts) te = ts + frame_hop_sec;
        if (audio_duration > 0.0) {
            if (ts < 0.0) ts = 0.0;
            if (te > audio_duration) te = audio_duration;
            if (ts >= te) ts = fmax(0.0, te - frame_hop_sec);
        }
        words[w].has_time = 1;
        words[w].start_time = ts;
        words[w].end_time = te;
        aligned++;
        s_idx += cnt;
    }

    free(spans);
    return aligned;
}

/* Map a word's text/IPA into a compact sequence of broad acoustic classes (1..4 tokens per word) */
static int word_to_broad_classes(const AlignWord *w, int32_t *out_toks, int max_toks) {
    if (!w || !out_toks || max_toks <= 0) return 0;
    const char *src = (w->ipa[0] != '\0') ? w->ipa : w->text;
    int n = 0;
    size_t len = strlen(src);

    for (size_t i = 0; i < len && n < max_toks; i++) {
        unsigned char c = (unsigned char)src[i];
        int32_t cls = -1;

        /* Skip punctuation & whitespace */
        if (c <= ' ' || c == '/' || c == '[' || c == ']' || c == '.' || c == ',' ||
            c == '!' || c == '?' || c == ';' || c == ':' || c == '-' || (c >= '0' && c <= '9')) {
            continue;
        }

        /* Handle common UTF-8 IPA / umlaut / Pinyin accented vowels & fricatives */
        if (c >= 0x80) {
            if (i + 1 < len) {
                unsigned char c2 = (unsigned char)src[i + 1];
                /* ç (C3 A7) or ɕ (C9 95) -> high fricative */
                if ((c == 0xC3 && c2 == 0xA7) || (c == 0xC9 && c2 == 0x95)) {
                    cls = CTC_CLASS_FRIC_HI;
                }
                /* ʂ (CA 82) or ʃ (CA 83) -> low fricative */
                else if (c == 0xCA && (c2 == 0x82 || c2 == 0x83)) {
                    cls = CTC_CLASS_FRIC_LO;
                }
                /* Most other multibyte Latin/Pinyin/IPA letters in our domain are vowels (ü,ö,ä,ā..ǜ,ɤ,ə,ø,œ,ɪ,ʏ,ʊ,ɛ,ɔ,ɐ) */
                else {
                    cls = CTC_CLASS_VOWEL;
                }
            }
            while (i + 1 < len && (((unsigned char)src[i + 1] & 0xC0u) == 0x80u)) i++;
        } else {
            char lc = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : (char)c;
            if (lc == 's' && i + 1 < len && (src[i + 1] == 'h' || src[i + 1] == 'H')) {
                cls = CTC_CLASS_FRIC_LO;
                i++;
            } else if (lc == 'c' && i + 1 < len && (src[i + 1] == 'h' || src[i + 1] == 'H')) {
                cls = (i > 0 && (src[i - 1] == 'a' || src[i - 1] == 'o' || src[i - 1] == 'u'))
                          ? CTC_CLASS_FRIC_LO : CTC_CLASS_FRIC_HI;
                i++;
            } else if (lc == 'a' || lc == 'e' || lc == 'i' || lc == 'o' || lc == 'u' || lc == 'y') {
                cls = CTC_CLASS_VOWEL;
            } else if (lc == 's' || lc == 'z' || lc == 'x' || lc == 'c') {
                cls = CTC_CLASS_FRIC_HI;
            } else if (lc == 'f' || lc == 'h' || lc == 'v') {
                cls = CTC_CLASS_FRIC_LO;
            } else {
                cls = CTC_CLASS_STOP_SON;
            }
        }

        if (cls > 0 && (n == 0 || out_toks[n - 1] != cls)) {
            out_toks[n++] = cls;
        }
    }

    if (n == 0) out_toks[n++] = CTC_CLASS_VOWEL;
    return n;
}

int ctc_align_words_acoustic(const float *samples, size_t num_frames, int sample_rate,
                             AlignWord *words, int word_count) {
    if (!samples || num_frames < 160 || sample_rate <= 0 || !words || word_count <= 0) {
        return 0;
    }

    const double hop_sec = 0.020; /* 20 ms frame hop (matches wav2vec2/MMS 50 Hz frame rate) */
    const double win_sec = 0.030;
    size_t hop_n = (size_t)round(hop_sec * (double)sample_rate);
    size_t win_n = (size_t)round(win_sec * (double)sample_rate);
    if (hop_n < 32) hop_n = 32;
    if (win_n < hop_n) win_n = hop_n;
    if (num_frames < win_n) return 0;

    int T = (int)((num_frames - win_n) / hop_n) + 1;
    if (T < word_count * 2) return 0;

    /* Build target token sequence (cap per-word tokens if audio is short) */
    int max_per_word = (T >= word_count * 8) ? 4 : ((T >= word_count * 4) ? 2 : 1);
    int32_t *targets = (int32_t *)calloc((size_t)(word_count * max_per_word + 4), sizeof(int32_t));
    int *w_counts = (int *)calloc((size_t)word_count, sizeof(int));
    if (!targets || !w_counts) {
        free(targets); free(w_counts);
        return 0;
    }

    int total_L = 0;
    for (int w = 0; w < word_count; w++) {
        int c = word_to_broad_classes(&words[w], targets + total_L, max_per_word);
        w_counts[w] = c;
        total_L += c;
    }

    /* Check CTC feasibility T >= L + R; if tight, fall back to 1 VOWEL token per word */
    int R = 0;
    for (int i = 1; i < total_L; i++) if (targets[i] == targets[i - 1]) R++;
    if (T < total_L + R) {
        total_L = 0;
        for (int w = 0; w < word_count; w++) {
            targets[total_L++] = CTC_CLASS_VOWEL;
            w_counts[w] = 1;
        }
    }

    /* Compute frame-level acoustic features & log-softmax over CTC_CLASS_COUNT */
    float *rms_arr = (float *)calloc((size_t)T, sizeof(float));
    float *zcr_arr = (float *)calloc((size_t)T, sizeof(float));
    float *r1_arr  = (float *)calloc((size_t)T, sizeof(float));
    float *hf_arr  = (float *)calloc((size_t)T, sizeof(float));
    float *log_probs = (float *)calloc((size_t)T * (size_t)CTC_CLASS_COUNT, sizeof(float));
    if (!rms_arr || !zcr_arr || !r1_arr || !hf_arr || !log_probs) {
        free(targets); free(w_counts); free(rms_arr); free(zcr_arr); free(r1_arr); free(hf_arr); free(log_probs);
        return 0;
    }

    float max_rms = 1e-6f;
    for (int t = 0; t < T; t++) {
        const float *seg = samples + (size_t)t * hop_n;
        double e = 0.0, r1_num = 0.0, diff_e = 0.0;
        size_t zc = 0;
        for (size_t i = 0; i < win_n; i++) {
            double v = (double)seg[i];
            e += v * v;
            if (i > 0) {
                double vp = (double)seg[i - 1];
                r1_num += v * vp;
                double d = v - vp;
                diff_e += d * d;
                if ((v >= 0.0 && vp < 0.0) || (v < 0.0 && vp >= 0.0)) zc++;
            }
        }
        float rms = (float)sqrt(e / (double)win_n);
        if (rms > max_rms) max_rms = rms;
        rms_arr[t] = rms;
        zcr_arr[t] = (float)zc / (float)win_n;
        r1_arr[t]  = (e > 1e-12) ? (float)(r1_num / e) : 0.0f;
        /* Normalized first-difference energy ratio (~0 for low-freq vowels, ~2-4 for high-freq fricatives) */
        hf_arr[t]  = (e > 1e-12) ? (float)(diff_e / e) : 0.0f;
    }

    for (int t = 0; t < T; t++) {
        float rel = rms_arr[t] / max_rms;
        float zcr = zcr_arr[t];
        float r1  = r1_arr[t];
        float hf  = hf_arr[t];

        /* Unnormalized class logits */
        float logits[CTC_CLASS_COUNT];
        logits[CTC_CLASS_BLANK]    = (rel < 0.08f) ? 3.5f : (rel < 0.16f ? 1.0f : -1.5f);
        logits[CTC_CLASS_VOWEL]    = (rel >= 0.12f ? 1.5f : -1.5f) + 2.2f * r1 - 4.0f * zcr;
        logits[CTC_CLASS_FRIC_HI]  = (rel >= 0.05f ? 0.6f : -2.0f) + 4.5f * zcr + 1.2f * hf - 2.0f * r1;
        logits[CTC_CLASS_FRIC_LO]  = (rel >= 0.05f ? 0.6f : -2.0f) + 3.0f * zcr + 0.3f * hf - 1.5f * r1;
        logits[CTC_CLASS_STOP_SON] = (rel >= 0.08f ? 0.8f : -1.2f) + 0.6f * r1 - 1.2f * zcr;

        float m = logits[0];
        for (int c = 1; c < CTC_CLASS_COUNT; c++) if (logits[c] > m) m = logits[c];
        float sum_exp = 0.0f;
        for (int c = 0; c < CTC_CLASS_COUNT; c++) sum_exp += expf(logits[c] - m);
        float lse = m + logf(sum_exp);
        for (int c = 0; c < CTC_CLASS_COUNT; c++) {
            log_probs[(size_t)t * (size_t)CTC_CLASS_COUNT + (size_t)c] = logits[c] - lse;
        }
    }

    double dur = (double)num_frames / (double)sample_rate;
    int aligned = ctc_align_words_from_posteriors(log_probs, T, CTC_CLASS_COUNT,
                                                  targets, w_counts, word_count,
                                                  CTC_CLASS_BLANK, hop_sec, dur, words);

    free(targets);
    free(w_counts);
    free(rms_arr);
    free(zcr_arr);
    free(r1_arr);
    free(hf_arr);
    free(log_probs);
    return aligned;
}

int ctc_load_posteriors_bin(const char *path, float **out_log_probs,
                            int *out_T, int *out_V, int32_t *out_blank, double *out_hop_sec) {
    if (!path || !out_log_probs || !out_T || !out_V || !out_blank || !out_hop_sec) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    int32_t hdr[4] = {0};
    float hop = 0.0f;
    if (fread(hdr, sizeof(int32_t), 4, f) != 4 || fread(&hop, sizeof(float), 1, f) != 1) {
        fclose(f);
        return -1;
    }
    if (hdr[0] != 0x50435443 || hdr[1] <= 0 || hdr[2] <= 0 || hdr[1] > 1000000 || hdr[2] > 65536 || hop <= 0.0f) {
        fclose(f);
        return -1;
    }

    size_t count = (size_t)hdr[1] * (size_t)hdr[2];
    float *buf = (float *)malloc(count * sizeof(float));
    if (!buf) {
        fclose(f);
        return -1;
    }
    if (fread(buf, sizeof(float), count, f) != count) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);

    *out_log_probs = buf;
    *out_T = hdr[1];
    *out_V = hdr[2];
    *out_blank = hdr[3];
    *out_hop_sec = (double)hop;
    return 0;
}
