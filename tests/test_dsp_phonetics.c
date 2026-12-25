#include "align_model.h"
#include "ctc_align.h"
#include "dsp.h"
#include "phonetics.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Synthesize a damped vowel-like waveform using a cascade of 2nd-order resonators
 * excited by a periodic glottal pulse train at f0 Hz. */
static void synth_vowel(float *out, size_t n, int sr, double f0,
                        double f1, double f2, double f3) {
    double bw[3] = {60.0, 90.0, 130.0};
    double ff[3] = {f1, f2, f3};
    double y1[3] = {0}, y2[3] = {0};
    double a1[3], a2[3], gain[3];

    for (int k = 0; k < 3; k++) {
        double r = exp(-M_PI * bw[k] / (double)sr);
        double w = 2.0 * M_PI * ff[k] / (double)sr;
        a1[k] = -2.0 * r * cos(w);
        a2[k] = r * r;
        gain[k] = 1.0 + a1[k] + a2[k];
    }

    int period = (int)round((double)sr / f0);
    for (size_t i = 0; i < n; i++) {
        /* Glottal impulse train */
        double x = ((int)i % period == 0) ? 1.0 : 0.0;
        for (int k = 0; k < 3; k++) {
            double y = gain[k] * x - a1[k] * y1[k] - a2[k] * y2[k];
            y2[k] = y1[k];
            y1[k] = y;
            x = y;
        }
        out[i] = (float)x;
    }
}

static void test_fft_and_moments(void) {
    printf("[TEST] FFT & Spectral Moments...\n");
    const int sr = 16000;
    const size_t n = 2048;
    float *sig = (float *)calloc(n, sizeof(float));
    /* Pure 4000 Hz tone -> CoG should be ~4000 Hz */
    for (size_t i = 0; i < n; i++) {
        sig[i] = sinf((float)(2.0 * M_PI * 4000.0 * (double)i / (double)sr));
    }
    SpectralMoments m = dsp_spectral_moments(sig, n, sr, 200.0, 7500.0);
    printf("       4000 Hz tone -> CoG = %.1f Hz, SD = %.1f Hz\n", m.cog, m.std_dev);
    assert(fabs(m.cog - 4000.0) < 25.0);
    free(sig);
}

static void test_burg_formants_and_pitch(void) {
    printf("[TEST] Burg LPC Formants & Pitch Autocorrelation...\n");
    const int sr = 16000;
    const size_t n = 3200; /* 200 ms */
    float *sig = (float *)calloc(n, sizeof(float));

    /* Synthesize Spanish /a/: F0=130 Hz, F1=740 Hz, F2=1400 Hz, F3=2500 Hz */
    synth_vowel(sig, n, sr, 130.0, 740.0, 1400.0, 2500.0);

    PitchResult pr = dsp_extract_pitch_ac(sig, n, sr, 75.0, 400.0);
    printf("       Synth /a/ F0 = %.2f Hz (voiced=%d, strength=%.2f)\n",
           pr.f0_hz, pr.voiced, pr.voicing_strength);
    assert(pr.voiced == 1);
    assert(fabs(pr.f0_hz - 130.0) < 3.0);

    FormantResult fr = dsp_extract_formants_burg(sig, n, sr, 5000.0, 5);
    printf("       Synth /a/ Formants (%d): F1=%.1f F2=%.1f F3=%.1f Hz\n",
           fr.count, fr.freq[0], fr.freq[1], fr.freq[2]);
    assert(fr.count >= 3);
    assert(fabs(fr.freq[0] - 740.0) < 60.0);
    assert(fabs(fr.freq[1] - 1400.0) < 80.0);
    assert(fabs(fr.freq[2] - 2500.0) < 120.0);
    free(sig);
}

static void test_l1_to_l2_calibration_and_judge(void) {
    printf("[TEST] L1->L2 Speaker Calibration & Acoustic Judge...\n");
    SpeakerProfile prof;
    phon_profile_init_default(&prof);

    /* Simulate a female speaker with ~18% higher formants (shorter VTL) */
    const double scale = 1.18;
    phon_profile_set_l1_vowel(&prof, 0, 286.0 * scale, 2147.0 * scale, 2950.0 * scale);
    phon_profile_set_l1_vowel(&prof, 2, 738.0 * scale, 1414.0 * scale, 2500.0 * scale);
    phon_profile_set_l1_vowel(&prof, 4, 315.0 * scale,  812.0 * scale, 2350.0 * scale);

    printf("       Calibrated alpha_nearey = %.3f (expected ~1.180), VTL = %.2f cm\n",
           prof.alpha_nearey, prof.vtl_cm);
    assert(fabs(prof.alpha_nearey - 1.18) < 0.02);
    assert(prof.vtl_cm > 12.0 && prof.vtl_cm < 16.5);

    /* Evaluate German /y:/ produced at speaker's scaled target -> should PASS */
    const L2TargetNorm *de_y = phon_get_target(LANG_GERMAN, 0);
    AcousticAnalysis obs;
    memset(&obs, 0, sizeof(obs));
    obs.formants.count = 3;
    obs.formants.freq[0] = de_y->ref_f1 * scale;
    obs.formants.freq[1] = de_y->ref_f2 * scale;
    obs.formants.freq[2] = de_y->ref_f3 * scale;

    JudgeResult jr = phon_judge_production(&prof, de_y, &obs);
    printf("       German /y:/ on-target -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr.score_0_100, jr.pass, jr.feedback);
    assert(jr.pass == 1 && jr.score_0_100 > 90.0);

    /* Now simulate unrounded error (Spanish /i/ substituted for German /y:/) -> should FAIL */
    obs.formants.freq[1] = 2147.0 * scale;
    obs.formants.freq[2] = 2950.0 * scale;
    JudgeResult jr_bad = phon_judge_production(&prof, de_y, &obs);
    printf("       German /y:/ off-target -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr_bad.score_0_100, jr_bad.pass, jr_bad.feedback);
    assert(jr_bad.pass == 0 && jr_bad.score_0_100 < jr.score_0_100);
}

static void test_ctc_forced_aligner(void) {
    printf("[TEST] CTC Forced Aligner (C11 Viterbi DP)...\n");
    /* T=6 frames, V=4 vocab (0=blank, 1='a', 2='b', 3='c'), targets=[1, 2, 3] */
    const int T = 6, V = 4, L = 3;
    float log_probs[6 * 4];
    for (int i = 0; i < T * V; i++) log_probs[i] = -5.0f;
    /* Strong emissions: frame0=blank, frame1='a', frame2='a', frame3='b', frame4=blank, frame5='c' */
    log_probs[0 * V + 0] = -0.1f;
    log_probs[1 * V + 1] = -0.1f;
    log_probs[2 * V + 1] = -0.1f;
    log_probs[3 * V + 2] = -0.1f;
    log_probs[4 * V + 0] = -0.1f;
    log_probs[5 * V + 3] = -0.1f;

    int32_t targets[3] = {1, 2, 3};
    int32_t paths[6] = {0};
    int rc = ctc_forced_align(log_probs, T, V, targets, L, 0, paths);
    assert(rc == 0);

    CtcSpan spans[8];
    int n_spans = ctc_merge_spans(paths, log_probs, T, V, 0, spans, 8);
    printf("       Aligned %d spans: tok=%d[%d..%d], tok=%d[%d..%d], tok=%d[%d..%d]\n",
           n_spans,
           spans[0].token_id, spans[0].start_frame, spans[0].end_frame,
           spans[1].token_id, spans[1].start_frame, spans[1].end_frame,
           spans[2].token_id, spans[2].start_frame, spans[2].end_frame);
    assert(n_spans == 3);
    assert(spans[0].token_id == 1 && spans[0].start_frame == 1 && spans[0].end_frame == 3);
    assert(spans[1].token_id == 2 && spans[1].start_frame == 3 && spans[1].end_frame == 4);
    assert(spans[2].token_id == 3 && spans[2].start_frame == 5 && spans[2].end_frame == 6);
}

static void test_align_model(void) {
    printf("[TEST] ALIGN Project Model (Words, Sentences, IPA groups)...\n");
    AlignProject proj;
    align_project_init(&proj);
    align_sync_words(&proj, "Hola mundo. Ni hao!");
    assert(proj.word_count == 4);
    assert(proj.sentence_count == 2);
    assert(proj.sentences[0].word_start == 0 && proj.sentences[0].word_end == 1);
    assert(proj.sentences[1].word_start == 2 && proj.sentences[1].word_end == 3);

    align_merge_ipa_groups(&proj, 0, 0); /* "H" + "o" -> "Ho" */
    assert(strcmp(proj.words[0].groups[0].graphemes, "Ho") == 0);
    align_split_ipa_group(&proj, 0, 0, 1); /* back to "H", "o" */
    assert(strcmp(proj.words[0].groups[0].graphemes, "H") == 0);
}

int main(void) {
    test_fft_and_moments();
    test_burg_formants_and_pitch();
    test_l1_to_l2_calibration_and_judge();
    test_ctc_forced_aligner();
    test_align_model();
    printf("ALL C11 TESTS PASSED!\n");
    return 0;
}
