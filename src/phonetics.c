#include "phonetics.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reference Spanish male anchor vowels: F1 & F2 verified from Bradlow (1995, JASA 97(3), Table I)
 * Order: 0=/i/, 1=/e/, 2=/a/, 3=/o/, 4=/u/
 * TODO(biblio): Bradlow (1995) solo reporta F1 y F2 del español. Verificar F3 y F4 de referencia
 * del español con un corpus acustico completo (ej. Martinez Celdran / Quilis) [docs/textos-adeudados.md]. */
static const double REF_ES_F1[5] = { 286.0,  458.0,  638.0,  460.0,  322.0 };
static const double REF_ES_F2[5] = {2147.0, 1814.0, 1353.0, 1019.0,  992.0 };
static const double REF_ES_F3[5] = {2950.0, 2550.0, 2500.0, 2450.0, 2350.0 };
static const double REF_ES_F4[5] = {3700.0, 3550.0, 3500.0, 3450.0, 3400.0 };

/* CoG reference for alveolar /s/ verified against Jongman et al. (2000) (M1=6133 global, ~7000 W2, peak=6839 Hz) */
static const double REF_ES_S_COG = 6500.0;

/* Built-in Mandarin Chinese L2 targets:
 * - Vowel & syllabic approximant norms verified from Zee & Lee (2001, Eurospeech, Table 1 Beijing male, n=50).
 * - Sibilant CoG & articulation verified from Svantesson (1983, Table 1), Li & Gu (2015), Lee (2008),
 *   Hamann (2002) and Halle & Stevens (1997).
 * - VOT ranges validated with Lisker & Abramson (1964, Table 5 Cantonese & Fig. 8 trimodal norms).
 * - Tones verified with Chao (1930) and Lee & Zee (2003, JIPA). */
static const L2TargetNorm MANDARIN_TARGETS[] = {
    {
        .ipa = "y", .label = "Mandarin /y/ (u con dieresis: nu, xu)", .example = "nǚ / xū",
        .lang = LANG_MANDARIN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 310.1, .ref_f2 = 2030.6, .ref_f3 = 2418.6,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.80, .sd_f3_bark = 0.80,
        .f3_weight = 0.90, .is_front_rounded = 1
    },
    {
        .ipa = "ɤ", .label = "Mandarin /ɤ/ (e posterior [ɤ->ʌ]: he, ge)", .example = "hē / gē",
        .lang = LANG_MANDARIN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 441.4, .ref_f2 = 1059.3, .ref_f3 = 2861.2,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0
    },
    {
        .ipa = "ɹ̩", .label = "Mandarin /ɹ̩/ (vocal apical alveolar: si, zi)", .example = "sī / zī",
        .lang = LANG_MANDARIN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 396.5, .ref_f2 = 1295.9, .ref_f3 = 2922.6,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85,
        .f3_weight = 0.45, .is_front_rounded = 0
    },
    {
        .ipa = "ɻ̩", .label = "Mandarin /ɻ̩/ (vocal apical postalveolar: shi, zhi)", .example = "shī / zhī",
        .lang = LANG_MANDARIN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 411.0, .ref_f2 = 1632.5, .ref_f3 = 1962.1,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85,
        .f3_weight = 0.90, .is_front_rounded = 0
    },
    {
        .ipa = "əɚ", .label = "Mandarin /əɚ/ (diptongo rotico: er)", .example = "ér / èr",
        .lang = LANG_MANDARIN, .pclass = PHONEME_DIPHTHONG,
        .ref_f1 = 654.1, .ref_f2 = 1220.4, .ref_f3 = 2258.3,
        .ref_f1_end = 428.3, .ref_f2_end = 1434.6, .ref_f3_end = 1810.8,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85,
        .f3_weight = 0.90
    },
    {
        .ipa = "ʂ", .label = "Mandarin /ʂ/ (sh apical post-alveolar)", .example = "shī / shān",
        .lang = LANG_MANDARIN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 3400.0, .cog_tol_hz = 700.0, .ref_peak_hz = 2500.0
    },
    {
        .ipa = "ɕ", .label = "Mandarin /ɕ/ (x anterodorsal post-alveolar)", .example = "xī / xiǎo",
        .lang = LANG_MANDARIN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 5400.0, .cog_tol_hz = 850.0, .ref_peak_hz = 5000.0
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
        .chao_start = 2.1, .chao_mid = 1.1, .chao_end = 3.6
    },
    {
        .ipa = "51", .label = "Mandarin Tono 4 [51] (descendente)", .example = "mà (regañar)",
        .lang = LANG_MANDARIN, .pclass = PHONEME_TONE,
        .chao_start = 4.8, .chao_mid = 3.0, .chao_end = 1.2
    }
};

/* Built-in German L2 targets:
 * 16 monophthongs + 3 diphthongs verified from Kiel Corpus (Patzold & Simpson 1997, Table 2a male medians)
 * + tense/lax bimodal duration contrasts from Gao et al. (2020) (DR = 2.13..2.45; /a:-a/ duration-dominated).
 * Fricative source physics (/ç, x/ wall sources) verified with Shadle (1991); VOT with Lisker & Abramson (1964).
 * Note: F2(o:) = 907 Hz < F2(u:) = 961 Hz and /ə/ is close (F1 = 370 Hz) per Patzold & Simpson (1997).
 * TODO(biblio): Validar momentos M1..M4 especificos de /ç/ y /x/ en corpus aleman (Jongman 2000 cubre solo ingles)
 * con Badin (1989) o corpus de fricativas alemanas [docs/textos-adeudados.md #3]. */
static const L2TargetNorm GERMAN_TARGETS[] = {
    {
        .ipa = "yː", .label = "Aleman /yː/ (ü tensa larga)", .example = "müde / fühlen",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 310.0, .ref_f2 = 1505.0, .ref_f3 = 2205.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.80, .sd_f3_bark = 0.75,
        .f3_weight = 0.90, .is_front_rounded = 1,
        .ref_dur_ms = 160.0, .dur_weight = 0.55, .is_tense = 1
    },
    {
        .ipa = "ʏ", .label = "Aleman /ʏ/ (ü laxa corta)", .example = "Mücke / füllen",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 374.0, .ref_f2 = 1431.0, .ref_f3 = 2284.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.80, .sd_f3_bark = 0.75,
        .f3_weight = 0.90, .is_front_rounded = 1,
        .ref_dur_ms = 70.0, .dur_weight = 0.55, .is_tense = 0
    },
    {
        .ipa = "øː", .label = "Aleman /øː/ (ö tensa larga)", .example = "schön / Höhle",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 375.0, .ref_f2 = 1458.0, .ref_f3 = 2220.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.80, .sd_f3_bark = 0.75,
        .f3_weight = 0.90, .is_front_rounded = 1,
        .ref_dur_ms = 155.0, .dur_weight = 0.55, .is_tense = 1
    },
    {
        .ipa = "œ", .label = "Aleman /œ/ (ö laxa corta)", .example = "Hölle / können",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 437.0, .ref_f2 = 1504.0, .ref_f3 = 2179.0,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.80, .sd_f3_bark = 0.80,
        .f3_weight = 0.90, .is_front_rounded = 1,
        .ref_dur_ms = 70.0, .dur_weight = 0.55, .is_tense = 0
    },
    {
        .ipa = "iː", .label = "Aleman /iː/ (i tensa larga)", .example = "Miete / bieten",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 290.0, .ref_f2 = 1986.0, .ref_f3 = 2493.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 160.0, .dur_weight = 0.55, .is_tense = 1
    },
    {
        .ipa = "ɪ", .label = "Aleman /ɪ/ (i laxa corta)", .example = "Mitte / bitten",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 343.0, .ref_f2 = 1803.0, .ref_f3 = 2483.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 70.0, .dur_weight = 0.55, .is_tense = 0
    },
    {
        .ipa = "eː", .label = "Aleman /eː/ (e tensa cerrada)", .example = "Beet / beten",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 372.0, .ref_f2 = 1879.0, .ref_f3 = 2486.0,
        .sd_f1_bark = 0.50, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 155.0, .dur_weight = 0.55, .is_tense = 1
    },
    {
        .ipa = "ɛ", .label = "Aleman /ɛ/ (e laxa abierta)", .example = "Bett / kennen",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 498.0, .ref_f2 = 1639.0, .ref_f3 = 2451.0,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 72.0, .dur_weight = 0.55, .is_tense = 0
    },
    {
        .ipa = "aː", .label = "Aleman /aː/ (a larga - duracion)", .example = "Staat / Bahn",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 639.0, .ref_f2 = 1225.0, .ref_f3 = 2477.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90,
        .f3_weight = 0.30, .is_front_rounded = 0,
        .ref_dur_ms = 190.0, .dur_weight = 0.75, .is_tense = 1
    },
    {
        .ipa = "a", .label = "Aleman /a/ (a corta - duracion)", .example = "Stadt / Bann",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 608.0, .ref_f2 = 1309.0, .ref_f3 = 2466.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90,
        .f3_weight = 0.30, .is_front_rounded = 0,
        .ref_dur_ms = 78.0, .dur_weight = 0.75, .is_tense = 0
    },
    {
        .ipa = "oː", .label = "Aleman /oː/ (o tensa cerrada)", .example = "Ofen / Sohn",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 380.0, .ref_f2 = 907.0, .ref_f3 = 2415.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 155.0, .dur_weight = 0.55, .is_tense = 1
    },
    {
        .ipa = "ɔ", .label = "Aleman /ɔ/ (o laxa abierta)", .example = "offen / Sonne",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 506.0, .ref_f2 = 1060.0, .ref_f3 = 2415.0,
        .sd_f1_bark = 0.60, .sd_f2_bark = 0.80, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 70.0, .dur_weight = 0.55, .is_tense = 0
    },
    {
        .ipa = "uː", .label = "Aleman /uː/ (u tensa larga)", .example = "Mus / spuken",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 309.0, .ref_f2 = 961.0, .ref_f3 = 2366.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 155.0, .dur_weight = 0.55, .is_tense = 1
    },
    {
        .ipa = "ʊ", .label = "Aleman /ʊ/ (u laxa corta)", .example = "muss / spucken",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 382.0, .ref_f2 = 1058.0, .ref_f3 = 2363.0,
        .sd_f1_bark = 0.55, .sd_f2_bark = 0.85, .sd_f3_bark = 0.85,
        .f3_weight = 0.35, .is_front_rounded = 0,
        .ref_dur_ms = 70.0, .dur_weight = 0.55, .is_tense = 0
    },
    {
        .ipa = "ə", .label = "Aleman /ə/ (schwa cerrada)", .example = "bitte / Gabe",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 370.0, .ref_f2 = 1521.0, .ref_f3 = 2368.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90,
        .f3_weight = 0.30, .is_front_rounded = 0
    },
    {
        .ipa = "ɐ", .label = "Aleman /ɐ/ (r vocalizada final)", .example = "besser / Vater",
        .lang = LANG_GERMAN, .pclass = PHONEME_VOWEL,
        .ref_f1 = 503.0, .ref_f2 = 1372.0, .ref_f3 = 2430.0,
        .sd_f1_bark = 0.65, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90,
        .f3_weight = 0.30, .is_front_rounded = 0
    },
    {
        .ipa = "aɪ", .label = "Aleman /aɪ/ (diptongo ei/ai)", .example = "mein / Kaiser",
        .lang = LANG_GERMAN, .pclass = PHONEME_DIPHTHONG,
        .ref_f1 = 594.0, .ref_f2 = 1332.0, .ref_f3 = 2450.0,
        .ref_f1_end = 459.0, .ref_f2_end = 1636.0,
        .sd_f1_bark = 0.70, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90
    },
    {
        .ipa = "aʊ", .label = "Aleman /aʊ/ (diptongo au)", .example = "Haus / Baum",
        .lang = LANG_GERMAN, .pclass = PHONEME_DIPHTHONG,
        .ref_f1 = 566.0, .ref_f2 = 1059.0, .ref_f3 = 2400.0,
        .ref_f1_end = 438.0, .ref_f2_end = 967.0,
        .sd_f1_bark = 0.70, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90
    },
    {
        .ipa = "ɔʏ", .label = "Aleman /ɔʏ/ (diptongo eu/äu)", .example = "heute / Bäume",
        .lang = LANG_GERMAN, .pclass = PHONEME_DIPHTHONG,
        .ref_f1 = 477.0, .ref_f2 = 1046.0, .ref_f3 = 2350.0,
        .ref_f1_end = 398.0, .ref_f2_end = 1440.0,
        .sd_f1_bark = 0.70, .sd_f2_bark = 0.85, .sd_f3_bark = 0.90
    },
    {
        .ipa = "ç", .label = "Aleman /ç/ (ich-Laut palatal)", .example = "ich / Mädchen",
        .lang = LANG_GERMAN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 4400.0, .cog_tol_hz = 900.0, .ref_peak_hz = 3200.0
    },
    {
        .ipa = "x", .label = "Aleman /x/ (ach-Laut velar)", .example = "ach / Buch",
        .lang = LANG_GERMAN, .pclass = PHONEME_FRICATIVE,
        .ref_cog_hz = 1850.0, .cog_tol_hz = 650.0, .ref_peak_hz = 1350.0
    },
    {
        .ipa = "pʰ", .label = "Aleman /pʰ,tʰ,kʰ/ (oclusiva aspirada)", .example = "Pass / Tag / kalt",
        .lang = LANG_GERMAN, .pclass = PHONEME_STOP,
        .vot_min_ms = 48.0, .vot_max_ms = 130.0
    }
};

/* Traunmüller (1990), JASA 88(1), DOI 10.1121/1.399849 (±0.05 Bark in 0.2-6.7 kHz) */
double phon_hz_to_bark(double hz) {
    if (hz <= 0.0) return 0.0;
    return (26.81 * hz) / (1960.0 + hz) - 0.53;
}

/* Extended Bark with Traunmüller (1990) upper-edge correction for sibilants > 6.7 kHz (z > 20.1) */
double phon_hz_to_bark_ext(double hz) {
    double z = phon_hz_to_bark(hz);
    if (z > 20.1) z = z + 0.22 * (z - 20.1);
    return z;
}

double phon_bark_to_hz(double bark) {
    double z = bark + 0.53;
    if (z < 0.0) z = 0.0;
    if (z >= 26.8) z = 26.79;
    return 1960.0 * z / (26.81 - z);
}

double phon_hz_to_semitones(double hz, double ref_hz) {
    if (hz <= 0.0 || ref_hz <= 0.0) return 0.0;
    return 12.0 * log2(hz / ref_hz);
}

/* Chao (1930) 5-level tone scale [1..5] on log(F0), enforcing an 8-semitone floor */
double phon_hz_to_chao_t(double hz, double f0_min, double f0_max) {
    if (hz <= 0.0 || f0_min <= 0.0) return 1.0;
    double min_span_max = f0_min * pow(2.0, 8.0 / 12.0); /* 8 semitones (~1.587x) */
    double eff_max = (f0_max > min_span_max) ? f0_max : min_span_max;
    double t = 1.0 + 4.0 * (log(hz / f0_min) / log(eff_max / f0_min));
    if (t < 1.0) t = 1.0;
    if (t > 5.0) t = 5.0;
    return t;
}

/* Barreda & Nearey (2018, Appendix): empirical within-speaker repetition SD (Hz) */
double phon_repetition_sd_hz(double freq_hz) {
    if (freq_hz <= 0.0) return 0.0;
    return 0.423 * pow(freq_hz, 0.662);
}

/* Adaptive LPC ceiling: 5000 Hz for VTL >= 16 cm (typical male), 5500 Hz for VTL < 16 cm (female/child)
 * (Fitch 1997; Story 2005; Patzold & Simpson 1997) */
double phon_profile_max_formant_hz(const SpeakerProfile *p) {
    if (!p) return 5000.0;
    return (p->vtl_cm > 0.0 && p->vtl_cm < 16.0) ? 5500.0 : 5000.0;
}

/* Effective second formant F2' (Stevens 1998 Sec. 4.2.7 & 6.6; Chistovich & Lublinskaya 1979):
 * When Z3 - Z2 < 3.5 Bark (front vowels), F2 and F3 integrate perceptually into a single
 * spectral center of gravity F2' between F2 and F3; otherwise F2' ~= F2. */
double phon_compute_f2_prime_hz(double f1_hz, double f2_hz, double f3_hz) {
    (void)f1_hz;
    if (f2_hz <= 0.0) return 0.0;
    if (f3_hz <= f2_hz) return f2_hz;
    double z2 = phon_hz_to_bark(f2_hz);
    double z3 = phon_hz_to_bark(f3_hz);
    double dz = z3 - z2;
    if (dz >= 3.5) return f2_hz;
    /* Smooth integration weight rising as Z3 approaches Z2 (max ~0.45 toward F3) */
    double w = 0.45 * (1.0 - dz / 3.5);
    double z_eff = z2 + w * dz;
    return phon_bark_to_hz(z_eff);
}

int phon_profile_calibrated_vowel_count(const SpeakerProfile *p) {
    if (!p) return 0;
    int c = 0;
    for (int i = 0; i < 5; i++) {
        if (p->l1_vowel_set[i]) c++;
    }
    return c;
}

void phon_profile_init_default(SpeakerProfile *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < 5; i++) {
        p->l1_f1[i] = REF_ES_F1[i];
        p->l1_f2[i] = REF_ES_F2[i];
        p->l1_f3[i] = REF_ES_F3[i];
        p->l1_f4[i] = REF_ES_F4[i];
        p->l1_vowel_set[i] = 0;
        p->l1_vowel_reps[i] = 0;
    }
    p->s_cog_hz = REF_ES_S_COG;
    p->base_vot_ms = 18.0;
    p->f0_min_hz = 95.0;
    p->f0_max_hz = 190.0;
    phon_profile_recompute(p);
}

void phon_profile_set_l1_vowel_ex(SpeakerProfile *p, int idx, double f1, double f2, double f3, double f4) {
    if (!p || idx < 0 || idx >= 5) return;
    int r = p->l1_vowel_reps[idx];
    if (r <= 0) {
        if (f1 > 100.0) p->l1_f1[idx] = f1;
        if (f2 > 300.0) p->l1_f2[idx] = f2;
        p->l1_vowel_reps[idx] = 1;
    } else {
        double nr = (double)(r + 1);
        if (f1 > 100.0) p->l1_f1[idx] = (p->l1_f1[idx] * (double)r + f1) / nr;
        if (f2 > 300.0) p->l1_f2[idx] = (p->l1_f2[idx] * (double)r + f2) / nr;
        p->l1_vowel_reps[idx] = r + 1;
    }

    /* Independent repetition counters for F3 and F4 prevent default male values from bleeding in */
    if (f3 > 1000.0) {
        int r3 = p->l1_f3_reps[idx];
        p->l1_f3[idx] = (r3 <= 0) ? f3 : ((p->l1_f3[idx] * (double)r3 + f3) / (double)(r3 + 1));
        p->l1_f3_reps[idx] = r3 + 1;
    }
    if (f4 > 2000.0) {
        int r4 = p->l1_f4_reps[idx];
        p->l1_f4[idx] = (r4 <= 0) ? f4 : ((p->l1_f4[idx] * (double)r4 + f4) / (double)(r4 + 1));
        p->l1_f4_reps[idx] = r4 + 1;
    }

    p->l1_vowel_set[idx] = 1;
    p->calibrated = 1;
    phon_profile_recompute(p);
}

void phon_profile_set_l1_vowel(SpeakerProfile *p, int idx, double f1, double f2, double f3) {
    phon_profile_set_l1_vowel_ex(p, idx, f1, f2, f3, 0.0);
}

void phon_profile_recompute(SpeakerProfile *p) {
    if (!p) return;

    /* Nearey-2 / CLIH uniform log-scaling factor vs reference Spanish space (no F0!)
     * Equal weight per calibrated vowel category per Morrison & Nearey (2006, revised Eq. 2)
     * & Barreda & Nearey (2018) to avoid inventory or missing-formant bias. */
    double vowel_log_sum = 0.0;
    int vowel_log_n = 0;
    double disp_sum = 0.0;
    int disp_n = 0;

    /* Least-squares uniform-tube VTL estimator (avoids F2 telescopic cancellation in Fitch N=3):
     * L_LS = (c / 4) * sum((2n-1)^2) / sum((2n-1) * F_n), with c = 35300 cm/s (Fant 1960). */
    double ls_num = 0.0;
    double ls_den = 0.0;

    double s1 = 0.0, s2 = 0.0, s3 = 0.0;
    for (int i = 0; i < 5; i++) {
        s1 += p->l1_f1[i];
        s2 += p->l1_f2[i];
        s3 += p->l1_f3[i];

        if (!p->calibrated || p->l1_vowel_set[i]) {
            double v_sum = 0.0;
            int v_k = 0;
            if (p->l1_f1[i] > 50.0) { v_sum += log(p->l1_f1[i] / REF_ES_F1[i]); v_k++; }
            if (p->l1_f2[i] > 100.0) { v_sum += log(p->l1_f2[i] / REF_ES_F2[i]); v_k++; }
            if (p->l1_f3[i] > 500.0) { v_sum += log(p->l1_f3[i] / REF_ES_F3[i]); v_k++; }
            if (v_k > 0) {
                vowel_log_sum += v_sum / (double)v_k;
                vowel_log_n++;
            }

            /* Reject laryngeal tube resonance (~3200 Hz, Chiba & Kajiyama Cap. XI Sec. 48) masquerading as F4 */
            int has_f4 = (p->l1_f4[i] > p->l1_f3[i] + 250.0 && p->l1_f4[i] > 3250.0 && p->l1_f4[i] < 5500.0);
            if (p->l1_f3[i] > p->l1_f2[i] && p->l1_f2[i] > p->l1_f1[i]) {
                double df = has_f4
                                ? ((p->l1_f4[i] - p->l1_f1[i]) / 3.0)
                                : ((p->l1_f3[i] - p->l1_f1[i]) / 2.0);
                disp_sum += df;
                disp_n++;

                /* Uniform-tube least-squares accumulation over F1..F3 (and F4 if measured) */
                ls_num += 1.0 * 1.0 + 3.0 * 3.0 + 5.0 * 5.0;
                ls_den += 1.0 * p->l1_f1[i] + 3.0 * p->l1_f2[i] + 5.0 * p->l1_f3[i];
                if (has_f4) {
                    ls_num += 7.0 * 7.0;
                    ls_den += 7.0 * p->l1_f4[i];
                }
            }
        }
    }

    p->alpha_nearey = (vowel_log_n > 0) ? exp(vowel_log_sum / (double)vowel_log_n) : 1.0;
    /* Physical sanity bounds from Chiba & Kajiyama (Cap. XIII Sec. 57: child/adult ratio ~1.7) */
    if (p->alpha_nearey < 0.75) p->alpha_nearey = 0.75;
    if (p->alpha_nearey > 1.75) p->alpha_nearey = 1.75;
    p->formant_disp_hz = (disp_n > 0) ? (disp_sum / (double)disp_n) : 1000.0;
    p->vtl_cm = (ls_den > 100.0) ? ((35300.0 / 4.0) * (ls_num / ls_den)) : 17.5;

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

int phon_profile_save_json(const SpeakerProfile *p, const char *path) {
    if (!p || !path) return -1;
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;

    fprintf(fp, "{\n");
    fprintf(fp, "  \"calibrated\": %d,\n", p->calibrated);
    fprintf(fp, "  \"l1_f1\": [%.2f, %.2f, %.2f, %.2f, %.2f],\n",
            p->l1_f1[0], p->l1_f1[1], p->l1_f1[2], p->l1_f1[3], p->l1_f1[4]);
    fprintf(fp, "  \"l1_f2\": [%.2f, %.2f, %.2f, %.2f, %.2f],\n",
            p->l1_f2[0], p->l1_f2[1], p->l1_f2[2], p->l1_f2[3], p->l1_f2[4]);
    fprintf(fp, "  \"l1_f3\": [%.2f, %.2f, %.2f, %.2f, %.2f],\n",
            p->l1_f3[0], p->l1_f3[1], p->l1_f3[2], p->l1_f3[3], p->l1_f3[4]);
    fprintf(fp, "  \"l1_f4\": [%.2f, %.2f, %.2f, %.2f, %.2f],\n",
            p->l1_f4[0], p->l1_f4[1], p->l1_f4[2], p->l1_f4[3], p->l1_f4[4]);
    fprintf(fp, "  \"l1_vowel_set\": [%d, %d, %d, %d, %d],\n",
            p->l1_vowel_set[0], p->l1_vowel_set[1], p->l1_vowel_set[2], p->l1_vowel_set[3], p->l1_vowel_set[4]);
    fprintf(fp, "  \"l1_vowel_reps\": [%d, %d, %d, %d, %d],\n",
            p->l1_vowel_reps[0], p->l1_vowel_reps[1], p->l1_vowel_reps[2], p->l1_vowel_reps[3], p->l1_vowel_reps[4]);
    fprintf(fp, "  \"l1_f3_reps\": [%d, %d, %d, %d, %d],\n",
            p->l1_f3_reps[0], p->l1_f3_reps[1], p->l1_f3_reps[2], p->l1_f3_reps[3], p->l1_f3_reps[4]);
    fprintf(fp, "  \"l1_f4_reps\": [%d, %d, %d, %d, %d],\n",
            p->l1_f4_reps[0], p->l1_f4_reps[1], p->l1_f4_reps[2], p->l1_f4_reps[3], p->l1_f4_reps[4]);
    fprintf(fp, "  \"s_cog_hz\": %.2f,\n", p->s_cog_hz);
    fprintf(fp, "  \"base_vot_ms\": %.2f,\n", p->base_vot_ms);
    fprintf(fp, "  \"f0_min_hz\": %.2f,\n", p->f0_min_hz);
    fprintf(fp, "  \"f0_max_hz\": %.2f,\n", p->f0_max_hz);
    fprintf(fp, "  \"s_calibrated\": %d,\n", p->s_calibrated);
    fprintf(fp, "  \"f0_min_cal\": %d,\n", p->f0_min_cal);
    fprintf(fp, "  \"f0_max_cal\": %d\n", p->f0_max_cal);
    fprintf(fp, "}\n");
    fclose(fp);
    return 0;
}

static int parse_double_array5(const char *buf, const char *key, double out[5]) {
    const char *p = strstr(buf, key);
    if (!p) return -1;
    p = strchr(p, '[');
    if (!p) return -1;
    return (sscanf(p + 1, " %lf , %lf , %lf , %lf , %lf",
                   &out[0], &out[1], &out[2], &out[3], &out[4]) == 5) ? 0 : -1;
}

static int parse_int_array5(const char *buf, const char *key, int out[5]) {
    const char *p = strstr(buf, key);
    if (!p) return -1;
    p = strchr(p, '[');
    if (!p) return -1;
    return (sscanf(p + 1, " %d , %d , %d , %d , %d",
                   &out[0], &out[1], &out[2], &out[3], &out[4]) == 5) ? 0 : -1;
}

static int parse_double_field(const char *buf, const char *key, double *out) {
    const char *p = strstr(buf, key);
    if (!p) return -1;
    p = strchr(p, ':');
    if (!p) return -1;
    return (sscanf(p + 1, " %lf", out) == 1) ? 0 : -1;
}

static int parse_int_field(const char *buf, const char *key, int *out) {
    const char *p = strstr(buf, key);
    if (!p) return -1;
    p = strchr(p, ':');
    if (!p) return -1;
    return (sscanf(p + 1, " %d", out) == 1) ? 0 : -1;
}

int phon_profile_load_json(SpeakerProfile *p, const char *path) {
    if (!p || !path) return -1;
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;

    char buf[4096];
    size_t nr = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    if (nr == 0) return -1;
    buf[nr] = '\0';

    SpeakerProfile tmp;
    phon_profile_init_default(&tmp);

    parse_int_field(buf, "\"calibrated\"", &tmp.calibrated);
    parse_double_array5(buf, "\"l1_f1\"", tmp.l1_f1);
    parse_double_array5(buf, "\"l1_f2\"", tmp.l1_f2);
    parse_double_array5(buf, "\"l1_f3\"", tmp.l1_f3);
    parse_double_array5(buf, "\"l1_f4\"", tmp.l1_f4);
    parse_int_array5(buf, "\"l1_vowel_set\"", tmp.l1_vowel_set);
    parse_int_array5(buf, "\"l1_vowel_reps\"", tmp.l1_vowel_reps);
    if (parse_int_array5(buf, "\"l1_f3_reps\"", tmp.l1_f3_reps) != 0)
        memcpy(tmp.l1_f3_reps, tmp.l1_vowel_reps, sizeof(tmp.l1_f3_reps));
    if (parse_int_array5(buf, "\"l1_f4_reps\"", tmp.l1_f4_reps) != 0)
        memcpy(tmp.l1_f4_reps, tmp.l1_vowel_reps, sizeof(tmp.l1_f4_reps));
    parse_double_field(buf, "\"s_cog_hz\"", &tmp.s_cog_hz);
    parse_double_field(buf, "\"base_vot_ms\"", &tmp.base_vot_ms);
    parse_double_field(buf, "\"f0_min_hz\"", &tmp.f0_min_hz);
    parse_double_field(buf, "\"f0_max_hz\"", &tmp.f0_max_hz);
    parse_int_field(buf, "\"s_calibrated\"", &tmp.s_calibrated);
    parse_int_field(buf, "\"f0_min_cal\"", &tmp.f0_min_cal);
    parse_int_field(buf, "\"f0_max_cal\"", &tmp.f0_max_cal);

    phon_profile_recompute(&tmp);
    *p = tmp;
    return 0;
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

static double effective_sd_bark(double target_sd_bark, double pred_hz) {
    double base = (target_sd_bark > 0.1) ? target_sd_bark : 0.75;
    double rep_hz = phon_repetition_sd_hz(pred_hz);
    double floor_bark = 1.5 * (phon_hz_to_bark(pred_hz + rep_hz) - phon_hz_to_bark(pred_hz));
    return (base > floor_bark) ? base : floor_bark;
}

/* Classify approximate stop place of articulation using Sussman et al. (1993) locus equations:
 * F2_onset = k * F2_vowel + c (intercept c scaled by speaker alpha_nearey). */
static const char *classify_stop_locus(double f2_onset, double f2_vowel, double alpha) {
    if (f2_onset <= 100.0 || f2_vowel <= 100.0) return "";
    double d_lab = fabs(f2_onset - (0.76 * f2_vowel + 240.0 * alpha));
    double d_alv = fabs(f2_onset - (0.36 * f2_vowel + 1152.0 * alpha));
    double d_vel = fabs(f2_onset - (0.88 * f2_vowel + 402.0 * alpha));
    if (d_alv <= d_lab && d_alv <= d_vel) return "alveolar";
    if (d_lab <= d_vel) return "labial";
    return "velar";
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

        if (obs->formants.count >= 3 && obs->formants.freq[2] > obs->formants.freq[1]) {
            res.z3_minus_z2_bark = phon_hz_to_bark(obs->formants.freq[2]) - phon_hz_to_bark(obs->formants.freq[1]);
            res.f2_prime_hz = phon_compute_f2_prime_hz(obs->formants.freq[0], obs->formants.freq[1], obs->formants.freq[2]);
        } else {
            res.f2_prime_hz = obs->formants.freq[1];
        }

        double sd1 = effective_sd_bark(target->sd_f1_bark, res.pred_f1_hz);
        double sd2 = effective_sd_bark(target->sd_f2_bark, res.pred_f2_hz);
        double sd3 = effective_sd_bark(target->sd_f3_bark, res.pred_f3_hz);

        double z1 = e1 / sd1;
        double z2 = e2 / sd2;
        double z3 = e3 / sd3;
        double w3 = (target->f3_weight > 0.0) ? target->f3_weight : 0.35;

        /* Bimodal quality + duration scoring for German tense/lax pairs (Gao et al. 2020) */
        double z_dur = 0.0;
        double w_dur = 0.0;
        if (target->ref_dur_ms > 10.0 && target->dur_weight > 0.0 && obs->duration_ms > 5.0) {
            /* Log-ratio duration error: +/-0.45 in ln(D/D_ref) (~1.57x) is ~1 SD */
            double lr = log(obs->duration_ms / target->ref_dur_ms);
            /* Only penalize wrong direction strongly (too short for tense, too long for lax) */
            if ((target->is_tense && lr < 0.0) || (!target->is_tense && lr > 0.0)) {
                z_dur = lr / 0.35;
                w_dur = target->dur_weight;
            }
        }

        double dm = sqrt(z1 * z1 + z2 * z2 + w3 * z3 * z3 + w_dur * z_dur * z_dur);

        /* VISC: Vowel Inherent Spectral Change (20% -> 80%, Strange & Bohn 1998; Hillenbrand 1995) */
        if (obs->formants_20.count >= 2 && obs->formants_80.count >= 2 &&
            obs->formants_20.freq[0] > 100.0 && obs->formants_80.freq[0] > 100.0) {
            res.visc_df1_bark = phon_hz_to_bark(obs->formants_80.freq[0]) - phon_hz_to_bark(obs->formants_20.freq[0]);
            res.visc_df2_bark = phon_hz_to_bark(obs->formants_80.freq[1]) - phon_hz_to_bark(obs->formants_20.freq[1]);
            res.visc_glide_bark = hypot(res.visc_df1_bark, res.visc_df2_bark);
            if (obs->duration_ms >= 80.0 && res.visc_glide_bark > 1.45) {
                res.visc_excess_diphthong = 1;
                double excess = res.visc_glide_bark - 1.45;
                dm = sqrt(dm * dm + 0.18 * excess * excess);
            }
        }

        int missing_critical_f3 = ((obs->formants.count < 3 || obs->formants.freq[2] <= 500.0) &&
                                   (target->is_front_rounded || w3 >= 0.80));
        double pass_thresh = missing_critical_f3 ? 1.05 : 1.35;

        res.mahalanobis_dist = dm;
        res.score_0_100 = 100.0 * exp(-0.28 * dm * dm);
        if (missing_critical_f3 && res.score_0_100 > 85.0) res.score_0_100 = 85.0;
        res.pass = (dm <= pass_thresh);

        if (res.pass) {
            if (missing_critical_f3) {
                snprintf(res.feedback, sizeof(res.feedback),
                         "En zona F1/F2 (D_M=%.2f), pero F3 no detectado: verifica redondeamiento/rotizacion.",
                         dm);
            } else if (res.visc_excess_diphthong) {
                snprintf(res.feedback, sizeof(res.feedback),
                         "En zona (D_M=%.2f), pero ligera diptongacion (VISC=%.1f Bk): mantene la vocal estable.",
                         dm, res.visc_glide_bark);
            } else {
                snprintf(res.feedback, sizeof(res.feedback),
                         "Excelente! Dentro de tu zona objetivo (D_M=%.2f, dur=%.0f ms).",
                         dm, obs->duration_ms);
            }
        } else {
            char hint[320] = "";
            /* Priority 1: duration mismatch on duration-dominated contrasts like /a:-a/ (Gao 2020) */
            if (w_dur >= 0.5 && fabs(z_dur) >= 1.2) {
                snprintf(hint, sizeof(hint), "%s",
                         target->is_tense
                             ? "Duracion muy corta: sostene la vocal mas tiempo (contraste largo/corto)."
                             : "Duracion muy larga: acorta la vocal (vocal laxa/corta).");
            }
            /* Priority 2: F3 lip-rounding diagnostic on front rounded vowels (Fant 1960; Stevens 1998) */
            else if (target->is_front_rounded && z3 > 1.15) {
                snprintf(hint, sizeof(hint),
                         "F3 alto (+%.0f Hz): proyecta y redondea mas los labios (sin retraer la lengua).",
                         obs->formants.freq[2] - res.pred_f3_hz);
            }
            /* Priority 3: Synergistic vocal-tract axes (Story 2005):
             * phi1: u1 = (z1 - z2) / sqrt(2) ([i] <-> [a,o])
             * phi2: u2 = (z1 + z2) / sqrt(2) ([u] <-> [ae]) */
            else {
                double u1 = (z1 - z2) * 0.70710678;
                double u2 = (z1 + z2) * 0.70710678;
                if (fabs(z1) > 1.0 && fabs(z2) > 1.0 && fabs(u1) >= fabs(u2)) {
                    snprintf(hint, sizeof(hint), "%s",
                             u1 > 0.0
                                 ? "Eje phi1: subi y adelanta el cuerpo de la lengua (hacia /i/)."
                                 : "Eje phi1: baja y retrae la lengua abriendo un poco la mandibula.");
                } else if (fabs(z1) > 1.0 && fabs(z2) > 1.0) {
                    snprintf(hint, sizeof(hint), "%s",
                             u2 > 0.0
                                 ? "Eje phi2: cerra mas la boca y redondea/proyecta labios (hacia /u/)."
                                 : "Eje phi2: abri mas la mandibula y relaja el redondeamiento labial.");
                } else if (fabs(z1) >= fabs(z2) && fabs(z1) >= fabs(z3)) {
                    snprintf(hint, sizeof(hint), "%s",
                             z1 > 0.0 ? "F1 alto: cerra mas la mandibula / subi la lengua."
                                      : "F1 bajo: abri un poco mas la boca / baja la lengua.");
                } else if (fabs(z2) >= fabs(z3)) {
                    snprintf(hint, sizeof(hint), "%s",
                             z2 < 0.0 ? "F2 bajo: lleva la lengua mas hacia adelante."
                                      : "F2 alto: retrae la lengua o redondea mas los labios.");
                } else {
                    snprintf(hint, sizeof(hint), "%s",
                             z3 > 0.0 ? "F3 alto: proyecta y redondea mas los labios."
                                      : "F3 bajo: relaja ligeramente el redondeamiento labial.");
                }
            }
            snprintf(res.feedback, sizeof(res.feedback), "Ajuste (D_M=%.2f): %s", dm, hint);
        }
    } else if (target->pclass == PHONEME_DIPHTHONG) {
        res.pred_f1_hz     = target->ref_f1 * profile->alpha_nearey;
        res.pred_f2_hz     = target->ref_f2 * profile->alpha_nearey;
        res.pred_f1_end_hz = target->ref_f1_end * profile->alpha_nearey;
        res.pred_f2_end_hz = target->ref_f2_end * profile->alpha_nearey;

        if (obs->formants_onset.count < 2 || obs->formants_offset.count < 2) {
            res.mahalanobis_dist = 9.9;
            res.score_0_100 = 0.0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "No se detectaron formantes en inicio/final del diptongo.");
            return res;
        }

        double sd1s = effective_sd_bark(target->sd_f1_bark, res.pred_f1_hz);
        double sd2s = effective_sd_bark(target->sd_f2_bark, res.pred_f2_hz);
        double sd1e = effective_sd_bark(target->sd_f1_bark, res.pred_f1_end_hz);
        double sd2e = effective_sd_bark(target->sd_f2_bark, res.pred_f2_end_hz);
        double z1s = (phon_hz_to_bark(obs->formants_onset.freq[0]) - phon_hz_to_bark(res.pred_f1_hz)) / sd1s;
        double z2s = (phon_hz_to_bark(obs->formants_onset.freq[1]) - phon_hz_to_bark(res.pred_f2_hz)) / sd2s;
        double z1e = (phon_hz_to_bark(obs->formants_offset.freq[0]) - phon_hz_to_bark(res.pred_f1_end_hz)) / sd1e;
        double z2e = (phon_hz_to_bark(obs->formants_offset.freq[1]) - phon_hz_to_bark(res.pred_f2_end_hz)) / sd2e;
        double z3e = 0.0;
        if (target->ref_f3_end > 500.0 && obs->formants_offset.count >= 3 && obs->formants_offset.freq[2] > 500.0) {
            double pred_f3_end = target->ref_f3_end * profile->alpha_nearey;
            double sd3e = effective_sd_bark(target->sd_f3_bark, pred_f3_end);
            z3e = (phon_hz_to_bark(obs->formants_offset.freq[2]) - phon_hz_to_bark(pred_f3_end)) / sd3e;
        }

        double dm = sqrt(0.5 * (z1s * z1s + z2s * z2s + z1e * z1e + z2e * z2e) + 0.6 * z3e * z3e);

        /* VISC glide magnitude for diphthong trajectory check */
        const FormantResult *v20 = (obs->formants_20.count >= 2) ? &obs->formants_20 : &obs->formants_onset;
        const FormantResult *v80 = (obs->formants_80.count >= 2) ? &obs->formants_80 : &obs->formants_offset;
        if (v20->count >= 2 && v80->count >= 2 && v20->freq[0] > 100.0 && v80->freq[0] > 100.0) {
            res.visc_df1_bark = phon_hz_to_bark(v80->freq[0]) - phon_hz_to_bark(v20->freq[0]);
            res.visc_df2_bark = phon_hz_to_bark(v80->freq[1]) - phon_hz_to_bark(v20->freq[1]);
            res.visc_glide_bark = hypot(res.visc_df1_bark, res.visc_df2_bark);
        }

        res.mahalanobis_dist = dm;
        res.score_0_100 = 100.0 * exp(-0.26 * dm * dm);
        res.pass = (dm <= 1.55);

        if (res.pass) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "Diptongo /%s/ logrado! Trayectoria F2: %.0f -> %.0f Hz (VISC=%.1f Bk, D_M=%.2f).",
                     target->ipa, obs->formants_onset.freq[1], obs->formants_offset.freq[1],
                     res.visc_glide_bark, dm);
        } else if (target->ref_f3_end > 500.0 && z3e > 1.2) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "Falta rotizacion final en /%s/ (D_M=%.2f): eleva/retrae la punta lingual para bajar F3.",
                     target->ipa, dm);
        } else if (res.visc_glide_bark > 0.0 && res.visc_glide_bark < 0.55) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "Movimiento insuficiente en /%s/ (VISC=%.1f Bk, D_M=%.2f): desliza del inicio al cierre.",
                     target->ipa, res.visc_glide_bark, dm);
        } else {
            double err_start = hypot(z1s, z2s);
            double err_end   = hypot(z1e, z2e);
            snprintf(res.feedback, sizeof(res.feedback),
                     err_start >= err_end
                         ? "Inicio del diptongo desviado (D_M=%.2f): ajusta la vocal inicial."
                         : "Cierre del diptongo insuficiente (D_M=%.2f): completa el deslizamiento hacia el final.",
                     dm);
        }
    } else if (target->pclass == PHONEME_FRICATIVE) {
        /* Combine CoG (M1) + spectral peak (eta^2=0.512, Jongman 2000) scaled by speaker sibilant ratio */
        res.pred_cog_hz = target->ref_cog_hz * profile->beta_sibilant;
        double tol = (target->cog_tol_hz > 100.0) ? target->cog_tol_hz : 800.0;
        double diff_cog = obs->moments.cog - res.pred_cog_hz;
        double z_cog = fabs(diff_cog) / tol;

        double z = z_cog;
        if (target->ref_peak_hz > 500.0 && obs->moments.peak_hz > 300.0) {
            double pred_peak = target->ref_peak_hz * profile->beta_sibilant;
            double z_peak = fabs(obs->moments.peak_hz - pred_peak) / (tol * 1.2);
            z = sqrt(0.65 * z_cog * z_cog + 0.35 * z_peak * z_peak);
        }

        res.mahalanobis_dist = z;
        res.score_0_100 = 100.0 * exp(-0.4 * z * z);
        res.pass = (z <= 1.3);

        /* Differentiate obstacle sibilants (/s, ʂ, ɕ/) vs wall sources (/ç, x/) (Shadle 1991)
         * and apical /ʂ/ vs anterodorsal /ɕ/ postalveolar contrast (Lee 2008; Hamann 2002; Halle & Stevens 1997). */
        int is_wall = (strcmp(target->ipa, "ç") == 0 || strcmp(target->ipa, "x") == 0);
        int is_apical_sh = (strcmp(target->ipa, "ʂ") == 0);
        int is_dorsal_x  = (strcmp(target->ipa, "ɕ") == 0);

        if (res.pass) {
            snprintf(res.feedback, sizeof(res.feedback),
                     "Fricativa en rango! CoG=%.0f Hz (obj %.0f), pico=%.0f Hz, M3_Bk=%.2f.",
                     obs->moments.cog, res.pred_cog_hz, obs->moments.peak_hz, obs->moments_bark.skewness);
        } else if (diff_cog > 0.0) {
            snprintf(res.feedback, sizeof(res.feedback),
                     is_wall
                         ? "CoG agudo (%.0f vs %.0f Hz): retrasa la constriccion en el paladar/velo (fuente de pared)."
                         : (is_apical_sh
                                ? "CoG agudo (%.0f vs %.0f Hz): usa la punta detras del reborde alveolar y baja el dorso (apical)."
                                : "CoG agudo (%.0f vs %.0f Hz): retrasa ligeramente la constriccion postalveolar."),
                     obs->moments.cog, res.pred_cog_hz);
        } else {
            snprintf(res.feedback, sizeof(res.feedback),
                     is_wall
                         ? "CoG grave (%.0f vs %.0f Hz): adelanta el dorso hacia el paladar duro."
                         : (is_dorsal_x
                                ? "CoG grave (%.0f vs %.0f Hz): eleva el dorso anterior hacia el paladar (como en /i/, anterodorsal)."
                                : "CoG grave (%.0f vs %.0f Hz): adelanta la constriccion y dirige el chorro hacia los dientes."),
                     obs->moments.cog, res.pred_cog_hz);
        }
    } else if (target->pclass == PHONEME_STOP) {
        if (obs->vot_ms <= (PRON_VOT_NA + 10.0)) {
            res.mahalanobis_dist = 5.0;
            res.score_0_100 = 0.0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "No se detecto VOT claro. Selecciona desde la explosion hasta la vocal.");
        } else if (obs->vot_ms < -5.0) {
            /* Pre-voicing (voicing lead, typical Spanish /b,d,g/ transfer, Lisker & Abramson 1964 Table 2) */
            res.mahalanobis_dist = 2.5 + fabs(obs->vot_ms) / 60.0;
            res.score_0_100 = 100.0 * exp(-0.3 * res.mahalanobis_dist * res.mahalanobis_dist);
            res.pass = 0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "Pre-sonorizacion detectada (VOT=%.1f ms): evita vibrar las cuerdas antes de soltar la oclusion.",
                     obs->vot_ms);
        } else {
            /* Stevens (1998 p. 465): post-VOT locus is reliable for unaspirated stops;
             * for aspirated stops use Forrest (1988) first-40ms burst spectral CoG. */
            int is_aspirated = (target->vot_min_ms >= 40.0);
            const char *place = is_aspirated ? "" : classify_stop_locus(obs->f2_onset_hz, obs->formants.freq[1], profile->alpha_nearey);
            char locus_tag[80] = "";
            if (place[0] != '\0') {
                snprintf(locus_tag, sizeof(locus_tag), " | Locus F2=%.0f Hz (%s)", obs->f2_onset_hz, place);
            } else if (is_aspirated && obs->burst_moments.cog > 200.0) {
                double bcog = obs->burst_moments.cog / profile->beta_sibilant;
                const char *bplace = (bcog < 2200.0) ? "labial" : (bcog < 3600.0 ? "velar" : "alveolar");
                snprintf(locus_tag, sizeof(locus_tag), " | Burst CoG=%.0f Hz (%s)", obs->burst_moments.cog, bplace);
            }

            /* Lisker & Abramson (1964): velars (/k/) have systematically longer VOT (up to ~45-55 ms unaspirated) */
            double eff_max = target->vot_max_ms;
            if (!is_aspirated && strcmp(place, "velar") == 0 && eff_max < 45.0) {
                eff_max = 45.0;
            }

            double mid = 0.5 * (target->vot_min_ms + eff_max);
            double half = 0.5 * (eff_max - target->vot_min_ms);
            if (obs->vot_ms >= target->vot_min_ms && obs->vot_ms <= eff_max) {
                res.mahalanobis_dist = fabs(obs->vot_ms - mid) / (half > 5.0 ? half : 15.0);
                res.score_0_100 = 95.0;
                res.pass = 1;
                snprintf(res.feedback, sizeof(res.feedback),
                         "VOT correcto (%.1f ms, rango %.0f-%.0f ms)%s.",
                         obs->vot_ms, target->vot_min_ms, eff_max, locus_tag);
            } else {
                double err = (obs->vot_ms < target->vot_min_ms)
                                 ? (target->vot_min_ms - obs->vot_ms)
                                 : (obs->vot_ms - eff_max);
                res.mahalanobis_dist = 1.0 + err / 20.0;
                res.score_0_100 = 100.0 * exp(-0.3 * res.mahalanobis_dist * res.mahalanobis_dist);
                res.pass = 0;
                snprintf(res.feedback, sizeof(res.feedback),
                         obs->vot_ms < target->vot_min_ms
                             ? "VOT corto (%.1f ms): falta aspiracion, solta mas aire%s."
                             : "VOT largo (%.1f ms): demasiada aspiracion para no aspirada%s.",
                         obs->vot_ms, locus_tag);
            }
        }
    } else if (target->pclass == PHONEME_TONE) {
        /* Dynamic Chao (1930) contour evaluation over time-normalized F0(tau) */
        double sq_err = 0.0;
        int n_pts = 0;
        double err_start = 0.0, err_end = 0.0;
        int n_start = 0, n_end = 0;

        for (int i = 0; i < PRON_CONTOUR_POINTS; i++) {
            if (!obs->pitch_contour.voiced[i] || obs->pitch_contour.f0_hz[i] <= 0.0) continue;
            double tau = (double)i / (double)(PRON_CONTOUR_POINTS - 1);
            /* Piecewise-linear Chao target through (0, start) -> (0.5, mid) -> (1, end) */
            double t_ref = (tau <= 0.5)
                               ? (target->chao_start + (target->chao_mid - target->chao_start) * (tau * 2.0))
                               : (target->chao_mid + (target->chao_end - target->chao_mid) * ((tau - 0.5) * 2.0));
            double t_obs = phon_hz_to_chao_t(obs->pitch_contour.f0_hz[i], profile->f0_min_hz, profile->f0_max_hz);
            res.chao_obs[i] = t_obs;
            res.chao_valid[i] = 1;
            double d = t_obs - t_ref;
            sq_err += d * d;
            n_pts++;
            if (i <= 2) { err_start += d; n_start++; }
            if (i >= PRON_CONTOUR_POINTS - 3) { err_end += d; n_end++; }
        }

        if (n_pts >= 3) {
            res.has_chao_contour = 1;
            double rmse = sqrt(sq_err / (double)n_pts);
            res.mahalanobis_dist = rmse;
            res.score_0_100 = 100.0 * exp(-0.45 * rmse * rmse);
            res.pass = (rmse <= 0.90);

            if (res.pass) {
                snprintf(res.feedback, sizeof(res.feedback),
                         "Contorno tonal [%s] correcto! RMSE=%.2f niveles Chao (%d pts).",
                         target->ipa, rmse, n_pts);
            } else {
                double es = (n_start > 0) ? (err_start / (double)n_start) : 0.0;
                double ee = (n_end > 0) ? (err_end / (double)n_end) : 0.0;
                if (fabs(es) >= fabs(ee)) {
                    snprintf(res.feedback, sizeof(res.feedback),
                             es < 0.0 ? "Tono [%s] (RMSE=%.2f): empezo muy grave, arranca mas alto."
                                      : "Tono [%s] (RMSE=%.2f): empezo muy agudo, arranca mas bajo.",
                             target->ipa, rmse);
                } else {
                    snprintf(res.feedback, sizeof(res.feedback),
                             ee < 0.0 ? "Tono [%s] (RMSE=%.2f): falta subida al final del contorno."
                                      : "Tono [%s] (RMSE=%.2f): no baja lo suficiente hacia el final.",
                             target->ipa, rmse);
                }
            }
        } else if (obs->pitch.voiced) {
            double t_val = phon_hz_to_chao_t(obs->pitch.f0_hz, profile->f0_min_hz, profile->f0_max_hz);
            double err = fabs(t_val - target->chao_mid);
            res.mahalanobis_dist = err;
            res.score_0_100 = 100.0 * exp(-0.4 * err * err);
            res.pass = (err <= 1.0);
            snprintf(res.feedback, sizeof(res.feedback),
                     "F0=%.1f Hz -> Chao T=%.1f (objetivo medio %.1f).",
                     obs->pitch.f0_hz, t_val, target->chao_mid);
        } else {
            res.mahalanobis_dist = 5.0;
            res.score_0_100 = 0.0;
            snprintf(res.feedback, sizeof(res.feedback),
                     "No se detecto F0 sonoro en el segmento seleccionado.");
        }
    }

    return res;
}

const L2TargetNorm *phon_find_target_by_ipa(TargetLanguage lang, const char *ipa) {
    if (!ipa || !ipa[0]) return NULL;
    int n = phon_get_target_count(lang);
    for (int i = 0; i < n; i++) {
        const L2TargetNorm *t = phon_get_target(lang, i);
        if (t && strcmp(t->ipa, ipa) == 0) return t;
    }
    return NULL;
}

static void lower_ascii_copy(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        /* Map common UTF-8 uppercase umlauts Ü(C3 9C)->ü(C3 BC), Ö(C3 96)->ö(C3 B6), Ä(C3 84)->ä(C3 A4) */
        if (c == 0xC3 && src[i + 1] != '\0' && j + 2 < cap) {
            unsigned char c2 = (unsigned char)src[i + 1];
            if (c2 == 0x9C) c2 = 0xBC;
            else if (c2 == 0x96) c2 = 0xB6;
            else if (c2 == 0x84) c2 = 0xA4;
            dst[j++] = (char)c;
            dst[j++] = (char)c2;
            i++;
            continue;
        }
        dst[j++] = (char)c;
    }
    dst[j] = '\0';
}

/* Detect Mandarin tone 1..4 from Pinyin diacritics or trailing digit */
static const L2TargetNorm *detect_mandarin_tone_target(const char *w) {
    if (!w || !w[0]) return NULL;
    static const char *T1[] = { "ā", "ē", "ī", "ō", "ū", "ǖ", NULL };
    static const char *T2[] = { "á", "é", "í", "ó", "ú", "ǘ", NULL };
    static const char *T3[] = { "ǎ", "ě", "ǐ", "ǒ", "ǔ", "ǚ", NULL };
    static const char *T4[] = { "à", "è", "ì", "ò", "ù", "ǜ", NULL };

    for (int i = 0; T1[i]; i++) if (strstr(w, T1[i])) return phon_find_target_by_ipa(LANG_MANDARIN, "55");
    for (int i = 0; T2[i]; i++) if (strstr(w, T2[i])) return phon_find_target_by_ipa(LANG_MANDARIN, "35");
    for (int i = 0; T3[i]; i++) if (strstr(w, T3[i])) return phon_find_target_by_ipa(LANG_MANDARIN, "214");
    for (int i = 0; T4[i]; i++) if (strstr(w, T4[i])) return phon_find_target_by_ipa(LANG_MANDARIN, "51");

    size_t len = strlen(w);
    while (len > 0 && (w[len - 1] == '.' || w[len - 1] == ',' || w[len - 1] == '!' || w[len - 1] == '?')) len--;
    if (len > 0) {
        char last = w[len - 1];
        if (last == '1') return phon_find_target_by_ipa(LANG_MANDARIN, "55");
        if (last == '2') return phon_find_target_by_ipa(LANG_MANDARIN, "35");
        if (last == '3') return phon_find_target_by_ipa(LANG_MANDARIN, "214");
        if (last == '4') return phon_find_target_by_ipa(LANG_MANDARIN, "51");
    }
    return NULL;
}

const L2TargetNorm *phon_match_word_target(TargetLanguage lang, const char *word_text,
                                           const char *word_ipa,
                                           const L2TargetNorm **out_tone_target) {
    if (out_tone_target) *out_tone_target = NULL;

    char wlow[ALIGN_MAX_TEXT * 2];
    lower_ascii_copy(word_text, wlow, sizeof(wlow));

    const L2TargetNorm *tone_t = (lang == LANG_MANDARIN) ? detect_mandarin_tone_target(wlow) : NULL;
    if (out_tone_target) *out_tone_target = tone_t;

    /* 1. Explicit IPA match (longest IPA substring in catalog wins) */
    if (word_ipa && word_ipa[0]) {
        int n = phon_get_target_count(lang);
        const L2TargetNorm *best = NULL;
        size_t best_len = 0;
        for (int i = 0; i < n; i++) {
            const L2TargetNorm *t = phon_get_target(lang, i);
            if (!t || !t->ipa[0]) continue;
            size_t ilen = strlen(t->ipa);
            if (ilen > best_len && strstr(word_ipa, t->ipa) != NULL) {
                best = t;
                best_len = ilen;
            }
        }
        if (best) {
            if (best->pclass == PHONEME_TONE && out_tone_target) *out_tone_target = NULL;
            return best;
        }
    }

    if (!wlow[0]) return tone_t;

    /* 2. Language-specific orthography / Pinyin heuristics */
    if (lang == LANG_MANDARIN) {
        if (strstr(wlow, "ü") || strstr(wlow, "ǖ") || strstr(wlow, "ǘ") ||
            strstr(wlow, "ǚ") || strstr(wlow, "ǜ") ||
            strstr(wlow, "yu") || strstr(wlow, "yū") || strstr(wlow, "yú") || strstr(wlow, "yǔ") || strstr(wlow, "yù") ||
            strstr(wlow, "ju") || strstr(wlow, "qu") || strstr(wlow, "xu")) {
            return phon_find_target_by_ipa(LANG_MANDARIN, "y");
        }
        if (strstr(wlow, "er") || strstr(wlow, "ēr") || strstr(wlow, "ér") || strstr(wlow, "ěr") || strstr(wlow, "èr")) {
            return phon_find_target_by_ipa(LANG_MANDARIN, "əɚ");
        }
        if (strncmp(wlow, "sh", 2) == 0) {
            return phon_find_target_by_ipa(LANG_MANDARIN, "ʂ");
        }
        if (wlow[0] == 'x') {
            return phon_find_target_by_ipa(LANG_MANDARIN, "ɕ");
        }
        if (strncmp(wlow, "zh", 2) == 0 && (strstr(wlow, "i") || strstr(wlow, "ī") || strstr(wlow, "í") || strstr(wlow, "ǐ") || strstr(wlow, "ì"))) {
            return phon_find_target_by_ipa(LANG_MANDARIN, "ɻ̩");
        }
        if ((wlow[0] == 's' || wlow[0] == 'z' || wlow[0] == 'c') &&
            (strstr(wlow, "i") || strstr(wlow, "ī") || strstr(wlow, "í") || strstr(wlow, "ǐ") || strstr(wlow, "ì"))) {
            return phon_find_target_by_ipa(LANG_MANDARIN, "ɹ̩");
        }
        if (strstr(wlow, "e") || strstr(wlow, "ē") || strstr(wlow, "é") || strstr(wlow, "ě") || strstr(wlow, "è")) {
            return phon_find_target_by_ipa(LANG_MANDARIN, "ɤ");
        }
        if (wlow[0] == 'p' || wlow[0] == 't' || wlow[0] == 'k') {
            return phon_find_target_by_ipa(LANG_MANDARIN, "pʰ");
        }
        if (wlow[0] == 'b' || wlow[0] == 'd' || wlow[0] == 'g') {
            return phon_find_target_by_ipa(LANG_MANDARIN, "p");
        }
        if (tone_t) {
            if (out_tone_target) *out_tone_target = NULL;
            return tone_t;
        }
        return NULL;
    } else {
        /* German orthography heuristics */
        if (strstr(wlow, "äu") || strstr(wlow, "eu")) return phon_find_target_by_ipa(LANG_GERMAN, "ɔʏ");
        if (strstr(wlow, "ei") || strstr(wlow, "ai")) return phon_find_target_by_ipa(LANG_GERMAN, "aɪ");
        if (strstr(wlow, "au")) return phon_find_target_by_ipa(LANG_GERMAN, "aʊ");

        /* Umlauts: check double consonant after ü/ö for lax short vs tense long */
        const char *pu = strstr(wlow, "ü");
        if (pu) {
            const char *after = pu + 2; /* UTF-8 'ü' is 2 bytes */
            int lax = (after[0] && after[1] && after[0] == after[1] && after[0] != 'h') ||
                      (strncmp(after, "ck", 2) == 0) || (strncmp(after, "tz", 2) == 0);
            return phon_find_target_by_ipa(LANG_GERMAN, lax ? "ʏ" : "yː");
        }
        const char *po = strstr(wlow, "ö");
        if (po) {
            const char *after = po + 2;
            int lax = (after[0] && after[1] && after[0] == after[1] && after[0] != 'h') ||
                      (strncmp(after, "ck", 2) == 0);
            return phon_find_target_by_ipa(LANG_GERMAN, lax ? "œ" : "øː");
        }
        /* ich-Laut /ç/ vs ach-Laut /x/ (skip 'sch') */
        const char *pch = strstr(wlow, "ch");
        if (pch && !(pch > wlow && *(pch - 1) == 's')) {
            int back = 0;
            if (pch > wlow) {
                char prev = *(pch - 1);
                if (prev == 'a' || prev == 'o' || prev == 'u') back = 1;
            }
            return phon_find_target_by_ipa(LANG_GERMAN, back ? "x" : "ç");
        }
        if (strstr(wlow, "ie")) return phon_find_target_by_ipa(LANG_GERMAN, "iː");
        if (strstr(wlow, "aa") || strstr(wlow, "ah")) return phon_find_target_by_ipa(LANG_GERMAN, "aː");
        if (strstr(wlow, "ee") || strstr(wlow, "eh")) return phon_find_target_by_ipa(LANG_GERMAN, "eː");
        if (strstr(wlow, "oo") || strstr(wlow, "oh")) return phon_find_target_by_ipa(LANG_GERMAN, "oː");
        if (strstr(wlow, "uh")) return phon_find_target_by_ipa(LANG_GERMAN, "uː");
        if (wlow[0] == 'p' || wlow[0] == 't' || wlow[0] == 'k') return phon_find_target_by_ipa(LANG_GERMAN, "pʰ");
        if (strstr(wlow, "a")) return phon_find_target_by_ipa(LANG_GERMAN, "a");
        if (strstr(wlow, "i")) return phon_find_target_by_ipa(LANG_GERMAN, "ɪ");
        if (strstr(wlow, "e")) return phon_find_target_by_ipa(LANG_GERMAN, "ɛ");
        if (strstr(wlow, "o")) return phon_find_target_by_ipa(LANG_GERMAN, "ɔ");
        if (strstr(wlow, "u")) return phon_find_target_by_ipa(LANG_GERMAN, "ʊ");
        return NULL;
    }
}

int phon_evaluate_phrase(const SpeakerProfile *profile, TargetLanguage lang,
                         const float *samples, size_t num_frames, int sample_rate,
                         const AlignWord *words, int word_count,
                         PhraseEvalResult *out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    out->worst_item_idx = -1;
    if (!profile || !samples || num_frames == 0 || sample_rate <= 0 || !words || word_count <= 0) {
        return 0;
    }

    double max_f = phon_profile_max_formant_hz(profile);
    double sum_score = 0.0;
    double worst_score = 101.0;

    for (int i = 0; i < word_count && out->count < PRON_MAX_PHRASE_WORDS; i++) {
        const AlignWord *w = &words[i];
        if (!w->has_time || w->end_time <= w->start_time + 0.02) continue;

        const L2TargetNorm *tone_t = NULL;
        const L2TargetNorm *target = phon_match_word_target(lang, w->text, w->ipa, &tone_t);
        if (!target) continue;

        WordEvalResult *it = &out->items[out->count];
        it->word_idx = i;
        it->target = target;
        it->tone_target = tone_t;

        AcousticAnalysis anal = dsp_analyze_segment(samples, num_frames, sample_rate,
                                                    w->start_time, w->end_time, max_f);
        it->judge = phon_judge_production(profile, target, &anal);
        it->evaluated = 1;

        if (tone_t && tone_t != target && target->pclass != PHONEME_TONE) {
            it->tone_judge = phon_judge_production(profile, tone_t, &anal);
            it->has_tone_judge = 1;
            it->combined_score = 0.60 * it->judge.score_0_100 + 0.40 * it->tone_judge.score_0_100;
            it->combined_pass = (it->judge.pass && it->tone_judge.pass);
        } else {
            it->combined_score = it->judge.score_0_100;
            it->combined_pass = it->judge.pass;
        }

        sum_score += it->combined_score;
        if (it->combined_pass) out->passed_count++;
        if (it->combined_score < worst_score) {
            worst_score = it->combined_score;
            out->worst_item_idx = out->count;
        }
        out->evaluated_count++;
        out->count++;
    }

    if (out->evaluated_count > 0) {
        out->mean_score_0_100 = sum_score / (double)out->evaluated_count;
    }
    return out->evaluated_count;
}
