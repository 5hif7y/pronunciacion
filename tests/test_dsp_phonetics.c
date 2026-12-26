#include "align_model.h"
#include "ctc_align.h"
#include "dsp.h"
#include "phonetics.h"
#include "synth.h"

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

/* Synthesize a frequency-modulated sine wave from f0_start to f0_end (tone contour test) */
static void synth_tone_chirp(float *out, size_t n, int sr, double f0_start, double f0_end) {
    double phase = 0.0;
    for (size_t i = 0; i < n; i++) {
        double frac = (double)i / (double)(n - 1);
        double f = f0_start + (f0_end - f0_start) * frac;
        phase += 2.0 * M_PI * f / (double)sr;
        out[i] = (float)(0.8 * sin(phase) + 0.3 * sin(2.0 * phase));
    }
}

static void test_fft_and_moments(void) {
    printf("[TEST] FFT & Spectral Moments (CoG, peak, <4k/>4k ratio)...\n");
    const int sr = 16000;
    const size_t n = 2048;
    float *sig = (float *)calloc(n, sizeof(float));
    /* Pure 4500 Hz tone -> CoG ~4500 Hz, peak ~4500 Hz, energy_ratio_low_high < 0 */
    for (size_t i = 0; i < n; i++) {
        sig[i] = sinf((float)(2.0 * M_PI * 4500.0 * (double)i / (double)sr));
    }
    SpectralMoments m = dsp_spectral_moments(sig, n, sr, 200.0, 7500.0);
    printf("       4500 Hz tone -> CoG=%.1f Hz, peak=%.1f Hz, E<4k/>4k=%.1f dB\n",
           m.cog, m.peak_hz, m.energy_ratio_low_high);
    assert(fabs(m.cog - 4500.0) < 25.0);
    assert(fabs(m.peak_hz - 4500.0) < 25.0);
    assert(m.energy_ratio_low_high < -10.0);
    free(sig);
}

static void test_burg_formants_and_pitch(void) {
    printf("[TEST] Multi-Order Burg LPC Formants & Pitch Autocorrelation...\n");
    const int sr = 16000;
    const size_t n = 3200; /* 200 ms */
    float *sig = (float *)calloc(n, sizeof(float));

    /* Synthesize Spanish /a/: F0=130 Hz, F1=640 Hz, F2=1350 Hz, F3=2500 Hz */
    synth_vowel(sig, n, sr, 130.0, 640.0, 1350.0, 2500.0);

    PitchResult pr = dsp_extract_pitch_ac(sig, n, sr, 75.0, 400.0);
    printf("       Synth /a/ F0 = %.2f Hz (voiced=%d, strength=%.2f)\n",
           pr.f0_hz, pr.voiced, pr.voicing_strength);
    assert(pr.voiced == 1);
    assert(fabs(pr.f0_hz - 130.0) < 3.0);

    FormantResult fr = dsp_extract_formants_burg(sig, n, sr, 5000.0, 5);
    printf("       Synth /a/ Formants (%d, p*=%d): F1=%.1f F2=%.1f F3=%.1f Hz\n",
           fr.count, fr.selected_lpc_order, fr.freq[0], fr.freq[1], fr.freq[2]);
    assert(fr.count >= 3);
    assert(fr.selected_lpc_order == 10 || fr.selected_lpc_order == 12 || fr.selected_lpc_order == 14);
    assert(fabs(fr.freq[0] - 640.0) < 60.0);
    assert(fabs(fr.freq[1] - 1350.0) < 80.0);
    assert(fabs(fr.freq[2] - 2500.0) < 120.0);
    free(sig);
}

static void test_l1_to_l2_calibration_and_judge(void) {
    printf("[TEST] L1->L2 Calibration (LS VTL, Kiel norms, bimodal dur, JSON)...\n");
    SpeakerProfile prof;
    phon_profile_init_default(&prof);
    assert(phon_profile_max_formant_hz(&prof) == 5000.0);

    /* Simulate a female speaker with ~18% higher formants (shorter VTL < 16 cm) */
    const double scale = 1.18;
    phon_profile_set_l1_vowel_ex(&prof, 0, 286.0 * scale, 2147.0 * scale, 2950.0 * scale, 3700.0 * scale);
    phon_profile_set_l1_vowel_ex(&prof, 2, 638.0 * scale, 1353.0 * scale, 2500.0 * scale, 3500.0 * scale);
    phon_profile_set_l1_vowel_ex(&prof, 4, 322.0 * scale,  992.0 * scale, 2350.0 * scale, 3400.0 * scale);

    printf("       Calibrated alpha_nearey = %.3f (expected ~1.180), VTL_LS = %.2f cm, maxF=%.0f\n",
           prof.alpha_nearey, prof.vtl_cm, phon_profile_max_formant_hz(&prof));
    assert(fabs(prof.alpha_nearey - 1.18) < 0.02);
    assert(prof.vtl_cm > 13.0 && prof.vtl_cm < 16.0);
    assert(phon_profile_max_formant_hz(&prof) == 5500.0);

    /* Test JSON save/load round-trip */
    const char *tmp_json = "/tmp/pron_test_profile.json";
    assert(phon_profile_save_json(&prof, tmp_json) == 0);
    SpeakerProfile loaded;
    assert(phon_profile_load_json(&loaded, tmp_json) == 0);
    assert(loaded.calibrated == 1);
    assert(fabs(loaded.alpha_nearey - prof.alpha_nearey) < 1e-3);
    assert(fabs(loaded.vtl_cm - prof.vtl_cm) < 0.05);

    /* Evaluate German /y:/ produced at speaker's scaled target -> should PASS */
    const L2TargetNorm *de_y = phon_get_target(LANG_GERMAN, 0);
    assert(strcmp(de_y->ipa, "yː") == 0);
    AcousticAnalysis obs;
    memset(&obs, 0, sizeof(obs));
    obs.duration_ms = 165.0;
    obs.formants.count = 3;
    obs.formants.freq[0] = de_y->ref_f1 * scale;
    obs.formants.freq[1] = de_y->ref_f2 * scale;
    obs.formants.freq[2] = de_y->ref_f3 * scale;

    JudgeResult jr = phon_judge_production(&prof, de_y, &obs);
    printf("       German /y:/ on-target -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr.score_0_100, jr.pass, jr.feedback);
    assert(jr.pass == 1 && jr.score_0_100 > 90.0);

    /* Unrounded error (F3 too high) on /y:/ -> should FAIL and mention labios */
    obs.formants.freq[2] = 2950.0 * scale;
    JudgeResult jr_f3 = phon_judge_production(&prof, de_y, &obs);
    printf("       German /y:/ high F3 -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr_f3.score_0_100, jr_f3.pass, jr_f3.feedback);
    assert(jr_f3.pass == 0);
    assert(strstr(jr_f3.feedback, "labios") != NULL);

    /* Bimodal duration test on German /a:/ (idx 8): exact formants but too short (65 ms) -> FAIL */
    const L2TargetNorm *de_aa = phon_get_target(LANG_GERMAN, 8);
    assert(strcmp(de_aa->ipa, "aː") == 0);
    memset(&obs, 0, sizeof(obs));
    obs.duration_ms = 65.0;
    obs.formants.count = 3;
    obs.formants.freq[0] = de_aa->ref_f1 * scale;
    obs.formants.freq[1] = de_aa->ref_f2 * scale;
    obs.formants.freq[2] = de_aa->ref_f3 * scale;
    JudgeResult jr_short = phon_judge_production(&prof, de_aa, &obs);
    printf("       German /a:/ too short (65ms) -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr_short.score_0_100, jr_short.pass, jr_short.feedback);
    assert(jr_short.pass == 0);
    assert(strstr(jr_short.feedback, "Duracion") != NULL);

    /* Verify Kiel Corpus German catalog has all 22 targets (16 monophthongs + 3 diphthongs + 2 fric + 1 stop) */
    assert(phon_get_target_count(LANG_GERMAN) == 22);

    /* Test negative VOT (Spanish pre-voicing / voicing lead, Lisker & Abramson 1964) */
    const L2TargetNorm *zh_p = phon_get_target(LANG_MANDARIN, 8); /* unaspirated /p,t,k/ */
    assert(strcmp(zh_p->ipa, "p") == 0);
    memset(&obs, 0, sizeof(obs));
    obs.vot_ms = -95.0;
    JudgeResult jr_lead = phon_judge_production(&prof, zh_p, &obs);
    printf("       Mandarin /p/ with voicing lead (-95ms) -> pass=%d, msg=\"%s\"\n",
           jr_lead.pass, jr_lead.feedback);
    assert(jr_lead.pass == 0 && strstr(jr_lead.feedback, "Pre-sonorizacion") != NULL);
}

static void test_dynamic_chao_tone_judge(void) {
    printf("[TEST] Dynamic Chao (1930) Tone Contour Judge...\n");
    SpeakerProfile prof;
    phon_profile_init_default(&prof);
    prof.f0_min_hz = 100.0;
    prof.f0_max_hz = 200.0; /* 1 octave = 12 st */

    /* Synthesize Mandarin Tone 2 [35]: rising from ~140 Hz (Chao ~2.9) to ~195 Hz (Chao ~4.9) */
    const int sr = 16000;
    const size_t n = 4800; /* 300 ms */
    float *sig = (float *)calloc(n, sizeof(float));
    synth_tone_chirp(sig, n, sr, 138.0, 195.0);

    AcousticAnalysis a = dsp_analyze_segment(sig, n, sr, 0.0, 0.3, 5000.0);
    assert(a.pitch_contour.count_voiced >= 7);

    const L2TargetNorm *t2 = phon_get_target(LANG_MANDARIN, 10); /* Tono 2 [35] */
    const L2TargetNorm *t4 = phon_get_target(LANG_MANDARIN, 12); /* Tono 4 [51] */
    assert(strcmp(t2->ipa, "35") == 0);
    assert(strcmp(t4->ipa, "51") == 0);

    JudgeResult jr_ok = phon_judge_production(&prof, t2, &a);
    JudgeResult jr_wrong = phon_judge_production(&prof, t4, &a);
    printf("       Rising chirp vs T2 [35] -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr_ok.score_0_100, jr_ok.pass, jr_ok.feedback);
    printf("       Rising chirp vs T4 [51] -> score=%.1f, pass=%d, msg=\"%s\"\n",
           jr_wrong.score_0_100, jr_wrong.pass, jr_wrong.feedback);
    assert(jr_ok.has_chao_contour == 1);
    assert(jr_ok.pass == 1 && jr_ok.score_0_100 > 80.0);
    assert(jr_wrong.pass == 0 && jr_wrong.score_0_100 < 50.0);
    free(sig);
}

static void test_ctc_forced_aligner(void) {
    printf("[TEST] CTC Forced Aligner (C11 Viterbi DP)...\n");
    const int T = 6, V = 4, L = 3;
    float log_probs[6 * 4];
    for (int i = 0; i < T * V; i++) log_probs[i] = -5.0f;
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

    align_merge_ipa_groups(&proj, 0, 0);
    assert(strcmp(proj.words[0].groups[0].graphemes, "Ho") == 0);
    align_split_ipa_group(&proj, 0, 0, 1);
    assert(strcmp(proj.words[0].groups[0].graphemes, "H") == 0);
}

static void test_vad_and_f2_prime(void) {
    printf("[TEST] Adaptive RMS VAD & Stevens F2-prime Integration...\n");
    const int sr = 16000;
    const size_t total = 32000; /* 2.0 s */
    float *sig = (float *)calloc(total, sizeof(float));

    /* Place a 400 ms vowel between 0.60 s and 1.00 s surrounded by silence */
    synth_vowel(sig + 9600, 6400, sr, 135.0, 640.0, 1350.0, 2500.0);

    double s = 0.0, e = 0.0;
    int found = dsp_find_active_segment(sig, total, sr, &s, &e);
    printf("       VAD detected active region: %.3f s -> %.3f s (expected ~0.60..1.00 s)\n", s, e);
    assert(found == 1);
    assert(s > 0.50 && s < 0.65);
    assert(e > 0.95 && e < 1.10);
    free(sig);

    /* F2' integration (Stevens 1998 Cap. 4 & 6): /y:/ has Z3-Z2 < 3.5 Bark, /u:/ has Z3-Z2 > 3.5 Bark */
    double f2p_y = phon_compute_f2_prime_hz(310.0, 1505.0, 2205.0);
    double f2p_u = phon_compute_f2_prime_hz(309.0, 961.0, 2366.0);
    printf("       F2'(/y:/) = %.1f Hz (>1505), F2'(/u:/) = %.1f Hz (==961)\n", f2p_y, f2p_u);
    assert(f2p_y > 1550.0 && f2p_y < 2000.0);
    assert(fabs(f2p_u - 961.0) < 1.0);
}

static void test_boersma_hillenbrand_and_klatt(void) {
    printf("[TEST] Boersma (1993) AM Pitch, Hillenbrand (1995) VTL & Klatt (1980) Closed-Loop...\n");
    const int sr = 16000;

    /* 1. Boersma (1993) Fig. 1 AM signal: 140 Hz modulating 280 Hz carrier -> must detect 140 Hz */
    const size_t n_am = 3200;
    float *am = (float *)calloc(n_am, sizeof(float));
    for (size_t i = 0; i < n_am; i++) {
        double t = (double)i / (double)sr;
        am[i] = (float)((1.0 + 0.35 * sin(2.0 * M_PI * 140.0 * t)) * sin(2.0 * M_PI * 280.0 * t));
    }
    PitchResult pr_am = dsp_extract_pitch_ac(am, n_am, sr, 75.0, 400.0);
    printf("       Boersma AM (140 Hz mod / 280 Hz carr) -> F0 = %.2f Hz (voiced=%d)\n",
           pr_am.f0_hz, pr_am.voiced);
    assert(pr_am.voiced == 1 && fabs(pr_am.f0_hz - 140.0) < 4.0);
    free(am);

    /* 2. Hillenbrand (1995) Table V VTL benchmark (Men vs Women vs Children) */
    SpeakerProfile p_m, p_w, p_c;
    phon_profile_init_default(&p_m);
    phon_profile_init_default(&p_w);
    phon_profile_init_default(&p_c);
    /* Calibrate with /i, a, u/ means from Hillenbrand Table V */
    phon_profile_set_l1_vowel_ex(&p_m, 0, 342, 2322, 3000, 3657);
    phon_profile_set_l1_vowel_ex(&p_m, 2, 768, 1333, 2522, 3687);
    phon_profile_set_l1_vowel_ex(&p_m, 4, 378,  997, 2343, 3357);

    phon_profile_set_l1_vowel_ex(&p_w, 0, 437, 2761, 3372, 4352);
    phon_profile_set_l1_vowel_ex(&p_w, 2, 936, 1551, 2815, 4299);
    phon_profile_set_l1_vowel_ex(&p_w, 4, 459, 1105, 2735, 4115);

    phon_profile_set_l1_vowel_ex(&p_c, 0, 452, 3081, 3702, 4572);
    phon_profile_set_l1_vowel_ex(&p_c, 2, 1002, 1688, 2950, 4307);
    phon_profile_set_l1_vowel_ex(&p_c, 4, 494, 1345, 2988, 4276);

    printf("       Hillenbrand VTL_LS: M=%.2f cm, W=%.2f cm, C=%.2f cm\n",
           p_m.vtl_cm, p_w.vtl_cm, p_c.vtl_cm);
    assert(p_m.vtl_cm > 16.5 && p_m.vtl_cm < 18.5);
    assert(p_w.vtl_cm > 14.0 && p_w.vtl_cm < 16.0);
    assert(p_c.vtl_cm > 13.0 && p_c.vtl_cm < 15.0);
    assert(p_m.vtl_cm > p_w.vtl_cm && p_w.vtl_cm > p_c.vtl_cm);

    /* 3. Klatt (1980) closed-loop test: synthesize German /y:/ and Mandarin Tone 2 [35]
     *    for a calibrated speaker and verify our DSP + Judge scores them as PASS */
    SpeakerProfile prof;
    phon_profile_init_default(&prof);
    const L2TargetNorm *de_y = phon_get_target(LANG_GERMAN, 0);
    AudioBuffer buf;
    memset(&buf, 0, sizeof(buf));
    assert(synth_target_reference(&prof, de_y, sr, &buf) == 0);
    assert(buf.num_frames > 1600);

    AcousticAnalysis a_y = dsp_analyze_segment(buf.samples, buf.num_frames, sr, 0.04, buf.duration - 0.04, 5000.0);
    JudgeResult jr_y = phon_judge_production(&prof, de_y, &a_y);
    printf("       Klatt closed-loop German /y:/ -> F1=%.0f F2=%.0f F3=%.0f | score=%.1f pass=%d\n",
           a_y.formants.freq[0], a_y.formants.freq[1], a_y.formants.freq[2], jr_y.score_0_100, jr_y.pass);
    assert(jr_y.pass == 1 && jr_y.score_0_100 > 80.0);
    audio_free(&buf);

    const L2TargetNorm *zh_t2 = phon_get_target(LANG_MANDARIN, 10);
    assert(synth_target_reference(&prof, zh_t2, sr, &buf) == 0);
    AcousticAnalysis a_t2 = dsp_analyze_segment(buf.samples, buf.num_frames, sr, 0.03, buf.duration - 0.03, 5000.0);
    JudgeResult jr_t2 = phon_judge_production(&prof, zh_t2, &a_t2);
    printf("       Klatt closed-loop Mandarin T2 [35] -> score=%.1f pass=%d (%s)\n",
           jr_t2.score_0_100, jr_t2.pass, jr_t2.feedback);
    assert(jr_t2.pass == 1 && jr_t2.score_0_100 > 80.0);
    audio_free(&buf);

    /* 4. Forrest (1988) weighted Bark sibilant moments & stop burst moments smoke test */
    float *sib = (float *)calloc(1600, sizeof(float));
    for (size_t i = 0; i < 1600; i++) sib[i] = sinf((float)(2.0 * M_PI * 6000.0 * (double)i / (double)sr));
    SpectralMoments mb = dsp_spectral_moments_bark(sib, 1600, sr, 500.0, 7500.0);
    SpectralMoments mburst = dsp_stop_burst_moments(sib, 1600, sr);
    printf("       Forrest Bark CoG(6kHz)=%.2f Bk | Burst linear CoG=%.0f Hz\n", mb.cog, mburst.cog);
    assert(mb.cog > 18.0 && mb.cog < 21.0);
    assert(fabs(mburst.cog - 6000.0) < 100.0);
    free(sib);

    /* 5. STFT Spectrogram & Multi-island VAD test */
    float *two_words = (float *)calloc(32000, sizeof(float)); /* 2.0 s */
    for (size_t i = 3200; i < 9600; i++)  two_words[i] = sinf((float)(2.0 * M_PI * 2000.0 * (double)i / (double)sr));
    for (size_t i = 19200; i < 25600; i++) two_words[i] = sinf((float)(2.0 * M_PI * 2000.0 * (double)i / (double)sr));
    double is_s[8], is_e[8];
    int n_is = dsp_find_speech_islands(two_words, 32000, sr, is_s, is_e, 8);
    printf("       Multi-island VAD found %d islands: [%.2f..%.2f], [%.2f..%.2f]\n",
           n_is, is_s[0], is_e[0], is_s[1], is_e[1]);
    assert(n_is == 2);

    Spectrogram sp;
    memset(&sp, 0, sizeof(sp));
    assert(dsp_compute_spectrogram(two_words, 32000, sr, 0.2, 0.6, 5000.0, 64, &sp) == 0);
    assert(sp.n_cols == 64 && sp.n_bins > 32);
    int mid_col = 32, best_b = 0;
    float best_v = -1.0f;
    for (int b = 0; b < sp.n_bins; b++) {
        float v = sp.mag_db[(size_t)mid_col * (size_t)sp.n_bins + (size_t)b];
        if (v > best_v) { best_v = v; best_b = b; }
    }
    double peak_f = ((double)best_b / (double)(sp.n_bins - 1)) * sp.max_freq_hz;
    printf("       Spectrogram peak on 2000 Hz tone = %.0f Hz\n", peak_f);
    assert(fabs(peak_f - 2000.0) < 120.0);
    dsp_spectrogram_free(&sp);
    free(two_words);
}

static void test_audit_regressions(void) {
    printf("[TEST] Audit Regressions (F4 bleed, /i/ vs /y/, missing F3, all 4 tones, CTC OOB, UTF-8, silence)...\n");
    const int sr = 16000;

    /* A7: F4 independent repetition counter (Rep1 f4=0, Rep2 f4=4400 -> must be 4400, not 4050) */
    SpeakerProfile pf;
    phon_profile_init_default(&pf);
    phon_profile_set_l1_vowel_ex(&pf, 0, 340.0, 2500.0, 3200.0, 0.0);
    phon_profile_set_l1_vowel_ex(&pf, 0, 340.0, 2500.0, 3200.0, 4400.0);
    assert(fabs(pf.l1_f4[0] - 4400.0) < 1e-3);

    /* A5: JSON persistence of s_calibrated, f0_min_cal, f0_max_cal */
    pf.s_calibrated = 1; pf.f0_min_cal = 1; pf.f0_max_cal = 1;
    assert(phon_profile_save_json(&pf, "/tmp/pron_reg_prof.json") == 0);
    SpeakerProfile pf2;
    assert(phon_profile_load_json(&pf2, "/tmp/pron_reg_prof.json") == 0);
    assert(pf2.s_calibrated == 1 && pf2.f0_min_cal == 1 && pf2.f0_max_cal == 1);

    /* C6: Spanish /i/ (286, 2147, 2950 Hz) must FAIL against Mandarin /y/ */
    SpeakerProfile pm;
    phon_profile_init_default(&pm);
    const L2TargetNorm *zh_y = phon_get_target(LANG_MANDARIN, 0);
    AcousticAnalysis obs_i;
    memset(&obs_i, 0, sizeof(obs_i));
    obs_i.formants.count = 3;
    obs_i.formants.freq[0] = 286.0;
    obs_i.formants.freq[1] = 2147.0;
    obs_i.formants.freq[2] = 2950.0;
    JudgeResult jr_iy = phon_judge_production(&pm, zh_y, &obs_i);
    printf("       Spanish /i/ vs Mandarin /y/ -> dm=%.2f pass=%d\n", jr_iy.mahalanobis_dist, jr_iy.pass);
    assert(jr_iy.pass == 0);

    /* A6: Missing F3 (count == 2) on /y:/ must warn and cap score <= 85 */
    const L2TargetNorm *de_y = phon_get_target(LANG_GERMAN, 0);
    AcousticAnalysis obs_nof3;
    memset(&obs_nof3, 0, sizeof(obs_nof3));
    obs_nof3.duration_ms = 160.0;
    obs_nof3.formants.count = 2;
    obs_nof3.formants.freq[0] = de_y->ref_f1;
    obs_nof3.formants.freq[1] = de_y->ref_f2;
    JudgeResult jr_nf3 = phon_judge_production(&pm, de_y, &obs_nof3);
    assert(jr_nf3.score_0_100 <= 85.1 && strstr(jr_nf3.feedback, "F3 no detectado") != NULL);

    /* C5: Klatt closed-loop on ALL 4 Mandarin tones [55], [35], [214], [51] */
    for (int idx = 9; idx <= 12; idx++) {
        const L2TargetNorm *tn = phon_get_target(LANG_MANDARIN, idx);
        AudioBuffer b;
        memset(&b, 0, sizeof(b));
        assert(synth_target_reference(&pm, tn, sr, &b) == 0);
        assert(b.orig_channels == 1);
        AcousticAnalysis at = dsp_analyze_segment(b.samples, b.num_frames, sr, 0.03, b.duration - 0.03, 5000.0);
        JudgeResult jrt = phon_judge_production(&pm, tn, &at);
        printf("       Klatt Mandarin Tone [%s] -> score=%.1f pass=%d (%s)\n",
               tn->ipa, jrt.score_0_100, jrt.pass, jrt.feedback);
        assert(jrt.pass == 1);
        audio_free(&b);
    }

    /* A11: Silence spectrogram must be 0.0 (black), and NaN input must not leak NaN formants */
    float sil[2048] = {0};
    Spectrogram sp_sil;
    memset(&sp_sil, 0, sizeof(sp_sil));
    assert(dsp_compute_spectrogram(sil, 2048, sr, 0.0, 0.12, 5000.0, 16, &sp_sil) == 0);
    assert(sp_sil.mag_db[0] == 0.0f);
    dsp_spectrogram_free(&sp_sil);

    float nan_s[2048] = {0};
    nan_s[256] = NAN;
    FormantResult fr_nan = dsp_extract_formants_burg(nan_s, 2048, sr, 5000.0, 5);
    for (int k = 0; k < fr_nan.count; k++) assert(isfinite(fr_nan.freq[k]));

    /* C4: CTC OOB token validation & tie-break */
    float lp[9];
    for (int i = 0; i < 9; i++) lp[i] = -1.0f;
    int32_t bad_tg[2] = {1, 99}, pt[3] = {0};
    assert(ctc_forced_align(lp, 3, 3, bad_tg, 2, 0, pt) == -1);
    int32_t ok_tg[2] = {1, 2};
    assert(ctc_forced_align(lp, 3, 3, ok_tg, 2, 0, pt) == 0);

    /* A12: UTF-8 safe split on "müde" (merge "m"+"ü", split at byte 1 -> "m" | "ü", never mid-char) */
    AlignProject ap;
    align_project_init(&ap);
    align_sync_words(&ap, "müde");
    align_merge_ipa_groups(&ap, 0, 0); /* "m" + "ü" -> "mü" (3 bytes: 'm', 0xC3, 0xBC) */
    align_split_ipa_group(&ap, 0, 0, 2); /* byte 2 is continuation byte 0xBC -> must advance past it (no corrupt split) */
    assert(strcmp(ap.words[0].groups[0].graphemes, "mü") == 0);
    align_split_ipa_group(&ap, 0, 0, 1); /* byte 1 is start of 'ü' -> clean split "m" | "ü" */
    assert(strcmp(ap.words[0].groups[0].graphemes, "m") == 0);
    assert(strcmp(ap.words[0].groups[1].graphemes, "ü") == 0);

    /* Lock-free live recorder peek must safely return 0 when NULL or idle */
    float peek_buf[64];
    int peek_sr = -1;
    assert(audio_recorder_peek_recent(NULL, peek_buf, 64, &peek_sr) == 0);
    assert(peek_sr == 0);
}

static void test_visc_and_phrase_evaluation(void) {
    printf("[TEST] VISC Trajectories & Full-Phrase Word-by-Word Evaluator...\n");
    SpeakerProfile pm;
    phon_profile_init_default(&pm);
    const int sr = 16000;

    /* 1. Steady Klatt /y:/ should have low VISC glide and no excess diphthongization */
    const L2TargetNorm *de_y = phon_find_target_by_ipa(LANG_GERMAN, "yː");
    const L2TargetNorm *de_o = phon_find_target_by_ipa(LANG_GERMAN, "øː");
    assert(de_y && de_o);

    AudioBuffer by, bo;
    memset(&by, 0, sizeof(by));
    memset(&bo, 0, sizeof(bo));
    assert(synth_target_reference(&pm, de_y, sr, &by) == 0);
    assert(synth_target_reference(&pm, de_o, sr, &bo) == 0);

    AcousticAnalysis ay = dsp_analyze_segment(by.samples, by.num_frames, sr, 0.03, by.duration - 0.03, 5000.0);
    JudgeResult jy = phon_judge_production(&pm, de_y, &ay);
    printf("       Steady Klatt /y:/ VISC=%.2f Bk (excess=%d, score=%.1f)\n",
           jy.visc_glide_bark, jy.visc_excess_diphthong, jy.score_0_100);
    assert(jy.visc_glide_bark < 0.8);
    assert(jy.visc_excess_diphthong == 0);

    /* 2. Excessive diphthongization on monophthong /e:/ must trigger VISC flag */
    const L2TargetNorm *de_e = phon_find_target_by_ipa(LANG_GERMAN, "eː");
    assert(de_e != NULL);
    AcousticAnalysis obs_drift;
    memset(&obs_drift, 0, sizeof(obs_drift));
    obs_drift.duration_ms = 160.0;
    obs_drift.formants.count = 3;
    obs_drift.formants.freq[0] = de_e->ref_f1;
    obs_drift.formants.freq[1] = de_e->ref_f2;
    obs_drift.formants.freq[2] = de_e->ref_f3;
    obs_drift.formants_20.count = 2;
    obs_drift.formants_20.freq[0] = 650.0; obs_drift.formants_20.freq[1] = 1250.0; /* /a/-like start */
    obs_drift.formants_80.count = 2;
    obs_drift.formants_80.freq[0] = 300.0; obs_drift.formants_80.freq[1] = 2100.0; /* /i/-like end */
    JudgeResult jdr = phon_judge_production(&pm, de_e, &obs_drift);
    assert(jdr.visc_glide_bark > 1.45 && jdr.visc_excess_diphthong == 1);

    /* 3. Word-to-target resolution for German & Mandarin */
    const L2TargetNorm *tone_t = NULL;
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "müde", "", NULL)->ipa, "yː") == 0);
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "Mücke", "", NULL)->ipa, "ʏ") == 0);
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "schön", "", NULL)->ipa, "øː") == 0);
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "Hölle", "", NULL)->ipa, "œ") == 0);
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "ich", "", NULL)->ipa, "ç") == 0);
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "ach", "", NULL)->ipa, "x") == 0);
    assert(strcmp(phon_match_word_target(LANG_GERMAN, "heute", "", NULL)->ipa, "ɔʏ") == 0);

    const L2TargetNorm *m_nu = phon_match_word_target(LANG_MANDARIN, "nǚ", "", &tone_t);
    assert(m_nu && strcmp(m_nu->ipa, "y") == 0 && tone_t && strcmp(tone_t->ipa, "214") == 0);
    const L2TargetNorm *m_er = phon_match_word_target(LANG_MANDARIN, "èr", "", &tone_t);
    assert(m_er && strcmp(m_er->ipa, "əɚ") == 0 && tone_t && strcmp(tone_t->ipa, "51") == 0);
    const L2TargetNorm *m_ma = phon_match_word_target(LANG_MANDARIN, "ma2", "", &tone_t);
    assert(m_ma && strcmp(m_ma->ipa, "35") == 0);

    /* 4. Full-phrase word-by-word evaluation on concatenated Klatt "müde schön" */
    size_t gap = (size_t)(0.05 * sr);
    size_t tot = by.num_frames + gap + bo.num_frames;
    float *phrase_wav = (float *)calloc(tot, sizeof(float));
    assert(phrase_wav != NULL);
    memcpy(phrase_wav, by.samples, by.num_frames * sizeof(float));
    memcpy(phrase_wav + by.num_frames + gap, bo.samples, bo.num_frames * sizeof(float));

    AlignProject ap;
    align_project_init(&ap);
    align_sync_words(&ap, "müde schön");
    assert(ap.word_count == 2);
    ap.words[0].has_time = 1; ap.words[0].start_time = 0.02; ap.words[0].end_time = by.duration - 0.02;
    double s2 = (double)(by.num_frames + gap) / (double)sr;
    ap.words[1].has_time = 1; ap.words[1].start_time = s2 + 0.02; ap.words[1].end_time = s2 + bo.duration - 0.02;

    PhraseEvalResult *pe = (PhraseEvalResult *)calloc(1, sizeof(PhraseEvalResult));
    assert(pe != NULL);
    int ne = phon_evaluate_phrase(&pm, LANG_GERMAN, phrase_wav, tot, sr, ap.words, ap.word_count, pe);
    printf("       Phrase 'müde schön' -> %d/%d passed, mean=%.1f%%\n",
           pe->passed_count, ne, pe->mean_score_0_100);
    assert(ne == 2 && pe->passed_count == 2 && pe->mean_score_0_100 > 80.0);

    /* 5. Acoustic CTC forced alignment (ctc_align_words_acoustic) on concatenated "müde schön" */
    AlignProject ap_ctc;
    align_project_init(&ap_ctc);
    align_sync_words(&ap_ctc, "müde schön");
    int n_ctc = ctc_align_words_acoustic(phrase_wav, tot, sr, ap_ctc.words, ap_ctc.word_count);
    printf("       Acoustic CTC aligned %d words: w0=[%.2f..%.2f], w1=[%.2f..%.2f]\n",
           n_ctc, ap_ctc.words[0].start_time, ap_ctc.words[0].end_time,
           ap_ctc.words[1].start_time, ap_ctc.words[1].end_time);
    assert(n_ctc == 2 && ap_ctc.words[0].has_time && ap_ctc.words[1].has_time);
    assert(ap_ctc.words[0].end_time <= ap_ctc.words[1].start_time + 0.04);

    /* 6. Jannedy & Weirich (2017) DCT-II C1 slope: low-freq (/x/) > 0 vs high-freq (/ç/) < 0 */
    float low_sig[2048], hi_sig[2048];
    for (int i = 0; i < 2048; i++) {
        double t = (double)i / (double)sr;
        low_sig[i] = (float)sin(2.0 * M_PI * 1200.0 * t);
        hi_sig[i]  = (float)sin(2.0 * M_PI * 5500.0 * t);
    }
    SpectralMoments sm_lo = dsp_spectral_moments(low_sig, 2048, sr, 300.0, 7500.0);
    SpectralMoments sm_hi = dsp_spectral_moments(hi_sig, 2048, sr, 300.0, 7500.0);
    printf("       DCT-II C1 slope: 1200Hz=%.2f (>0) vs 5500Hz=%.2f (<0)\n",
           sm_lo.dct1_slope, sm_hi.dct1_slope);
    assert(sm_lo.dct1_slope > 0.0 && sm_hi.dct1_slope < 0.0);

    free(pe);
    free(phrase_wav);
    audio_free(&by);
    audio_free(&bo);
}

int main(void) {
    test_fft_and_moments();
    test_burg_formants_and_pitch();
    test_l1_to_l2_calibration_and_judge();
    test_dynamic_chao_tone_judge();
    test_vad_and_f2_prime();
    test_boersma_hillenbrand_and_klatt();
    test_audit_regressions();
    test_visc_and_phrase_evaluation();
    test_ctc_forced_aligner();
    test_align_model();
    printf("ALL C11 TESTS PASSED!\n");
    return 0;
}
