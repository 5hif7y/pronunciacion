#include "phonetics.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Reference Spanish male anchor vowels (Bradlow 1995, JASA 97(3), DOI 10.1121/1.412064)
 * Order: 0=/i/, 1=/e/, 2=/a/, 3=/o/, 4=/u/ */
static const double REF_ES_F1[5] = { 286.0,  458.0,  738.0,  501.0,  315.0 };
static const double REF_ES_F2[5] = {2147.0, 1814.0, 1414.0,  956.0,  812.0 };
static const double REF_ES_F3[5] = {2950.0, 2550.0, 2500.0, 2450.0, 2350.0 };
static const double REF_ES_S_COG = 6500.0; /* Typical alveolar /s/ CoG in Hz */

/* Built-in Mandarin Chinese L2 targets (Lee & Zee 2003, Svantesson) */
static const L2TargetNorm MANDARIN_TARGETS[] = {
    {
        .ipa = "y", .label = "Mandarin /y/ (u con dieresis: nu, xu)", .example = "nǚ / xū",
        .lang = LANG_MANDARIN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 290.0, .ref_f2 = 1850.0, .ref_f3 = 2250.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85
    },
    {
        .ipa = "ɤ", .label = "Mandarin /ɤ/ (e posterior: he, ge)", .example = "hē / gē",
        .lang = LANG_MANDARIN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 490.0, .ref_f2 = 1180.0, .ref_f3 = 2500.0,
        .sd_f1_bark = 0.70, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90
    },
    {
        .ipa = "ʂ", .label = "Mandarin /ʂ/ (sh retrofleja)", .example = "shī / shān",
        .lang = LANG_MANDARIN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 3400.0, .cog_tol_hz = 750.0
    },
    {
        .ipa = "ɕ", .label = "Mandarin /ɕ/ (x alveolo-palatal)", .example = "xī / xiǎo",
        .lang = LANG_MANDARIN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 5400.0, .cog_tol_hz = 850.0
    },
    {
        .ipa = "pʰ", .label = "Mandarin /pʰ,tʰ,kʰ/ (aspirada: p, t, k)", .example = "pā / tā / kā",
        .lang = LANG_MANDARIN, .pclass = PHONEME_STOP,
        .vot_min_ms = 55.0, .vot_max_ms = 140.0
    },
    {
        .ipa = "p", .label = "Mandarin /p,t,k/ (no aspirada: b, d, g)", .example = "bā / dā / gā",
        .lang = LANG_MANDARIN, .pclass = PHONEME_STOP,
        .vot_min_ms = 4.0, .vot_max_ms = 32.0
    },
    {
        .ipa = "55", .label = "Mandarin Tono 1 [55] (alto constante)", .example = "mā (madre)",
        .lang = LANG_MANDARIN, .pclass = PHONEME_TONE,
        .chao_start = 4.8, .chao_mid = 4.8, .chao_end = 4.8
    },
    {
        .ipa = "35", .label = "Mandarin Tono 2 [35] (ascendente)", .example = "má (cáñamo)",
        .lang = LANG_MANDARIN, .pclass = PHONEME_TONE,
        .chao_start = 2.8, .chao_mid = 3.8, .chao_end = 4.8
    },
    {
        .ipa = "214", .label = "Mandarin Tono 3 [214] (bajo)", .example = "mǎ (caballo)",
        .lang = LANG_MANDARIN, .pclass = PHONEME_TONE,
        .chao_start = 2.0, .chao_mid = 1.0, .chao_end = 3.5
    },
    {
        .ipa = "51", .label = "Mandarin Tono 4 [51] (descendente)", .example = "mà (regañar)",
        .lang = LANG_MANDARIN, .pclass = PHONEME_TONE,
        .chao_start = 4.8, .chao_mid = 3.0, .chao_end = 1.2
    }
};

/* Built-in German L2 targets (Pätzold & Simpson 1997, Gao et al. 2020) */
static const L2TargetNorm GERMAN_TARGETS[] = {
    {
        .ipa = "yː", .label = "Aleman /yː/ (ü tensa larga)", .example = "müde / fühlen",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 290.0, .ref_f2 = 1750.0, .ref_f3 = 2180.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85
    },
    {
        .ipa = "ʏ", .label = "Aleman /ʏ/ (ü laja corta)", .example = "Mücke / füllen",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 400.0, .ref_f2 = 1520.0, .ref_f3 = 2250.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85
    },
    {
        .ipa = "øː", .label = "Aleman /øː/ (ö tensa larga)", .example = "schön / Höhle",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 385.0, .ref_f2 = 1520.0, .ref_f3 = 2220.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85
    },
    {
        .ipa = "œ", .label = "Aleman /œ/ (ö laja corta)", .example = "Hölle / können",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 515.0, .ref_f2 = 1410.0, .ref_f3 = 2350.0,
        .sd_f1_bark = 0.70, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90
    },
    {
        .ipa = "ɪ", .label = "Aleman /ɪ/ (i laja corta)", .example = "Mitte / bitten",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 400.0, .ref_f2 = 1850.0, .ref_f3 = 2580.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90
    },
    {
        .ipa = "ç", .label = "Aleman /ç/ (ich-Laut palatal)", .example = "ich / Mädchen",
        .lang = LANG_GERMAN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 4400.0, .cog_tol_hz = 900.0
    },
    {
        .ipa = "x", .label = "Aleman /x/ (ach-Laut velar)", .example = "ach / Buch",
        .lang = LANG_GERMAN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 1850.0, .cog_tol_hz = 650.0
    },
    {
        .ipa = "pʰ", .label = "Aleman /pʰ,tʰ,kʰ/ (oclusiva aspirada)", .example = "Pass / Tag / kalt",
        .lang = LANG_GERMAN, .pclass = PHONEME_STOP,
        .vot_min_ms = 48.0, .vot_max_ms = 130.0
    }
};

/* Traunmüller (1990), JASA 88(1), DOI 10.1121/1.399849 */
double phon_hz_to_bark(double hz) {
    if (hz <= 0.0) return 0.0;
    return (26.81 * hz) / (1960.0 + hz) - 0.53;
}

double phon_bark_to_hz(double bark) {
    double z = bark + 0.53;
    if (z >= 26.8) z = 26.79;
    return 1960.0 * z / (26.81 - z);
}

double phon_hz_to_semitones(double hz, double ref_hz) {
    if (hz <= 0.0 || ref_hz <= 0.0) return 0.0;
    return 12.0 * log2(hz / ref_hz);
}

double phon_hz_to_chao_t(double hz, double f0_min, double f0_max) {
    if (hz <= 0.0 || f0_min <= 0.0 || f0_max <= f0_min) return 0.0;
    double t = 5.0 * (log10(hz) - log10(f0_min)) / (log10(f0_max) - log10(f0_min));
    if (t < 0.0) t = 0.0;
    if (t > 5.0) t = 5.0;
    return t;
}

void phon_profile_init_default(SpeakerProfile *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < 5; i++) {
        p->l1_f1[i] = REF_ES_F1[i];
        p->l1_f2[i] = REF_ES_F2[i];
        p->l1_f3[i] = REF_ES_F3[i];
        p->l1_vowel_set[i] = 0;
    }
    p->s_cog_hz = REF_ES_S_COG;
    p->base_vot_ms = 18.0;
    p->f0_min_hz = 95.0;
    p->f0_max_hz = 190.0;
    phon_profile_recompute(p);
}

void phon_profile_set_l1_vowel(SpeakerProfile *p, int idx, double f1, double f2, double f3) {
    if (!p || idx < 0 || idx >= 5) return;
    if (f1 > 100.0) p->l1_f1[idx] = f1;
    if (f2 > 300.0) p->l1_f2[idx] = f2;
    if (f3 > 1000.0) p->l1_f3[idx] = f3;
    p->l1_vowel_set[idx] = 1;
    p->calibrated = 1;
    phon_profile_recompute(p);
}

void phon_profile_recompute(SpeakerProfile *p) {
    if (!p) return;

    /* Nearey-2 uniform log-scaling factor vs reference Spanish space */
    double log_sum = 0.0;
    int log_n = 0;
    double disp_sum = 0.0;
    int disp_n = 0;

    double s1 = 0.0, s2 = 0.0, s3 = 0.0;
    for (int i = 0; i < 5; i++) {
        s1 += p->l1_f1[i];
        s2 += p->l1_f2[i];
        s3 += p->l1_f3[i];

        if (!p->calibrated || p->l1_vowel_set[i]) {
            if (p->l1_f1[i] > 50.0) { log_sum += log(p->l1_f1[i] / REF_ES_F1[i]); log_n++; }
            if (p->l1_f2[i] > 100.0) { log_sum += log(p->l1_f2[i] / REF_ES_F2[i]); log_n++; }
            if (p->l1_f3[i] > 500.0) { log_sum += log(p->l1_f3[i] / REF_ES_F3[i]); log_n++; }
            if (p->l1_f3[i] > p->l1_f2[i] && p->l1_f2[i] > p->l1_f1[i]) {
                double df = 0.5 * ((p->l1_f2[i] - p->l1_f1[i]) + (p->l1_f3[i] - p->l1_f2[i]));
                disp_sum += df;
                disp_n++;
            }
        }
    }

    p->alpha_nearey = (log_n > 0) ? exp(log_sum / (double)log_n) : 1.0;
    p->formant_disp_hz = (disp_n > 0) ? (disp_sum / (double)disp_n) : 1000.0;
    /* Fitch (1997): L_hat = c / (2 * delta_F), c = 35000 cm/s */
    p->vtl_cm = (p->formant_disp_hz > 200.0) ? (35000.0 / (2.0 * p->formant_disp_hz)) : 17.5;

    p->mu_f1 = s1 / 5.0;
    p->mu_f2 = s2 / 5.0;
    p->mu_f3 = s3 / 5.0;
    double v1 = 0.0, v2 = 0.0, v3 = 0.0;
    for (int i = 0; i < 5; i++) {
        v1 += (p->l1_f1[i] - p->mu_f1) * (p->l1_f1[i] - p->mu_f1);
        v2 += (p->l1_f2[i] - p->mu_f2) * (p->l1_f2[i] - p->mu_f2);
        v3 += (p->l1_f3[i] - p->mu_f3) * (p->l1_f3[i] - p->mu_f3);
    }
    p->sd_f1 = sqrt(v1 / 5.0);
    p->sd_f2 = sqrt(v2 / 5.0);
    p->sd_f3 = sqrt(v3 / 5.0);
    p->beta_sibilant = (p->s_cog_hz > 1000.0) ? (p->s_cog_hz / REF_ES_S_COG) : 1.0;
}

int phon_get_target_count(TargetLanguage lang) {
    if (lang == LANG_MANDARIN) return (int)(sizeof(MANDARIN_TARGETS) / sizeof(MANDARIN_TARGETS[0]));
    return (int)(sizeof(GERMAN_TARGETS) / sizeof(GERMAN_TARGETS[0]));
}

const L2TargetNorm *phon_get_target(TargetLanguage lang, int index) {
    int n = phon_get_target_count(lang);
    if (index < 0 || index >= n) return NULL;
    return (lang == LANG_MANDARIN) ? &MANDARIN_TARGETS[index] : &GERMAN_TARGETS[index];
}

JudgeResult phon_judge_production(const SpeakerProfile *profile,
                                  const L2TargetNorm *target,
                                  const AcousticAnalysis *obs) {
    JudgeResult res;
    memset(&res, 0, sizeof(res));
    if (!profile || !target || !obs) return res;

    if (target->pclass == PHONEME_VOWEL) {
        res.pred_f1_hz = target->ref_f1 * profile->alpha_nearey;
        res.pred_f2_hz = target->ref_f2 * profile->alpha_nearey;
        res.pred_f3_hz = target->ref_f3 * profile->alpha_nearey;

        if (obs->formants.count < 2) {
            res.mahalanobis_dist = 9.9;
            res.score_0_100 = 0.0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "No se detectaron formantes claros. Selecciona el nucleo estable de la vocal.");
            return res;
        }

        double e1 = phon_hz_to_bark(obs->formants.freq[0]) - phon_hz_to_bark(res.pred_f1_hz);
        double e2 = phon_hz_to_bark(obs->formants.freq[1]) - phon_hz_to_bark(res.pred_f2_hz);
        double e3 = (obs->formants.count >= 3 && obs->formants.freq[2] > 500.0)
                        ? (phon_hz_to_bark(obs->formants.freq[2]) - phon_hz_to_bark(res.pred_f3_hz))
                        : 0.0;

        double z1 = e1 / (target->sd_f1_bark > 0.1 ? target->sd_f1_bark : 0.7);
        double z2 = e2 / (target->sd_f2_bark > 0.1 ? target->sd_f2_bark : 0.85);
        double z3 = e3 / (target->sd_f3_bark > 0.1 ? target->sd_f3_bark : 0.85);
        double dm = sqrt(z1 * z1 + z2 * z2 + 0.7 * z3 * z3);

        res.mahalanobis_dist = dm;
        res.score_0_100 = 100.0 * exp(-0.22 * dm * dm);
        res.pass = (dm <= 1.8);

        if (res.pass) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "Excelente! Dentro de tu zona objetivo (D_M=%.2f).", dm);
        } else {
            char hint[256] = "";
            if (fabs(z1) >= fabs(z2) && fabs(z1) >= fabs(z3)) {
                snprintf(hint, sizeof(hint), "%s",
                         z1 > 0 ? "F1 alto: cerra mas la mandibula / subi la lengua."
                                : "F1 bajo: abri un poco mas la boca / baja la lengua.");
            } else if (fabs(z2) >= fabs(z3)) {
                snprintf(hint, sizeof(hint), "%s",
                         z2 < 0 ? "F2 bajo: lleva la lengua mas hacia adelante."
                                : "F2 alto: retrae la lengua o redondea mas los labios.");
            } else {
                snprintf(hint, sizeof(hint), "%s",
                         z3 > 0 ? "F3 alto: proyecta y redondea mas los labios."
                                : "F3 bajo: relaja ligeramente el redondeamiento labial.");
            }
            snprintf(res.feedback, sizeof(res.feedback), "Ajuste (D_M=%.2f): %s", dm, hint);
        }
    } else if (target->pclass == PHONEME_FRICATIVE) {
        res.pred_cog_hz = target->ref_cog_hz * profile->beta_sibilant;
        double diff = obs->moments.cog - res.pred_cog_hz;
        double z = fabs(diff) / (target->cog_tol_hz > 100.0 ? target->cog_tol_hz : 800.0);
        res.mahalanobis_dist = z;
        res.score_0_100 = 100.0 * exp(-0.4 * z * z);
        res.pass = (z <= 1.3);

        if (res.pass) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "Fricativa en rango! CoG=%.0f Hz (objetivo %.0f Hz).",
                     obs->moments.cog, res.pred_cog_hz);
        } else if (diff > 0.0) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "CoG demasiado agudo (%.0f vs %.0f Hz): retrae el punto de constriccion.",
                     obs->moments.cog, res.pred_cog_hz);
        } else {
            snprintf(res.feedback, sizeof(res.feedback),
                     "CoG demasiado grave (%.0f vs %.0f Hz): adelanta la lengua hacia el paladar/alveolos.",
                     obs->moments.cog, res.pred_cog_hz);
        }
    } else if (target->pclass == PHONEME_STOP) {
        if (obs->vot_ms < 0.0) {
            res.mahalanobis_dist = 5.0;
            res.score_0_100 = 0.0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "No se detecto VOT claro. Selecciona desde la explosion hasta la vocal.");
        } else {
            double mid = 0.5 * (target->vot_min_ms + target->vot_max_ms);
            double half = 0.5 * (target->vot_max_ms - target->vot_min_ms);
            if (obs->vot_ms >= target->vot_min_ms && obs->vot_ms <= target->vot_max_ms) {
                res.mahalanobis_dist = fabs(obs->vot_ms - mid) / (half > 5.0 ? half : 15.0);
                res.score_0_100 = 95.0;
                res.pass = 1;
                snprintf(res.feedback, sizeof(res.feedback),
                         "VOT correcto (%.1f ms, rango %.0f-%.0f ms).",
                         obs->vot_ms, target->vot_min_ms, target->vot_max_ms);
            } else {
                double err = (obs->vot_ms < target->vot_min_ms)
                                 ? (target->vot_min_ms - obs->vot_ms)
                                 : (obs->vot_ms - target->vot_max_ms);
                res.mahalanobis_dist = 1.0 + err / 20.0;
                res.score_0_100 = 100.0 * exp(-0.3 * res.mahalanobis_dist * res.mahalanobis_dist);
                res.pass = 0;
                snprintf(res.feedback, sizeof(res.feedback),
                         obs->vot_ms < target->vot_min_ms
                             ? "VOT corto (%.1f ms): falta aspiracion, solta mas aire."
                             : "VOT largo (%.1f ms): demasiada aspiracion para consonante no aspirada.",
                         obs->vot_ms);
            }
        }
    } else if (target->pclass == PHONEME_TONE) {
        if (!obs->pitch.voiced) {
            res.mahalanobis_dist = 5.0;
            res.score_0_100 = 0.0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "No se detecto F0 sonoro en el segmento seleccionado.");
        } else {
            double t_val = phon_hz_to_chao_t(obs->pitch.f0_hz, profile->f0_min_hz, profile->f0_max_hz);
            double err = fabs(t_val - target->chao_mid);
            res.mahalanobis_dist = err;
            res.score_0_100 = 100.0 * exp(-0.4 * err * err);
            res.pass = (err <= 1.0);
            snprintf(res.feedback, sizeof(res.feedback),
                     "F0=%.1f Hz -> Chao T=%.1f (objetivo medio %.1f).",
                     obs->pitch.f0_hz, t_val, target->chao_mid);
        }
    }

    return res;
}
