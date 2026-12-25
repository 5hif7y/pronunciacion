#ifndef PRON_PHONETICS_H
#define PRON_PHONETICS_H

#include "dsp.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LANG_MANDARIN = 0,
    LANG_GERMAN   = 1
} TargetLanguage;

typedef enum {
    PHONEME_VOWEL = 0,
    PHONEME_FRICATIVE = 1,
    PHONEME_STOP = 2,
    PHONEME_TONE = 3
} PhonemeClass;

/* Speaker calibration profile extracted from native L1 samples (e.g. Spanish) */
typedef struct {
    int calibrated;
    /* L1 anchor vowels: /i/, /e/, /a/, /o/, /u/ */
    double l1_f1[5];
    double l1_f2[5];
    double l1_f3[5];
    int l1_vowel_set[5];

    /* Derived anatomical & normalization variables */
    double vtl_cm;          /* Fitch (1997) vocal tract length estimate (cm) */
    double formant_disp_hz; /* Delta-F dispersion (Hz) */
    double alpha_nearey;    /* Nearey-2 / VTLN uniform scaling factor vs reference */
    double mu_f1, sd_f1;    /* Lobanov mean/sd for F1 */
    double mu_f2, sd_f2;    /* Lobanov mean/sd for F2 */
    double mu_f3, sd_f3;    /* Lobanov mean/sd for F3 */

    /* Consonant & pitch anchors */
    double s_cog_hz;        /* Native /s/ Center of Gravity (Hz) */
    double beta_sibilant;   /* Ratio s_cog_hz / ref_s_cog_hz */
    double base_vot_ms;     /* Native unaspirated /p,t,k/ VOT */
    double f0_min_hz;       /* Comfortable pitch floor (Hz) */
    double f0_max_hz;       /* Comfortable pitch ceiling (Hz) */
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

    /* Fricative norms */
    double ref_cog_hz;
    double cog_tol_hz;

    /* Stop VOT norms (ms) */
    double vot_min_ms, vot_max_ms;

    /* Tone Chao target [start, mid, end] in [1..5] */
    double chao_start, chao_mid, chao_end;
} L2TargetNorm;

/* Speaker-adapted L2 prediction & judge verdict */
typedef struct {
    double pred_f1_hz, pred_f2_hz, pred_f3_hz;
    double pred_cog_hz;
    double mahalanobis_dist;
    double score_0_100;
    int pass; /* 1 = good, 0 = needs adjustment */
    char feedback[512];
} JudgeResult;

/* Psychoacoustic & tone conversions */
double phon_hz_to_bark(double hz);
double phon_bark_to_hz(double bark);
double phon_hz_to_semitones(double hz, double ref_hz);
double phon_hz_to_chao_t(double hz, double f0_min, double f0_max);

/* Initialize SpeakerProfile with default Spanish male reference (Bradlow 1995) */
void phon_profile_init_default(SpeakerProfile *p);

/* Recompute vtl_cm, alpha_nearey, mu/sd, beta_sibilant from measured L1 anchors */
void phon_profile_recompute(SpeakerProfile *p);

/* Set one L1 anchor vowel (idx: 0=/i/, 1=/e/, 2=/a/, 3=/o/, 4=/u/) */
void phon_profile_set_l1_vowel(SpeakerProfile *p, int idx, double f1, double f2, double f3);

/* Access built-in L2 target catalog (Mandarin & German) */
int phon_get_target_count(TargetLanguage lang);
const L2TargetNorm *phon_get_target(TargetLanguage lang, int index);

/* Project L2 population norm onto the speaker's anatomy and evaluate observed acoustics */
JudgeResult phon_judge_production(const SpeakerProfile *profile,
                                  const L2TargetNorm *target,
                                  const AcousticAnalysis *obs);

#ifdef __cplusplus
}
#endif

#endif /* PRON_PHONETICS_H */
