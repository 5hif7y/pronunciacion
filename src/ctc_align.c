#include "ctc_align.h"

#include <math.h>
#include <stdint.h>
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
