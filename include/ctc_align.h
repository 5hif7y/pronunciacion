#ifndef PRON_CTC_ALIGN_H
#define PRON_CTC_ALIGN_H

#include <stddef.h>
#include <stdint.h>
#include "align_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Broad phonetic classes for built-in pure-C11 acoustic CTC forced alignment (no external ML model required) */
enum {
    CTC_CLASS_BLANK    = 0,
    CTC_CLASS_VOWEL    = 1,
    CTC_CLASS_FRIC_HI  = 2, /* /s, ɕ, ç/ */
    CTC_CLASS_FRIC_LO  = 3, /* /ʂ, ʃ, x, f, h/ */
    CTC_CLASS_STOP_SON = 4, /* stops, nasals, liquids */
    CTC_CLASS_COUNT    = 5
};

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

/* Align AlignWord timestamps from any frame-level CTC log-posterior matrix [T * V]
 * (accepts either external ONNX/wav2vec2 posteriors or built-in acoustic posteriors).
 * Returns number of words aligned (0 on failure). */
int ctc_align_words_from_posteriors(const float *log_probs, int T, int V,
                                    const int32_t *targets, const int *word_token_counts,
                                    int word_count, int32_t blank,
                                    double frame_hop_sec, double audio_duration,
                                    AlignWord *words);

/* Built-in pure-C11 acoustic broad-class CTC forced aligner:
 * Computes 20 ms frame-level log-posteriors over CTC_CLASS_* from RMS, ZCR, voicing & high-freq ratio,
 * maps each word's text/IPA to broad-class targets, and runs ctc_forced_align().
 * Returns number of words aligned (0 on failure). */
int ctc_align_words_acoustic(const float *samples, size_t num_frames, int sample_rate,
                             AlignWord *words, int word_count);

/* Load binary CTC log-posteriors exported by an external ONNX/wav2vec2 runner:
 * Format: int32 magic ('CTCP'=0x50435443), int32 T, int32 V, int32 blank, float hop_sec, float log_probs[T*V].
 * Caller must free(*out_log_probs). Returns 0 on success. */
int ctc_load_posteriors_bin(const char *path, float **out_log_probs,
                            int *out_T, int *out_V, int32_t *out_blank, double *out_hop_sec);

#ifdef __cplusplus
}
#endif

#endif /* PRON_CTC_ALIGN_H */
