#ifndef PRON_PHONETICS_H
#define PRON_PHONETICS_H

#include "dsp.h"
#include "align_model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LANG_MANDARIN = 0,
    LANG_GERMAN   = 1
} TargetLanguage;

typedef enum {
    PHONEME_VOWEL     = 0,
    PHONEME_FRICATIVE = 1,
    PHONEME_STOP      = 2,
    PHONEME_TONE      = 3,
    PHONEME_DIPHTHONG = 4
} PhonemeClass;

/* Speaker calibration profile extracted from native L1 samples (e.g. Spanish) */
typedef struct {
    int calibrated;
    /* L1 anchor vowels: /i/, /e/, /a/, /o/, /u/ */
    double l1_f1[5];
    double l1_f2[5];
    double l1_f3[5];
    double l1_f4[5];
    int l1_vowel_set[5];
    int l1_vowel_reps[5];   /* Repetition counter for F1/F2 incremental averaging */
    int l1_f3_reps[5];      /* Independent repetition counter for F3 */
    int l1_f4_reps[5];      /* Independent repetition counter for F4 (prevents default-value bleed) */

    /* Derived anatomical & normalization variables */
    double vtl_cm;          /* Least-squares uniform-tube VTL estimate (cm, Fitch 1997 / Fant 1960) */
    double formant_disp_hz; /* Delta-F dispersion (Hz) */
    double alpha_nearey;    /* Nearey-2 / CLIH uniform log-scaling factor (no F0, Barreda & Nearey 2018) */
    double mu_f1, sd_f1;    /* Lobanov mean/sd for F1 (diagnostic only, not primary judge) */
    double mu_f2, sd_f2;    /* Lobanov mean/sd for F2 */
    double mu_f3, sd_f3;    /* Lobanov mean/sd for F3 */

    /* Consonant & pitch anchors */
    double s_cog_hz;        /* Native /s/ Center of Gravity (Hz) */
    double beta_sibilant;   /* Ratio s_cog_hz / ref_s_cog_hz */
    double base_vot_ms;     /* Native unaspirated /p,t,k/ VOT */
    double f0_min_hz;       /* Comfortable pitch floor P5 (Hz) */
    double f0_max_hz;       /* Comfortable pitch ceiling P95 (Hz) */
    int s_calibrated;       /* Persisted wizard flags */
    int f0_min_cal;
    int f0_max_cal;
} SpeakerProfile;

/* Reference target definition for an L2 phoneme (population norms) */
typedef struct {
    const char *ipa;
    const char *label;
    const char *example;
    TargetLanguage lang;
    PhonemeClass pclass;

    /* Vowel norms (Hz, male adult reference space) */
    double ref_f1, ref_f2, ref_f3;
    double sd_f1_bark, sd_f2_bark, sd_f3_bark;
    double f3_weight;       /* 0.35 unrounded vs 0.85-1.0 front rounded (Story 2005; Fant 1960) */
    int is_front_rounded;   /* 1 for /y:, Y, o:, oe, y/ -> F3 lip-rounding diagnostic */

    /* Bimodal tense/lax duration contrast (Gao et al. 2020) */
    double ref_dur_ms;      /* Expected duration in ms (0 = not duration-scored) */
    double dur_weight;      /* Weight of duration error in combined distance (0..1) */
    int is_tense;           /* 1 = long/tense, 0 = short/lax */

    /* Diphthong offset target (-20 ms from end, Patzold & Simpson 1997; Zee & Lee 2001) */
    double ref_f1_end, ref_f2_end, ref_f3_end;

    /* Fricative norms */
    double ref_cog_hz;
    double cog_tol_hz;
    double ref_peak_hz;     /* Main spectral peak (Fant 1960) */

    /* Stop VOT norms (ms) */
    double vot_min_ms, vot_max_ms;

    /* Tone Chao target [start, mid, end] in [1..5] (Chao 1930) */
    double chao_start, chao_mid, chao_end;
} L2TargetNorm;

/* Speaker-adapted L2 prediction & judge verdict */
typedef struct {
    double pred_f1_hz, pred_f2_hz, pred_f3_hz;
    double pred_f1_end_hz, pred_f2_end_hz;
    double pred_cog_hz;
    double mahalanobis_dist;
    double score_0_100;
    int pass; /* 1 = good, 0 = needs adjustment */

    /* Auditory integration metrics (Stevens 1998 Cap. 4 & 6; Chistovich & Lublinskaya 1979) */
    double f2_prime_hz;       /* Effective F2' (integrates F2 & F3 when Z3 - Z2 < 3.5 Bark) */
    double z3_minus_z2_bark;  /* Spectral distance Z3 - Z2 in Bark */

    /* VISC: Vowel Inherent Spectral Change (20% -> 80%, Strange & Bohn 1998; Hillenbrand 1995) */
    double visc_df1_bark;     /* Z1(80%) - Z1(20%) */
    double visc_df2_bark;     /* Z2(80%) - Z2(20%) */
    double visc_glide_bark;   /* Trajectory length sqrt(dZ1^2 + dZ2^2) in Bark */
    int visc_excess_diphthong;/* 1 if a monophthong target glides excessively (>1.45 Bark) */

    /* Tone contour projection in Chao [1..5] for visualization */
    double chao_obs[PRON_CONTOUR_POINTS];
    int chao_valid[PRON_CONTOUR_POINTS];
    int has_chao_contour;

    char feedback[512];
} JudgeResult;

/* Psychoacoustic & tone conversions */
double phon_hz_to_bark(double hz);
double phon_hz_to_bark_ext(double hz); /* With Traunmuller (1990) >6.7 kHz sibilant correction */
double phon_bark_to_hz(double bark);
double phon_hz_to_semitones(double hz, double ref_hz);
double phon_hz_to_chao_t(double hz, double f0_min, double f0_max);

/* Natural within-speaker repetition SD floor (Hz): 0.423 * F^0.662 (Barreda & Nearey 2018) */
double phon_repetition_sd_hz(double freq_hz);

/* Adaptive LPC ceiling based on speaker VTL: 5000 Hz (>=16 cm) vs 5500 Hz (<16 cm) */
double phon_profile_max_formant_hz(const SpeakerProfile *p);

/* Effective F2' (Hz) via 3.5-Bark auditory integration (Stevens 1998 Cap. 4 & 6; Carlson et al. 1970) */
double phon_compute_f2_prime_hz(double f1_hz, double f2_hz, double f3_hz);

/* Calibration completeness helper: returns number of calibrated L1 vowels (0..5) */
int phon_profile_calibrated_vowel_count(const SpeakerProfile *p);

/* Initialize SpeakerProfile with default Spanish male reference (Bradlow 1995) */
void phon_profile_init_default(SpeakerProfile *p);

/* Recompute vtl_cm, alpha_nearey, mu/sd, beta_sibilant from measured L1 anchors */
void phon_profile_recompute(SpeakerProfile *p);

/* Set or incrementally average one L1 anchor vowel (idx: 0=/i/, 1=/e/, 2=/a/, 3=/o/, 4=/u/) */
void phon_profile_set_l1_vowel(SpeakerProfile *p, int idx, double f1, double f2, double f3);
void phon_profile_set_l1_vowel_ex(SpeakerProfile *p, int idx, double f1, double f2, double f3, double f4);

/* Persistence of SpeakerProfile to/from JSON */
int phon_profile_save_json(const SpeakerProfile *p, const char *path);
int phon_profile_load_json(SpeakerProfile *p, const char *path);

/* Access built-in L2 target catalog (Mandarin & German) */
int phon_get_target_count(TargetLanguage lang);
const L2TargetNorm *phon_get_target(TargetLanguage lang, int index);

/* Project L2 population norm onto the speaker's anatomy and evaluate observed acoustics */
JudgeResult phon_judge_production(const SpeakerProfile *profile,
                                  const L2TargetNorm *target,
                                  const AcousticAnalysis *obs);

/* Resolve an L2 target from a word's IPA or orthography/Pinyin.
 * For Mandarin Pinyin with tone marks/digits, optionally sets *out_tone_target. */
const L2TargetNorm *phon_find_target_by_ipa(TargetLanguage lang, const char *ipa);
const L2TargetNorm *phon_match_word_target(TargetLanguage lang, const char *word_text,
                                           const char *word_ipa,
                                           const L2TargetNorm **out_tone_target);

#define PRON_MAX_PHRASE_WORDS 64

typedef struct {
    int word_idx;
    int evaluated;
    const L2TargetNorm *target;
    const L2TargetNorm *tone_target;
    JudgeResult judge;
    int has_tone_judge;
    JudgeResult tone_judge;
    double combined_score;
    int combined_pass;
} WordEvalResult;

typedef struct {
    WordEvalResult items[PRON_MAX_PHRASE_WORDS];
    int count;
    int evaluated_count;
    int passed_count;
    double mean_score_0_100;
    int worst_item_idx; /* index into items[], -1 if none */
} PhraseEvalResult;

/* Evaluate an entire aligned phrase word by word against L2 targets */
int phon_evaluate_phrase(const SpeakerProfile *profile, TargetLanguage lang,
                         const float *samples, size_t num_frames, int sample_rate,
                         const AlignWord *words, int word_count,
                         PhraseEvalResult *out);

#ifdef __cplusplus
}
#endif

#endif /* PRON_PHONETICS_H */
