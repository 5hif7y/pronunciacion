#ifndef PRON_CTC_ALIGN_H
#define PRON_CTC_ALIGN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pure C11 port of ctc-forced-aligner Viterbi DP (forced_align_impl.cpp).
 *
 * log_probs: row-major [T * V] matrix of log probabilities (T frames, V vocab)
 * targets:   target token sequence of length L
 * blank:     blank token ID (typically 0)
 * out_paths: output array of length T receiving the aligned token ID per frame
 *
 * Returns 0 on success, negative on error (e.g. T < L + repeats or OOM).
 */
int ctc_forced_align(const float *log_probs, int T, int V,
                     const int32_t *targets, int L,
                     int32_t blank, int32_t *out_paths);

typedef struct {
    int32_t token_id;
    int start_frame;
    int end_frame; /* exclusive */
    float score;
} CtcSpan;

/* Collapse frame-level CTC path into non-blank token spans */
int ctc_merge_spans(const int32_t *paths, const float *log_probs, int T, int V,
                    int32_t blank, CtcSpan *out_spans, int max_spans);

#ifdef __cplusplus
}
#endif

#endif /* PRON_CTC_ALIGN_H */
