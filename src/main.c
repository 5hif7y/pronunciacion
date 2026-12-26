#include "nui.h"
#include "align_model.h"
#include "audio_io.h"
#include "ctc_align.h"
#include "dsp.h"
#include "phonetics.h"
#include "synth.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PEAK_BINS 4000
#define LIVE_TRAIL_MAX 48
#define LIVE_VOWEL_TRAIL_MAX 20
#define MIN_VIEW_DUR 0.05
#define ZOOM_FACTOR 0.15
#define PAN_FACTOR 0.20

/* ALIGN palette (0xAARRGGBB) */
#define COL_BG_DEEP    0xFF0C0C14u
#define COL_BG_PANEL   0xFF111118u
#define COL_BG_ITEM    0xFF16161Fu
#define COL_BORDER     0xFF1E1E2Eu
#define COL_BORDER_LT  0xFF2A2A3Au
#define COL_TEXT       0xFFE0E0E8u
#define COL_TEXT_DIM   0xFF6B6B80u
#define COL_TEXT_MUTED 0xFF3A3A50u
#define COL_ACCENT     0xFFE8A832u
#define COL_BLUE       0xFF4A9EFFu
#define COL_GREEN      0xFF34D399u
#define COL_RED        0xFFF87171u
#define COL_PURPLE     0xFFA855F7u
#define COL_ORANGE     0xFFFB923Cu

static const uint32_t WORD_FILLS[6] = {
    0x38E8A832u, 0x384A9EFFu, 0x3834D399u, 0x38F87171u, 0x38A855F7u, 0x38FBBF24u
};
static const uint32_t WORD_BORDERS[6] = {
    0xFFE8A832u, 0xFF4A9EFFu, 0xFF34D399u, 0xFFF87171u, 0xFFA855F7u, 0xFFFBBF24u
};
static const uint32_t SENT_FILLS[4] = {
    0x22FB923Cu, 0x22A855F7u, 0x224A9EFFu, 0x2234D399u
};
static const uint32_t SENT_BORDERS[4] = {
    0xFFFB923Cu, 0xFFA855F7u, 0xFF4A9EFFu, 0xFF34D399u
};

typedef struct {
    NuiWindow *win;
    NuiUiContext *ui;
    NuiFont *font_reg;
    NuiFont *font_small;
    NuiFont *font_fallback;

    AudioBuffer audio;
    AudioBuffer ref_synth;
    AudioPlayer *player;
    AudioRecorder *recorder;
    int playing_ref_synth;
    float peaks[PEAK_BINS];
    int has_audio;

    /* Non-blocking recording mode: 0 = Start/Stop manual (default, max 5s), 1 = Auto 2s */
    int rec_auto_2s;
    int rec_context;    /* 0 = header Rec, 1 = Juez L2, 2 = Wizard L1 */
    int rec_wiz_step;

    /* Cached wideband STFT spectrogram */
    Spectrogram spec;
    int show_spectrogram;
    double spec_s, spec_e, spec_max_f;

    AlignProject proj;
    NuiGapBuf *trans_buf;

    /* Selection & view */
    double view_start;
    double view_end;
    int has_sel;
    double sel_start;
    double sel_end;
    int dragging_wave;
    double drag_start_time;
    int dragging_minimap;

    /* Cached rects for direct mouse/wheel handling on waveform, spectrogram & minimap */
    NuiUiRect wave_rect;
    NuiUiRect spec_rect;
    NuiUiRect minimap_rect;

    /* UI tabs & selection */
    int list_tab;       /* 0 = Words, 1 = Sentences */
    int right_tab;      /* 0 = Juez L2, 1 = Calibracion L1, 2 = Sentences, 3 = IPA, 4 = Shortcuts */
    int selected_word;  /* -1 = none */
    int selected_sent;  /* -1 = none */
    int split_pos;

    /* Phonetics L1 -> L2 Judge state */
    SpeakerProfile profile;
    int target_lang;    /* 0 = Mandarin, 1 = German */
    int target_idx;
    AcousticAnalysis last_analysis;
    int has_analysis;
    double last_anal_s, last_anal_e;

    /* Guided L1 Calibration Wizard (0..7: /i/,/e/,/a/,/o/,/u/,/s/,F0min,F0max) */
    int wiz_step;

    /* Recent L2 practice history (last 5 attempts for active target) */
    double hist_score[5];
    double hist_dm[5];
    int hist_pass[5];
    int hist_count;
    int hist_lang;
    int hist_target;

    /* Real-time live acoustic tracker during microphone recording */
    int live_tick;
    int live_has_formant;
    double live_f1_ema, live_f2_ema, live_f3_ema;
    double live_trail_f1[LIVE_VOWEL_TRAIL_MAX];
    double live_trail_f2[LIVE_VOWEL_TRAIL_MAX];
    int live_trail_count;
    int live_has_pitch;
    double live_f0_hz;
    double live_chao_val;
    double live_chao_trail[LIVE_TRAIL_MAX];
    int live_chao_valid[LIVE_TRAIL_MAX];
    int live_chao_count;

    /* Full-phrase word-by-word evaluation (heap-allocated to keep stack small) */
    PhraseEvalResult *phrase_eval;
    int has_phrase_eval;

    char status_msg[256];
} AppState;

static double get_dur(const AppState *app) {
    return (app->has_audio && app->audio.duration > 0.0) ? app->audio.duration : 1.0;
}

static void clamp_view(AppState *app) {
    double dur = get_dur(app);
    double vd = app->view_end - app->view_start;
    if (vd < MIN_VIEW_DUR) {
        double m = 0.5 * (app->view_start + app->view_end);
        app->view_start = m - 0.5 * MIN_VIEW_DUR;
        app->view_end = m + 0.5 * MIN_VIEW_DUR;
        vd = MIN_VIEW_DUR;
    }
    if (vd >= dur) {
        app->view_start = 0.0;
        app->view_end = dur;
        return;
    }
    if (app->view_start < 0.0) {
        app->view_end -= app->view_start;
        app->view_start = 0.0;
    }
    if (app->view_end > dur) {
        app->view_start -= (app->view_end - dur);
        app->view_end = dur;
    }
    if (app->view_start < 0.0) app->view_start = 0.0;
    if (app->view_end > dur) app->view_end = dur;
}

static double px_to_time(const AppState *app, int px) {
    if (app->wave_rect.w <= 0) return 0.0;
    double r = (double)(px - app->wave_rect.x) / (double)app->wave_rect.w;
    if (r < 0.0) r = 0.0;
    if (r > 1.0) r = 1.0;
    return app->view_start + r * (app->view_end - app->view_start);
}

static void fmt_time(double t, char *out, size_t cap) {
    if (t < 0.0) { snprintf(out, cap, "--:--"); return; }
    int m = (int)(t / 60.0);
    double s = fmod(t, 60.0);
    snprintf(out, cap, "%d:%05.2f", m, s);
}

static void refresh_analysis(AppState *app) {
    if (!app->has_audio) { app->has_analysis = 0; return; }
    double s = 0.0, e = 0.0;
    if (app->has_sel && (app->sel_end - app->sel_start) > 0.01) {
        s = app->sel_start; e = app->sel_end;
    } else if (app->selected_word >= 0 && app->selected_word < app->proj.word_count &&
               app->proj.words[app->selected_word].has_time) {
        s = app->proj.words[app->selected_word].start_time;
        e = app->proj.words[app->selected_word].end_time;
    } else {
        app->has_analysis = 0;
        return;
    }

    if (!app->has_analysis || fabs(s - app->last_anal_s) > 1e-4 || fabs(e - app->last_anal_e) > 1e-4) {
        double max_f = phon_profile_max_formant_hz(&app->profile);
        app->last_analysis = dsp_analyze_segment(app->audio.samples, app->audio.num_frames,
                                                 app->audio.sample_rate, s, e, max_f);
        app->last_anal_s = s;
        app->last_anal_e = e;
        app->has_analysis = 1;
    }
}

static void on_audio_loaded(AppState *app) {
    app->has_audio = 1;
    audio_compute_peaks(&app->audio, app->peaks, PEAK_BINS);
    dsp_spectrogram_free(&app->spec);
    app->spec_s = -1.0;
    app->spec_e = -1.0;
    app->view_start = 0.0;
    app->view_end = app->audio.duration;
    app->has_sel = 0;
    app->has_analysis = 0;
    app->has_phrase_eval = 0;
    snprintf(app->proj.file_name, sizeof(app->proj.file_name), "%s", app->audio.file_name);
    app->proj.duration = app->audio.duration;
    app->proj.sample_rate = app->audio.sample_rate;
    snprintf(app->status_msg, sizeof(app->status_msg),
             "Audio: %.120s (%.2fs, %d Hz)", app->audio.file_name,
             app->audio.duration, app->audio.sample_rate);
}

/* Auto-align transcription words using built-in C11 acoustic CTC Viterbi forced alignment
 * (ctc_align_words_acoustic -> ctc_forced_align), with VAD multi-island fallback for very short clips. */
static int auto_align_words_energy(AppState *app) {
    if (!app->has_audio || app->proj.word_count <= 0) return 0;

    int n_ctc = ctc_align_words_acoustic(app->audio.samples, app->audio.num_frames,
                                         app->audio.sample_rate,
                                         app->proj.words, app->proj.word_count);
    if (n_ctc > 0) return n_ctc;

    double is_s[64], is_e[64];
    int n_is = dsp_find_speech_islands(app->audio.samples, app->audio.num_frames,
                                       app->audio.sample_rate, is_s, is_e, 64);
    if (n_is <= 0) return 0;

    int nw = app->proj.word_count;
    if (n_is >= nw) {
        for (int i = 0; i < nw; i++) {
            app->proj.words[i].has_time = 1;
            app->proj.words[i].start_time = is_s[i];
            app->proj.words[i].end_time = is_e[i];
        }
    } else {
        /* Distribute words proportionally to island durations */
        double total_dur = 0.0;
        for (int k = 0; k < n_is; k++) total_dur += (is_e[k] - is_s[k]);
        int w_idx = 0;
        for (int k = 0; k < n_is && w_idx < nw; k++) {
            double idur = is_e[k] - is_s[k];
            int share = (k == n_is - 1) ? (nw - w_idx) : (int)round((idur / total_dur) * (double)nw);
            if (share < 1) share = 1;
            if (w_idx + share > nw) share = nw - w_idx;
            double step = idur / (double)share;
            for (int j = 0; j < share; j++) {
                app->proj.words[w_idx].has_time = 1;
                app->proj.words[w_idx].start_time = is_s[k] + (double)j * step;
                app->proj.words[w_idx].end_time   = is_s[k] + (double)(j + 1) * step;
                w_idx++;
            }
        }
    }
    return nw;
}

static int auto_select_active(AppState *app) {
    if (!app->has_audio) return 0;
    double s = 0.0, e = 0.0;
    if (dsp_find_active_segment(app->audio.samples, app->audio.num_frames,
                                app->audio.sample_rate, &s, &e)) {
        app->has_sel = 1;
        app->sel_start = s;
        app->sel_end = e;
        app->has_analysis = 0;
        refresh_analysis(app);
        return 1;
    }
    return 0;
}

static void push_history(AppState *app, const JudgeResult *jr) {
    if (app->hist_lang != app->target_lang || app->hist_target != app->target_idx) {
        app->hist_count = 0;
        app->hist_lang = app->target_lang;
        app->hist_target = app->target_idx;
    }
    if (app->hist_count == 5) {
        for (int i = 0; i < 4; i++) {
            app->hist_score[i] = app->hist_score[i + 1];
            app->hist_dm[i] = app->hist_dm[i + 1];
            app->hist_pass[i] = app->hist_pass[i + 1];
        }
        app->hist_count = 4;
    }
    app->hist_score[app->hist_count] = jr->score_0_100;
    app->hist_dm[app->hist_count] = jr->mahalanobis_dist;
    app->hist_pass[app->hist_count] = jr->pass;
    app->hist_count++;
}

static int apply_wizard_capture(AppState *app, int step) {
    if (!app->has_analysis) {
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "No hay segmento activo. Graba o selecciona el sonido primero.");
        return 0;
    }
    const AcousticAnalysis *a = &app->last_analysis;
    if (step >= 0 && step < 5) {
        if (a->formants.count < 2) {
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "No se detectaron formantes claros. Intenta sostener la vocal 0.5s.");
            return 0;
        }
        phon_profile_set_l1_vowel_ex(&app->profile, step,
                                     a->formants.freq[0], a->formants.freq[1],
                                     a->formants.freq[2], a->formants.freq[3]);
        if (a->pitch.voiced && a->pitch.f0_hz > 380.0) {
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "Vocal capturada, pero F0=%.0f Hz es muy agudo (>380 Hz; evita falsete).",
                     a->pitch.f0_hz);
        } else {
            static const char *VNAMES[5] = { "/i/", "/e/", "/a/", "/o/", "/u/" };
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "Calibrada %s (rep %d): F1=%.0f F2=%.0f F3=%.0f Hz | VTL=%.1f cm",
                     VNAMES[step], app->profile.l1_vowel_reps[step],
                     app->profile.l1_f1[step], app->profile.l1_f2[step],
                     app->profile.l1_f3[step], app->profile.vtl_cm);
        }
        return 1;
    } else if (step == 5) {
        if (a->moments.cog < 2000.0) {
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "CoG muy bajo (%.0f Hz) para /s/. Sostene una 'sssss' clara.", a->moments.cog);
            return 0;
        }
        app->profile.s_cog_hz = a->moments.cog;
        app->profile.s_calibrated = 1;
        phon_profile_recompute(&app->profile);
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "Calibrada /s/: CoG=%.0f Hz (beta=%.2f)",
                 app->profile.s_cog_hz, app->profile.beta_sibilant);
        return 1;
    } else if (step == 6) {
        if (!a->pitch.voiced) {
            snprintf(app->status_msg, sizeof(app->status_msg), "No se detecto F0 sonoro para tono grave.");
            return 0;
        }
        app->profile.f0_min_hz = a->pitch.f0_hz;
        app->profile.f0_min_cal = 1;
        snprintf(app->status_msg, sizeof(app->status_msg), "F0 grave calibrado: %.1f Hz", app->profile.f0_min_hz);
        return 1;
    } else if (step == 7) {
        if (!a->pitch.voiced) {
            snprintf(app->status_msg, sizeof(app->status_msg), "No se detecto F0 sonoro para tono agudo.");
            return 0;
        }
        app->profile.f0_max_hz = a->pitch.f0_hz;
        app->profile.f0_max_cal = 1;
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "F0 agudo calibrado: %.1f Hz (rango %.1f st)",
                 app->profile.f0_max_hz,
                 phon_hz_to_semitones(app->profile.f0_max_hz, app->profile.f0_min_hz));
        return 1;
    }
    return 0;
}

static void reset_live_tracker(AppState *app) {
    app->live_tick = 0;
    app->live_has_formant = 0;
    app->live_f1_ema = 0.0;
    app->live_f2_ema = 0.0;
    app->live_f3_ema = 0.0;
    app->live_trail_count = 0;
    app->live_has_pitch = 0;
    app->live_f0_hz = 0.0;
    app->live_chao_val = 3.0;
    app->live_chao_count = 0;
}

static void update_live_tracker(AppState *app) {
    if (!app->recorder || !audio_recorder_is_recording(app->recorder)) return;
    float buf[4096];
    int sr = 0;
    size_t n = audio_recorder_peek_recent(app->recorder, buf, 4096, &sr);
    if (n < 512 || sr <= 0) return;

    size_t win = (size_t)round(0.070 * (double)sr);
    if (win < 512) win = 512;
    if (win > n) win = n;
    const float *seg = buf + (n - win);

    double sum_sq = 0.0;
    for (size_t i = 0; i < win; i++) sum_sq += (double)seg[i] * (double)seg[i];
    double rms = sqrt(sum_sq / (double)win);

    if (rms < 0.012) {
        app->live_has_pitch = 0;
        if (app->live_chao_count > 0) {
            if (app->live_chao_count == LIVE_TRAIL_MAX) {
                memmove(&app->live_chao_trail[0], &app->live_chao_trail[1], (LIVE_TRAIL_MAX - 1) * sizeof(double));
                memmove(&app->live_chao_valid[0], &app->live_chao_valid[1], (LIVE_TRAIL_MAX - 1) * sizeof(int));
                app->live_chao_count--;
            }
            app->live_chao_trail[app->live_chao_count] = 0.0;
            app->live_chao_valid[app->live_chao_count] = 0;
            app->live_chao_count++;
        }
        return;
    }

    PitchResult pr = dsp_extract_pitch_ac(seg, win, sr, 50.0, 550.0);
    if (pr.voiced && pr.f0_hz >= 50.0 && pr.f0_hz <= 550.0) {
        app->live_has_pitch = 1;
        app->live_f0_hz = pr.f0_hz;
        app->live_chao_val = phon_hz_to_chao_t(pr.f0_hz, app->profile.f0_min_hz, app->profile.f0_max_hz);
        if (app->live_chao_count == LIVE_TRAIL_MAX) {
            memmove(&app->live_chao_trail[0], &app->live_chao_trail[1], (LIVE_TRAIL_MAX - 1) * sizeof(double));
            memmove(&app->live_chao_valid[0], &app->live_chao_valid[1], (LIVE_TRAIL_MAX - 1) * sizeof(int));
            app->live_chao_count--;
        }
        app->live_chao_trail[app->live_chao_count] = app->live_chao_val;
        app->live_chao_valid[app->live_chao_count] = 1;
        app->live_chao_count++;

        double max_f = phon_profile_max_formant_hz(&app->profile);
        FormantResult fr = dsp_extract_formants_burg(seg, win, sr, max_f, 3);
        if (fr.count >= 2 && fr.freq[0] > 150.0 && fr.freq[0] < 1300.0 &&
            fr.freq[1] > fr.freq[0] + 100.0 && fr.freq[1] < 3600.0) {
            if (!app->live_has_formant) {
                app->live_f1_ema = fr.freq[0];
                app->live_f2_ema = fr.freq[1];
                app->live_f3_ema = (fr.count >= 3 && fr.freq[2] > fr.freq[1] + 100.0) ? fr.freq[2] : 0.0;
            } else {
                app->live_f1_ema = 0.45 * fr.freq[0] + 0.55 * app->live_f1_ema;
                app->live_f2_ema = 0.45 * fr.freq[1] + 0.55 * app->live_f2_ema;
                if (fr.count >= 3 && fr.freq[2] > fr.freq[1] + 100.0) {
                    app->live_f3_ema = (app->live_f3_ema > 0.0)
                                       ? (0.45 * fr.freq[2] + 0.55 * app->live_f3_ema)
                                       : fr.freq[2];
                }
            }
            app->live_has_formant = 1;
            if (app->live_trail_count == LIVE_VOWEL_TRAIL_MAX) {
                memmove(&app->live_trail_f1[0], &app->live_trail_f1[1], (LIVE_VOWEL_TRAIL_MAX - 1) * sizeof(double));
                memmove(&app->live_trail_f2[0], &app->live_trail_f2[1], (LIVE_VOWEL_TRAIL_MAX - 1) * sizeof(double));
                app->live_trail_count--;
            }
            app->live_trail_f1[app->live_trail_count] = app->live_f1_ema;
            app->live_trail_f2[app->live_trail_count] = app->live_f2_ema;
            app->live_trail_count++;
        }
    } else {
        app->live_has_pitch = 0;
        if (app->live_chao_count > 0) {
            if (app->live_chao_count == LIVE_TRAIL_MAX) {
                memmove(&app->live_chao_trail[0], &app->live_chao_trail[1], (LIVE_TRAIL_MAX - 1) * sizeof(double));
                memmove(&app->live_chao_valid[0], &app->live_chao_valid[1], (LIVE_TRAIL_MAX - 1) * sizeof(int));
                app->live_chao_count--;
            }
            app->live_chao_trail[app->live_chao_count] = 0.0;
            app->live_chao_valid[app->live_chao_count] = 0;
            app->live_chao_count++;
        }
    }
}

static void start_async_recording(AppState *app, int context, int wiz_step) {
    if (!app->recorder) return;
    audio_player_stop(app->player);
    app->playing_ref_synth = 0;
    reset_live_tracker(app);
    double max_s = app->rec_auto_2s ? 2.0 : 5.0;
    app->rec_context = context;
    app->rec_wiz_step = wiz_step;
    if (audio_recorder_start(app->recorder, 16000, max_s) == 0) {
        snprintf(app->status_msg, sizeof(app->status_msg),
                 app->rec_auto_2s ? "Grabando (auto 2.0s)..." : "Grabando... pulsa Detener al terminar (max 5s)");
    } else {
        snprintf(app->status_msg, sizeof(app->status_msg), "Error: no se pudo abrir el microfono");
    }
}

static void finish_async_recording(AppState *app) {
    if (!app->recorder) return;
    audio_player_stop(app->player);
    app->playing_ref_synth = 0;
    if (audio_recorder_stop_and_take(app->recorder, &app->audio) != 0) {
        snprintf(app->status_msg, sizeof(app->status_msg), "Grabacion muy corta o vacia.");
        return;
    }
    on_audio_loaded(app);
    if (app->rec_context == 1) {
        if (auto_select_active(app)) {
            const L2TargetNorm *t = phon_get_target((TargetLanguage)app->target_lang, app->target_idx);
            if (t) {
                JudgeResult jrec = phon_judge_production(&app->profile, t, &app->last_analysis);
                push_history(app, &jrec);
            }
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "Evaluado automaticamente (%.0f ms detectados)",
                     (app->sel_end - app->sel_start) * 1000.0);
        } else {
            snprintf(app->status_msg, sizeof(app->status_msg), "Grabacion lista, pero no se detecto voz clara.");
        }
    } else if (app->rec_context == 2) {
        if (auto_select_active(app)) {
            apply_wizard_capture(app, app->rec_wiz_step);
        } else {
            snprintf(app->status_msg, sizeof(app->status_msg), "No se detecto voz clara para calibrar.");
        }
    } else {
        auto_select_active(app);
        snprintf(app->status_msg, sizeof(app->status_msg),
                 "Grabacion completada (%.2fs, %d Hz)", app->audio.duration, app->audio.sample_rate);
    }
}

static void sanitize_filename(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || c < 32) {
            dst[j++] = '_';
        } else {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static void toggle_play(AppState *app) {
    if (!app->has_audio || !app->player) return;
    if (audio_player_is_playing(app->player) && !app->playing_ref_synth) {
        audio_player_pause(app->player);
    } else {
        double s = app->has_sel ? app->sel_start : (app->playing_ref_synth ? 0.0 : audio_player_get_pos(app->player));
        double e = app->has_sel ? app->sel_end : app->audio.duration;
        if (s >= app->audio.duration - 0.02) s = 0.0;
        app->playing_ref_synth = 0;
        audio_player_play(app->player, &app->audio, s, e);
    }
}

static void assign_selection(AppState *app) {
    if (!app->has_sel) return;
    if (app->list_tab == 0 && app->selected_word >= 0 && app->selected_word < app->proj.word_count) {
        AlignWord *w = &app->proj.words[app->selected_word];
        w->has_time = 1;
        w->start_time = app->sel_start;
        w->end_time = app->sel_end;
        if (app->selected_word + 1 < app->proj.word_count) app->selected_word++;
        snprintf(app->status_msg, sizeof(app->status_msg), "Tiempo asignado a palabra \"%s\"", w->text);
    } else if (app->list_tab == 1 && app->selected_sent >= 0 && app->selected_sent < app->proj.sentence_count) {
        AlignSentence *s = &app->proj.sentences[app->selected_sent];
        s->has_time = 1;
        s->start_time = app->sel_start;
        s->end_time = app->sel_end;
        if (app->selected_sent + 1 < app->proj.sentence_count) app->selected_sent++;
        snprintf(app->status_msg, sizeof(app->status_msg), "Tiempo asignado a oracion S%d", s->id);
    }
    app->has_sel = 0;
}

static void zoom_in(AppState *app) {
    double m = 0.5 * (app->view_start + app->view_end);
    double nd = (app->view_end - app->view_start) * (1.0 - ZOOM_FACTOR * 2.0);
    app->view_start = m - 0.5 * nd;
    app->view_end = m + 0.5 * nd;
    clamp_view(app);
}

static void zoom_out(AppState *app) {
    double m = 0.5 * (app->view_start + app->view_end);
    double nd = (app->view_end - app->view_start) * (1.0 + ZOOM_FACTOR * 2.0);
    app->view_start = m - 0.5 * nd;
    app->view_end = m + 0.5 * nd;
    clamp_view(app);
}

static void pan_view(AppState *app, double dir) {
    double shift = (app->view_end - app->view_start) * PAN_FACTOR * dir;
    app->view_start += shift;
    app->view_end += shift;
    clamp_view(app);
}

/* Draw waveform canvas using libnativegui nui_gfx_* */
static void draw_waveform(AppState *app, NuiUiRect r) {
    app->wave_rect = r;
    nui_gfx_set_clip_rect(app->win, r.x, r.y, r.w, r.h);
    nui_gfx_fill_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 0xFF12121Cu);
    nui_gfx_draw_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 1, COL_BORDER_LT);

    if (!app->has_audio) {
        nui_ui_draw_text(app->ui, r, "Abri un archivo de audio (WAV/FLAC/OGG) o graba con [Rec 3s]",
                         app->font_reg, COL_TEXT_DIM, NUI_UI_ALIGN_CENTER);
        nui_gfx_reset_clip_rect(app->win);
        return;
    }

    double dur = get_dur(app);
    double vd = app->view_end - app->view_start;
    if (vd <= 1e-6) vd = 1e-6;

    /* Adaptive grid */
    double step = 0.01;
    if (vd > 60.0) step = 10.0;
    else if (vd > 30.0) step = 5.0;
    else if (vd > 10.0) step = 1.0;
    else if (vd > 3.0) step = 0.5;
    else if (vd > 1.0) step = 0.2;
    else if (vd > 0.3) step = 0.05;

    for (double t = ceil(app->view_start / step) * step; t < app->view_end; t += step) {
        int x = r.x + (int)round(((t - app->view_start) / vd) * (double)r.w);
        nui_gfx_draw_line(app->win, x, r.y, x, r.y + r.h, COL_BORDER);
        char lbl[32];
        if (vd < 1.0) snprintf(lbl, sizeof(lbl), "%.0fms", t * 1000.0);
        else fmt_time(t, lbl, sizeof(lbl));
        nui_gfx_draw_text_utf8(app->win, app->font_small, x + 3, r.y + 3, lbl, COL_TEXT_MUTED);
    }

    /* Sentence bands (bottom 22 px) */
    for (int i = 0; i < app->proj.sentence_count; i++) {
        const AlignSentence *s = &app->proj.sentences[i];
        if (!s->has_time) continue;
        int x1 = r.x + (int)round(((s->start_time - app->view_start) / vd) * (double)r.w);
        int x2 = r.x + (int)round(((s->end_time - app->view_start) / vd) * (double)r.w);
        if (x2 < r.x || x1 > r.x + r.w) continue;
        nui_gfx_fill_rect_blend(app->win, x1, r.y + r.h - 22, x2 - x1, 22, SENT_FILLS[i % 4]);
        nui_gfx_draw_rect(app->win, x1, r.y + r.h - 22, x2 - x1, 22, SENT_BORDERS[i % 4]);
        if (x2 - x1 > 24) {
            char sl[16]; snprintf(sl, sizeof(sl), "S%d", i);
            nui_gfx_draw_text_utf8(app->win, app->font_small, x1 + 3, r.y + r.h - 18, sl, SENT_BORDERS[i % 4]);
        }
    }

    /* Word bands */
    for (int i = 0; i < app->proj.word_count; i++) {
        const AlignWord *w = &app->proj.words[i];
        if (!w->has_time) continue;
        int x1 = r.x + (int)round(((w->start_time - app->view_start) / vd) * (double)r.w);
        int x2 = r.x + (int)round(((w->end_time - app->view_start) / vd) * (double)r.w);
        if (x2 < r.x || x1 > r.x + r.w) continue;
        nui_gfx_fill_rect_blend(app->win, x1, r.y, x2 - x1, r.h - 24, WORD_FILLS[i % 6]);
        nui_gfx_draw_rect(app->win, x1, r.y, x2 - x1, r.h - 24, WORD_BORDERS[i % 6]);
        if (app->has_phrase_eval && app->phrase_eval) {
            for (int k = 0; k < app->phrase_eval->count; k++) {
                if (app->phrase_eval->items[k].word_idx == i && app->phrase_eval->items[k].evaluated) {
                    uint32_t sc = app->phrase_eval->items[k].combined_pass ? COL_GREEN : COL_RED;
                    nui_gfx_fill_rect(app->win, x1 + 1, r.y + 1, (x2 - x1 > 2) ? (x2 - x1 - 2) : 1, 4, sc);
                    break;
                }
            }
        }
        if (x2 - x1 > 20) {
            nui_gfx_draw_text_utf8(app->win, app->font_small, x1 + 3, r.y + r.h - 40, w->text, WORD_BORDERS[i % 6]);
        }
    }

    /* Peaks */
    int mid_y = r.y + (r.h - 22) / 2;
    for (int px = 0; px < r.w; px++) {
        double ts = app->view_start + ((double)px / (double)r.w) * vd;
        double te = app->view_start + ((double)(px + 1) / (double)r.w) * vd;
        int bs = (int)floor((ts / dur) * PEAK_BINS);
        int be = (int)ceil((te / dur) * PEAK_BINS);
        if (bs < 0) bs = 0;
        if (be > PEAK_BINS) be = PEAK_BINS;
        float mx = 0.0f;
        for (int b = bs; b < be; b++) {
            if (app->peaks[b] > mx) mx = app->peaks[b];
        }
        int half_h = (int)round((double)mx * (double)(r.h - 28) * 0.45);
        if (half_h < 1) half_h = 1;
        nui_gfx_fill_rect_blend(app->win, r.x + px, mid_y - half_h, 1, half_h * 2, 0xB8E8A832u);
    }

    /* Selection overlay */
    if (app->has_sel) {
        int x1 = r.x + (int)round(((app->sel_start - app->view_start) / vd) * (double)r.w);
        int x2 = r.x + (int)round(((app->sel_end - app->view_start) / vd) * (double)r.w);
        if (x2 < x1) { int tmp = x1; x1 = x2; x2 = tmp; }
        nui_gfx_fill_rect_blend(app->win, x1, r.y, x2 - x1, r.h, 0x304A9EFFu);
        nui_gfx_draw_rect(app->win, x1, r.y, x2 - x1, r.h, COL_BLUE);
    }

    /* Playback cursor */
    if (!app->playing_ref_synth) {
        double pos = audio_player_get_pos(app->player);
        if (pos >= app->view_start && pos <= app->view_end) {
            int cx = r.x + (int)round(((pos - app->view_start) / vd) * (double)r.w);
            nui_gfx_draw_line(app->win, cx, r.y, cx, r.y + r.h, 0xFFFFFFFFu);
        }
    }

    nui_gfx_reset_clip_rect(app->win);
}

static uint32_t spec_colormap(float v) {
    if (v <= 0.02f) return 0xFF0A0A12u;
    if (v > 1.0f) v = 1.0f;
    uint32_t r, g, b;
    if (v < 0.35f) {
        float t = v / 0.35f;
        r = (uint32_t)(10 + t * 85);
        g = (uint32_t)(10 + t * 18);
        b = (uint32_t)(18 + t * 120);
    } else if (v < 0.72f) {
        float t = (v - 0.35f) / 0.37f;
        r = (uint32_t)(95 + t * 145);
        g = (uint32_t)(28 + t * 112);
        b = (uint32_t)(138 - t * 90);
    } else {
        float t = (v - 0.72f) / 0.28f;
        r = (uint32_t)(240 + t * 15);
        g = (uint32_t)(140 + t * 110);
        b = (uint32_t)(48 + t * 185);
    }
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void draw_spectrogram(AppState *app, NuiUiRect r) {
    app->spec_rect = r;
    nui_gfx_set_clip_rect(app->win, r.x, r.y, r.w, r.h);
    nui_gfx_fill_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 0xFF0A0A12u);
    nui_gfx_draw_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 1, COL_BORDER_LT);

    if (!app->has_audio || r.w < 32 || r.h < 24) {
        nui_gfx_reset_clip_rect(app->win);
        return;
    }

    int target_cols = r.w / 2;
    if (target_cols > 320) target_cols = 320;
    if (target_cols < 16) target_cols = 16;
    double max_f = phon_profile_max_formant_hz(&app->profile);

    if (!app->spec.mag_db || app->spec.n_cols != target_cols ||
        fabs(app->spec_max_f - max_f) > 1.0 ||
        fabs(app->spec_s - app->view_start) > 1e-4 || fabs(app->spec_e - app->view_end) > 1e-4) {
        if (dsp_compute_spectrogram(app->audio.samples, app->audio.num_frames, app->audio.sample_rate,
                                    app->view_start, app->view_end, max_f, target_cols, &app->spec) == 0) {
            app->spec_s = app->view_start;
            app->spec_e = app->view_end;
            app->spec_max_f = max_f;
        }
    }

    if (app->spec.mag_db && app->spec.n_cols > 0 && app->spec.n_bins > 0) {
        int nc = app->spec.n_cols;
        int nb = app->spec.n_bins;
        int rows = r.h < nb ? r.h : nb;
        for (int c = 0; c < nc; c++) {
            int x1 = r.x + (c * r.w) / nc;
            int x2 = r.x + ((c + 1) * r.w) / nc;
            int cw = x2 - x1;
            if (cw < 1) cw = 1;
            for (int ry = 0; ry < rows; ry++) {
                int b = (ry * nb) / rows;
                float val = app->spec.mag_db[(size_t)c * (size_t)nb + (size_t)b];
                if (val <= 0.04f) continue;
                int y1 = r.y + r.h - ((ry + 1) * r.h) / rows;
                int y2 = r.y + r.h - (ry * r.h) / rows;
                int ch = y2 - y1;
                if (ch < 1) ch = 1;
                nui_gfx_fill_rect(app->win, x1, y1, cw, ch, spec_colormap(val));
            }
        }
    }

    /* Frequency grid (1..5 kHz) */
    for (double f = 1000.0; f < max_f; f += 1000.0) {
        int gy = r.y + r.h - (int)round((f / max_f) * (double)r.h);
        nui_gfx_draw_line(app->win, r.x, gy, r.x + r.w, gy, 0x40FFFFFFu);
        char flbl[16];
        snprintf(flbl, sizeof(flbl), "%.0fk", f / 1000.0);
        nui_gfx_draw_text_utf8(app->win, app->font_small, r.x + 3, gy - 11, flbl, COL_TEXT_DIM);
    }

    double vd = app->view_end - app->view_start;
    if (vd <= 1e-6) vd = 1e-6;

    /* Overlay measured F1, F2, F3 markers on active analyzed segment */
    if (app->has_analysis && app->last_analysis.formants.count >= 2) {
        double mid_t = 0.5 * (app->last_anal_s + app->last_anal_e);
        if (mid_t >= app->view_start && mid_t <= app->view_end) {
            int fx = r.x + (int)round(((mid_t - app->view_start) / vd) * (double)r.w);
            int nf = app->last_analysis.formants.count < 3 ? app->last_analysis.formants.count : 3;
            for (int k = 0; k < nf; k++) {
                double fk = app->last_analysis.formants.freq[k];
                if (fk <= 0.0 || fk > max_f) continue;
                int fy = r.y + r.h - (int)round((fk / max_f) * (double)r.h);
                nui_gfx_fill_circle(app->win, fx, fy, 4, COL_GREEN);
            }
        }
    }

    /* Synced selection & playback cursor */
    if (app->has_sel) {
        int x1 = r.x + (int)round(((app->sel_start - app->view_start) / vd) * (double)r.w);
        int x2 = r.x + (int)round(((app->sel_end - app->view_start) / vd) * (double)r.w);
        if (x2 < x1) { int tmp = x1; x1 = x2; x2 = tmp; }
        nui_gfx_fill_rect_blend(app->win, x1, r.y, x2 - x1, r.h, 0x264A9EFFu);
        nui_gfx_draw_rect(app->win, x1, r.y, x2 - x1, r.h, COL_BLUE);
    }
    if (!app->playing_ref_synth) {
        double pos = audio_player_get_pos(app->player);
        if (pos >= app->view_start && pos <= app->view_end) {
            int cx = r.x + (int)round(((pos - app->view_start) / vd) * (double)r.w);
            nui_gfx_draw_line(app->win, cx, r.y, cx, r.y + r.h, 0xFFFFFFFFu);
        }
    }

    nui_gfx_reset_clip_rect(app->win);
}

static void draw_minimap(AppState *app, NuiUiRect r) {
    app->minimap_rect = r;
    nui_gfx_set_clip_rect(app->win, r.x, r.y, r.w, r.h);
    nui_gfx_fill_rect(app->win, r.x, r.y, r.w, r.h, 0xFF0A0A12u);
    nui_gfx_draw_rect(app->win, r.x, r.y, r.w, r.h, COL_BORDER);

    if (app->has_audio) {
        double dur = get_dur(app);
        for (int px = 0; px < r.w; px++) {
            int bin = (int)((double)px / (double)r.w * PEAK_BINS);
            if (bin >= PEAK_BINS) bin = PEAK_BINS - 1;
            int hh = (int)round((double)app->peaks[bin] * (double)(r.h - 4) * 0.45);
            if (hh < 1) hh = 1;
            nui_gfx_fill_rect_blend(app->win, r.x + px, r.y + r.h / 2 - hh, 1, hh * 2, 0x60E8A832u);
        }
        int vx1 = r.x + (int)round((app->view_start / dur) * (double)r.w);
        int vx2 = r.x + (int)round((app->view_end / dur) * (double)r.w);
        if (vx2 - vx1 < 4) vx2 = vx1 + 4;
        nui_gfx_fill_rect_blend(app->win, vx1, r.y, vx2 - vx1, r.h, 0x26E8A832u);
        nui_gfx_draw_line(app->win, vx1, r.y, vx1, r.y + r.h, COL_ACCENT);
        nui_gfx_draw_line(app->win, vx2, r.y, vx2, r.y + r.h, COL_ACCENT);
    }
    nui_gfx_reset_clip_rect(app->win);
}

/* Draw F1-F2 Vowel Triangle Plot (classic inverted phonetic axes: F2 right->left, F1 top->bottom)
 * Includes speaker-adapted axis scaling, Bark tolerance ellipse (dm=1.35), live recording trail,
 * articulatory guidance arrow, and optional F3 lip-rounding gauge bar. */
static void draw_vowel_plot(AppState *app, NuiUiRect r, const L2TargetNorm *target, const JudgeResult *jr) {
    nui_gfx_set_clip_rect(app->win, r.x, r.y, r.w, r.h);
    nui_gfx_fill_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 0xFF0A0A12u);
    nui_gfx_draw_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 1, COL_BORDER_LT);

    int show_f3_bar = (target && (target->pclass == PHONEME_VOWEL || target->pclass == PHONEME_DIPHTHONG) &&
                       (target->is_front_rounded || target->f3_weight >= 0.70));
    int f3_h = show_f3_bar ? 26 : 0;

    int pad_l = 38, pad_r = 14, pad_t = 20, pad_b = 22 + f3_h;
    int px = r.x + pad_l, py = r.y + pad_t;
    int pw = r.w - pad_l - pad_r, ph = r.h - pad_t - pad_b;
    if (pw < 60 || ph < 50) { nui_gfx_reset_clip_rect(app->win); return; }

    /* Speaker-adapted phonetic ranges (handles male, female & child VTL cleanly) */
    double alpha = app->profile.alpha_nearey;
    if (alpha < 0.80) alpha = 0.80;
    if (alpha > 1.45) alpha = 1.45;
    double f2_max = ceil((2700.0 * alpha) / 200.0) * 200.0;
    double f2_min = 500.0;
    double f1_min = 180.0;
    double f1_max = ceil((920.0 * alpha) / 100.0) * 100.0;

    /* Subtle Hz gridlines & ticks */
    nui_gfx_draw_rect(app->win, px, py, pw, ph, COL_BORDER);
    for (int f2g = 1000; f2g < (int)f2_max; f2g += 500) {
        double nx = (f2_max - (double)f2g) / (f2_max - f2_min);
        int gx = px + (int)round(nx * (double)pw);
        nui_gfx_draw_line(app->win, gx, py, gx, py + ph, 0xFF171724u);
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "%d", f2g);
        nui_gfx_draw_text_utf8(app->win, app->font_small, gx - 12, py + ph + 3, lbl, COL_TEXT_DIM);
    }
    for (int f1g = 200; f1g < (int)f1_max; f1g += 200) {
        double ny = ((double)f1g - f1_min) / (f1_max - f1_min);
        int gy = py + (int)round(ny * (double)ph);
        nui_gfx_draw_line(app->win, px, gy, px + pw, gy, 0xFF171724u);
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "%d", f1g);
        nui_gfx_draw_text_utf8(app->win, app->font_small, r.x + 5, gy - 6, lbl, COL_TEXT_DIM);
    }

    int is_rec = audio_recorder_is_recording(app->recorder);
    if (is_rec && app->live_has_formant) {
        char hdr[96];
        snprintf(hdr, sizeof(hdr), "VIVO  F1=%.0f  F2=%.0f  F3=%.0f Hz",
                 app->live_f1_ema, app->live_f2_ema, app->live_f3_ema);
        nui_gfx_draw_text_utf8(app->win, app->font_small, px + 4, r.y + 3, hdr, COL_BLUE);
    } else {
        char hdr[96];
        snprintf(hdr, sizeof(hdr), "Triangulo F1xF2 (calibrado alpha=%.2f)  |  Ambar: objetivo  |  Azul: tu voz",
                 app->profile.alpha_nearey);
        nui_gfx_draw_text_utf8(app->win, app->font_small, px + 4, r.y + 3, hdr, COL_TEXT_DIM);
    }

    /* Plot L1 anchor vowels polygon (/i/ -> /e/ -> /a/ -> /o/ -> /u/) */
    static const char *VLAB[5] = {"/i/", "/e/", "/a/", "/o/", "/u/"};
    float poly_xy[10];
    int vx[5], vy[5];
    for (int i = 0; i < 5; i++) {
        double nx = (f2_max - app->profile.l1_f2[i]) / (f2_max - f2_min);
        double ny = (app->profile.l1_f1[i] - f1_min) / (f1_max - f1_min);
        vx[i] = px + (int)round(nx * (double)pw);
        vy[i] = py + (int)round(ny * (double)ph);
        poly_xy[2 * i]     = (float)vx[i];
        poly_xy[2 * i + 1] = (float)vy[i];
    }
    int n_cal_v = phon_profile_calibrated_vowel_count(&app->profile);
    nui_gfx_fill_polygon(app->win, poly_xy, 5, n_cal_v >= 3 ? 0x1634D399u : 0x106B6B80u);
    for (int i = 0; i < 5; i++) {
        int j = (i + 1) % 5;
        nui_gfx_draw_line_aa(app->win, (float)vx[i], (float)vy[i], (float)vx[j], (float)vy[j], 1.5f,
                             n_cal_v >= 3 ? 0x8034D399u : 0x806B6B80u);
    }
    for (int i = 0; i < 5; i++) {
        uint32_t c = app->profile.l1_vowel_set[i] ? COL_GREEN : COL_TEXT_DIM;
        nui_gfx_fill_circle(app->win, vx[i], vy[i], 4, c);
        nui_gfx_draw_text_utf8(app->win, app->font_small, vx[i] + 6, vy[i] - 6, VLAB[i], c);
    }

    /* Always plot predicted L2 target + Bark tolerance ellipse (dm <= 1.35) for vowel/diphthong */
    double pred_f1 = 0.0, pred_f2 = 0.0, pred_f3 = 0.0;
    double pred_f1_end = 0.0, pred_f2_end = 0.0;
    int tx = 0, ty = 0, has_target_pt = 0;
    double sd1_b = 0.45, sd2_b = 0.55;
    if (target && (target->pclass == PHONEME_VOWEL || target->pclass == PHONEME_DIPHTHONG)) {
        pred_f1 = (jr && jr->pred_f1_hz > 0.0) ? jr->pred_f1_hz : (target->ref_f1 * app->profile.alpha_nearey);
        pred_f2 = (jr && jr->pred_f2_hz > 0.0) ? jr->pred_f2_hz : (target->ref_f2 * app->profile.alpha_nearey);
        pred_f3 = (jr && jr->pred_f3_hz > 0.0) ? jr->pred_f3_hz : (target->ref_f3 * app->profile.alpha_nearey);
        if (target->pclass == PHONEME_DIPHTHONG && target->ref_f1_end > 0.0) {
            pred_f1_end = (jr && jr->pred_f1_end_hz > 0.0) ? jr->pred_f1_end_hz : (target->ref_f1_end * app->profile.alpha_nearey);
            pred_f2_end = (jr && jr->pred_f2_end_hz > 0.0) ? jr->pred_f2_end_hz : (target->ref_f2_end * app->profile.alpha_nearey);
        }
        if (pred_f1 > 0.0 && pred_f2 > 0.0) {
            has_target_pt = 1;
            double z1_t = phon_hz_to_bark(pred_f1);
            double z2_t = phon_hz_to_bark(pred_f2);
            double rep1 = phon_hz_to_bark(pred_f1 + phon_repetition_sd_hz(pred_f1)) - z1_t;
            double rep2 = phon_hz_to_bark(pred_f2 + phon_repetition_sd_hz(pred_f2)) - z2_t;
            sd1_b = fmax(target->sd_f1_bark > 0.0 ? target->sd_f1_bark : 0.45, rep1);
            sd2_b = fmax(target->sd_f2_bark > 0.0 ? target->sd_f2_bark : 0.55, rep2);

            /* 32-segment tolerance ellipse (dm = 1.35 in Bark space) */
            float ell_xy[33 * 2];
            for (int k = 0; k <= 32; k++) {
                double th = (2.0 * 3.14159265358979323846 * (double)k) / 32.0;
                double ez1 = z1_t + 1.35 * sd1_b * sin(th);
                double ez2 = z2_t + 1.35 * sd2_b * cos(th);
                double ef1 = phon_bark_to_hz(ez1);
                double ef2 = phon_bark_to_hz(ez2);
                double enx = (f2_max - ef2) / (f2_max - f2_min);
                double eny = (ef1 - f1_min) / (f1_max - f1_min);
                ell_xy[2 * k]     = (float)(px + enx * (double)pw);
                ell_xy[2 * k + 1] = (float)(py + eny * (double)ph);
            }
            nui_gfx_fill_polygon(app->win, ell_xy, 32, 0x24E8A832u);
            nui_gfx_draw_polyline_aa(app->win, ell_xy, 33, 1.5f, 0xA8E8A832u, NULL, 0, 0.0f);

            double nx = (f2_max - pred_f2) / (f2_max - f2_min);
            double ny = (pred_f1 - f1_min) / (f1_max - f1_min);
            tx = px + (int)round(nx * (double)pw);
            ty = py + (int)round(ny * (double)ph);
            nui_gfx_fill_circle(app->win, tx, ty, 5, COL_ACCENT);
            nui_gfx_draw_text_utf8(app->win, app->font_small, tx + 8, ty - 7, target->ipa, COL_ACCENT);

            if (target->pclass == PHONEME_DIPHTHONG && pred_f1_end > 0.0) {
                double enx = (f2_max - pred_f2_end) / (f2_max - f2_min);
                double eny = (pred_f1_end - f1_min) / (f1_max - f1_min);
                int etx = px + (int)round(enx * (double)pw);
                int ety = py + (int)round(eny * (double)ph);
                nui_gfx_draw_line_aa(app->win, (float)tx, (float)ty, (float)etx, (float)ety, 2.0f, COL_ACCENT);
                nui_gfx_fill_circle(app->win, etx, ety, 4, COL_ACCENT);
            }
        }
    }

    /* Live fading formant trail while recording */
    if (is_rec && app->live_has_formant && app->live_trail_count > 0) {
        int prev_x = -1, prev_y = -1;
        for (int i = 0; i < app->live_trail_count; i++) {
            double nx = (f2_max - app->live_trail_f2[i]) / (f2_max - f2_min);
            double ny = (app->live_trail_f1[i] - f1_min) / (f1_max - f1_min);
            int lx = px + (int)round(nx * (double)pw);
            int ly = py + (int)round(ny * (double)ph);
            uint32_t alpha_b = (uint32_t)(40 + (190 * (i + 1)) / app->live_trail_count);
            uint32_t seg_col = (alpha_b << 24) | (COL_BLUE & 0x00FFFFFFu);
            if (prev_x >= 0) {
                nui_gfx_draw_line_aa(app->win, (float)prev_x, (float)prev_y, (float)lx, (float)ly, 2.0f, seg_col);
            }
            prev_x = lx;
            prev_y = ly;
        }
        int in_zone = 0;
        if (has_target_pt) {
            double dz1 = (phon_hz_to_bark(app->live_f1_ema) - phon_hz_to_bark(pred_f1)) / sd1_b;
            double dz2 = (phon_hz_to_bark(app->live_f2_ema) - phon_hz_to_bark(pred_f2)) / sd2_b;
            in_zone = (sqrt(dz1 * dz1 + dz2 * dz2) <= 1.35);
        }
        uint32_t live_col = in_zone ? COL_GREEN : COL_BLUE;
        nui_gfx_fill_circle(app->win, prev_x, prev_y, 10, (0x38u << 24) | (live_col & 0x00FFFFFFu));
        nui_gfx_fill_circle(app->win, prev_x, prev_y, 5, live_col);
        nui_gfx_draw_text_utf8(app->win, app->font_small, prev_x + 8, prev_y - 7, "VIVO", live_col);
    } else if (app->has_analysis && target && target->pclass == PHONEME_DIPHTHONG &&
               app->last_analysis.formants_onset.count >= 2 && app->last_analysis.formants_offset.count >= 2) {
        /* Post-recording diphthong trajectory */
        double nx1 = (f2_max - app->last_analysis.formants_onset.freq[1]) / (f2_max - f2_min);
        double ny1 = (app->last_analysis.formants_onset.freq[0] - f1_min) / (f1_max - f1_min);
        double nx2 = (f2_max - app->last_analysis.formants_offset.freq[1]) / (f2_max - f2_min);
        double ny2 = (app->last_analysis.formants_offset.freq[0] - f1_min) / (f1_max - f1_min);
        int ox1 = px + (int)round(nx1 * (double)pw), oy1 = py + (int)round(ny1 * (double)ph);
        int ox2 = px + (int)round(nx2 * (double)pw), oy2 = py + (int)round(ny2 * (double)ph);
        uint32_t vc = (jr && jr->pass) ? COL_GREEN : COL_BLUE;
        nui_gfx_draw_line_aa(app->win, (float)ox1, (float)oy1, (float)ox2, (float)oy2, 2.2f, vc);
        nui_gfx_fill_circle(app->win, ox1, oy1, 4, vc);
        nui_gfx_fill_circle(app->win, ox2, oy2, 6, vc);
        nui_gfx_draw_text_utf8(app->win, app->font_small, ox2 + 8, oy2 - 7, "TU VOZ", vc);
    } else if (app->has_analysis && app->last_analysis.formants.count >= 2) {
        /* Post-recording vowel dot + directional articulatory arrow if adjusting */
        double of1 = app->last_analysis.formants.freq[0];
        double of2 = app->last_analysis.formants.freq[1];
        double nx = (f2_max - of2) / (f2_max - f2_min);
        double ny = (of1 - f1_min) / (f1_max - f1_min);
        int ox = px + (int)round(nx * (double)pw);
        int oy = py + (int)round(ny * (double)ph);
        uint32_t vc = (jr && jr->pass) ? COL_GREEN : COL_BLUE;

        if (has_target_pt && jr && !jr->pass) {
            float dash[2] = { 5.0f, 4.0f };
            float arrow_xy[4] = { (float)ox, (float)oy, (float)tx, (float)ty };
            nui_gfx_draw_polyline_aa(app->win, arrow_xy, 2, 1.5f, 0xB0F87171u, dash, 2, 0.0f);
            double dx = (double)(tx - ox), dy = (double)(ty - oy);
            double len = hypot(dx, dy);
            if (len > 14.0) {
                double ux = dx / len, uy = dy / len;
                float ax1 = (float)(tx - ux * 8.0 - uy * 4.5);
                float ay1 = (float)(ty - uy * 8.0 + ux * 4.5);
                float ax2 = (float)(tx - ux * 8.0 + uy * 4.5);
                float ay2 = (float)(ty - uy * 8.0 - ux * 4.5);
                nui_gfx_draw_line_aa(app->win, (float)tx, (float)ty, ax1, ay1, 1.5f, COL_RED);
                nui_gfx_draw_line_aa(app->win, (float)tx, (float)ty, ax2, ay2, 1.5f, COL_RED);
            }
        }
        /* VISC 20% -> 50% -> 80% trajectory overlay when significant spectral movement occurs */
        if (app->last_analysis.formants_20.count >= 2 && app->last_analysis.formants_80.count >= 2 &&
            jr && jr->visc_glide_bark > 0.25) {
            double x20 = px + ((f2_max - app->last_analysis.formants_20.freq[1]) / (f2_max - f2_min)) * (double)pw;
            double y20 = py + ((app->last_analysis.formants_20.freq[0] - f1_min) / (f1_max - f1_min)) * (double)ph;
            double x80 = px + ((f2_max - app->last_analysis.formants_80.freq[1]) / (f2_max - f2_min)) * (double)pw;
            double y80 = py + ((app->last_analysis.formants_80.freq[0] - f1_min) / (f1_max - f1_min)) * (double)ph;
            uint32_t visc_c = jr->visc_excess_diphthong ? COL_ORANGE : 0xA04A9EFFu;
            nui_gfx_draw_line_aa(app->win, (float)x20, (float)y20, (float)ox, (float)oy, 1.8f, visc_c);
            nui_gfx_draw_line_aa(app->win, (float)ox, (float)oy, (float)x80, (float)y80, 1.8f, visc_c);
            nui_gfx_fill_circle(app->win, (int)round(x20), (int)round(y20), 3, visc_c);
            nui_gfx_fill_circle(app->win, (int)round(x80), (int)round(y80), 3, visc_c);
        }
        nui_gfx_fill_circle(app->win, ox, oy, 6, vc);
        nui_gfx_draw_text_utf8(app->win, app->font_small, ox + 8, oy - 7, "TU VOZ", vc);
    }

    /* Optional F3 lip-rounding / rhoticity gauge bar at bottom */
    if (show_f3_bar && pred_f3 > 0.0) {
        int by = r.y + r.h - f3_h + 3;
        int bx = px, bw = pw;
        double f3_lo = 1500.0, f3_hi = 3500.0;
        double obs_f3 = (is_rec && app->live_has_formant && app->live_f3_ema > 0.0)
                        ? app->live_f3_ema
                        : ((app->has_analysis && app->last_analysis.formants.count >= 3)
                           ? app->last_analysis.formants.freq[2] : 0.0);

        char f3_lbl[96];
        if (obs_f3 > 0.0) {
            snprintf(f3_lbl, sizeof(f3_lbl), "F3 (redondeo/rotico): Obj %.0f Hz | Tu voz %.0f Hz", pred_f3, obs_f3);
        } else {
            snprintf(f3_lbl, sizeof(f3_lbl), "F3 (redondeo/rotico): Obj %.0f Hz", pred_f3);
        }
        nui_gfx_draw_text_utf8(app->win, app->font_small, bx, by, f3_lbl, COL_TEXT_DIM);

        int bar_y = by + 14;
        nui_gfx_fill_round_rect(app->win, bx, bar_y, bw, 6, 3, 0xFF1A1A28u);
        double rt = (pred_f3 - f3_lo) / (f3_hi - f3_lo);
        if (rt < 0.0) rt = 0.0;
        if (rt > 1.0) rt = 1.0;
        int t_px = bx + (int)round(rt * (double)bw);
        int z_w = (int)round((260.0 / (f3_hi - f3_lo)) * (double)bw);
        nui_gfx_fill_rect_blend(app->win, t_px - z_w, bar_y - 1, z_w * 2, 8, 0x50E8A832u);
        nui_gfx_draw_line(app->win, t_px, bar_y - 2, t_px, bar_y + 7, COL_ACCENT);

        if (obs_f3 > 0.0) {
            double ro = (obs_f3 - f3_lo) / (f3_hi - f3_lo);
            if (ro < 0.0) ro = 0.0;
            if (ro > 1.0) ro = 1.0;
            int o_px = bx + (int)round(ro * (double)bw);
            uint32_t oc = (fabs(obs_f3 - pred_f3) <= 260.0) ? COL_GREEN : COL_BLUE;
            nui_gfx_fill_circle(app->win, o_px, bar_y + 3, 4, oc);
        }
    }

    nui_gfx_reset_clip_rect(app->win);
}

/* Draw Chao (1930) [1..5] Tone Contour Plot:
 * Includes calibrated Hz right axis, +/-0.65 Chao tolerance corridor, live scrolling pitch trail,
 * and post-recording color-coded contour. */
static void draw_tone_plot(AppState *app, NuiUiRect r, const L2TargetNorm *target, const JudgeResult *jr) {
    nui_gfx_set_clip_rect(app->win, r.x, r.y, r.w, r.h);
    nui_gfx_fill_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 0xFF0A0A12u);
    nui_gfx_draw_round_rect(app->win, r.x, r.y, r.w, r.h, 6, 1, COL_BORDER_LT);

    int pad_l = 30, pad_r = 46;
    int px = r.x + pad_l, py = r.y + 20, pw = r.w - pad_l - pad_r, ph = r.h - 32;
    if (pw < 60 || ph < 60) { nui_gfx_reset_clip_rect(app->win); return; }

    nui_gfx_draw_rect(app->win, px, py, pw, ph, COL_BORDER);

    int is_rec = audio_recorder_is_recording(app->recorder);
    if (is_rec) {
        char hdr[96];
        if (app->live_has_pitch) {
            snprintf(hdr, sizeof(hdr), "VIVO  F0=%.1f Hz  (Chao %.1f)", app->live_f0_hz, app->live_chao_val);
            nui_gfx_draw_text_utf8(app->win, app->font_small, px + 4, r.y + 3, hdr, COL_BLUE);
        } else {
            nui_gfx_draw_text_utf8(app->win, app->font_small, px + 4, r.y + 3,
                                   "VIVO  Esperando voz sonora...", COL_TEXT_DIM);
        }
    } else if (jr && jr->has_chao_contour) {
        double c0 = jr->chao_valid[0] ? jr->chao_obs[0] : 0.0;
        double cm = jr->chao_valid[PRON_CONTOUR_POINTS / 2] ? jr->chao_obs[PRON_CONTOUR_POINTS / 2] : 0.0;
        double c1 = jr->chao_valid[PRON_CONTOUR_POINTS - 1] ? jr->chao_obs[PRON_CONTOUR_POINTS - 1] : 0.0;
        char hdr[112];
        snprintf(hdr, sizeof(hdr), "Chao [1..5]  |  Ambar: Obj  |  Tu voz: [%.1f -> %.1f -> %.1f]", c0, cm, c1);
        nui_gfx_draw_text_utf8(app->win, app->font_small, px + 4, r.y + 3, hdr,
                               jr->pass ? COL_GREEN : COL_TEXT_DIM);
    } else {
        nui_gfx_draw_text_utf8(app->win, app->font_small, px + 4, r.y + 3,
                               "Contorno Tonal Chao [1..5]  |  Ambar: objetivo  |  Azul: tu voz", COL_TEXT_DIM);
    }

    /* Horizontal Chao grid lines 1..5 (left) + speaker calibrated Hz scale (right) */
    double f0_lo = app->profile.f0_min_hz > 40.0 ? app->profile.f0_min_hz : 90.0;
    double f0_hi = app->profile.f0_max_hz > f0_lo + 20.0 ? app->profile.f0_max_hz : 220.0;
    for (int lvl = 1; lvl <= 5; lvl++) {
        double ny = (5.0 - (double)lvl) / 4.0;
        int gy = py + (int)round(ny * (double)ph);
        nui_gfx_draw_line(app->win, px, gy, px + pw, gy, COL_BORDER);
        char lbl[8];
        snprintf(lbl, sizeof(lbl), "%d", lvl);
        nui_gfx_draw_text_utf8(app->win, app->font_small, r.x + 10, gy - 6, lbl, COL_TEXT_DIM);

        double hz = f0_lo * pow(f0_hi / f0_lo, (double)(lvl - 1) / 4.0);
        char hlbl[16];
        snprintf(hlbl, sizeof(hlbl), "%.0fHz", hz);
        nui_gfx_draw_text_utf8(app->win, app->font_small, px + pw + 4, gy - 6, hlbl, COL_TEXT_DIM);
    }

    /* Target contour + +/-0.65 Chao tolerance corridor band */
    if (target) {
        double tol = 0.65;
        double c_hi[3] = {
            fmin(5.0, target->chao_start + tol),
            fmin(5.0, target->chao_mid + tol),
            fmin(5.0, target->chao_end + tol)
        };
        double c_lo[3] = {
            fmax(1.0, target->chao_start - tol),
            fmax(1.0, target->chao_mid - tol),
            fmax(1.0, target->chao_end - tol)
        };
        float x0 = (float)px, x1 = (float)(px + pw / 2), x2 = (float)(px + pw);
        float band_xy[12] = {
            x0, (float)(py + ((5.0 - c_hi[0]) / 4.0) * (double)ph),
            x1, (float)(py + ((5.0 - c_hi[1]) / 4.0) * (double)ph),
            x2, (float)(py + ((5.0 - c_hi[2]) / 4.0) * (double)ph),
            x2, (float)(py + ((5.0 - c_lo[2]) / 4.0) * (double)ph),
            x1, (float)(py + ((5.0 - c_lo[1]) / 4.0) * (double)ph),
            x0, (float)(py + ((5.0 - c_lo[0]) / 4.0) * (double)ph)
        };
        nui_gfx_fill_polygon(app->win, band_xy, 6, 0x22E8A832u);

        int y0 = py + (int)round(((5.0 - target->chao_start) / 4.0) * (double)ph);
        int y1 = py + (int)round(((5.0 - target->chao_mid) / 4.0) * (double)ph);
        int y2 = py + (int)round(((5.0 - target->chao_end) / 4.0) * (double)ph);
        nui_gfx_draw_line_aa(app->win, x0, (float)y0, x1, (float)y1, 2.5f, COL_ACCENT);
        nui_gfx_draw_line_aa(app->win, x1, (float)y1, x2, (float)y2, 2.5f, COL_ACCENT);
        nui_gfx_fill_circle(app->win, (int)x0, y0, 4, COL_ACCENT);
        nui_gfx_fill_circle(app->win, (int)x1, y1, 4, COL_ACCENT);
        nui_gfx_fill_circle(app->win, (int)x2, y2, 4, COL_ACCENT);
    }

    /* Live scrolling Chao contour during recording */
    if (is_rec && app->live_chao_count > 0) {
        int prev_x = -1, prev_y = -1;
        int last_vx = -1, last_vy = -1;
        int denom = (app->live_chao_count > 1) ? (app->live_chao_count - 1) : 1;
        for (int i = 0; i < app->live_chao_count; i++) {
            if (!app->live_chao_valid[i]) { prev_x = -1; continue; }
            double tau = (double)i / (double)denom;
            int cx = px + (int)round(tau * (double)pw);
            int cy = py + (int)round(((5.0 - app->live_chao_trail[i]) / 4.0) * (double)ph);
            if (prev_x >= 0) {
                nui_gfx_draw_line_aa(app->win, (float)prev_x, (float)prev_y, (float)cx, (float)cy, 2.4f, COL_BLUE);
            }
            prev_x = cx; prev_y = cy;
            last_vx = cx; last_vy = cy;
        }
        if (last_vx >= 0) {
            nui_gfx_fill_circle(app->win, last_vx, last_vy, 9, 0x384A9EFFu);
            nui_gfx_fill_circle(app->win, last_vx, last_vy, 4, COL_BLUE);
        }
    } else if (jr && jr->has_chao_contour) {
        /* Post-recording observed Chao contour */
        uint32_t col = jr->pass ? COL_GREEN : COL_BLUE;
        int prev_x = -1, prev_y = -1;
        for (int i = 0; i < PRON_CONTOUR_POINTS; i++) {
            if (!jr->chao_valid[i]) { prev_x = -1; continue; }
            double tau = (double)i / (double)(PRON_CONTOUR_POINTS - 1);
            int cx = px + (int)round(tau * (double)pw);
            int cy = py + (int)round(((5.0 - jr->chao_obs[i]) / 4.0) * (double)ph);
            if (prev_x >= 0) {
                nui_gfx_draw_line_aa(app->win, (float)prev_x, (float)prev_y, (float)cx, (float)cy, 2.2f, col);
            }
            nui_gfx_fill_circle(app->win, cx, cy, 4, col);
            prev_x = cx;
            prev_y = cy;
        }
    }

    nui_gfx_reset_clip_rect(app->win);
}

static void handle_direct_events(AppState *app, const NuiEvent *ev) {
    /* Waveform, spectrogram & minimap pointer interactions */
    if (ev->type == NUI_EVT_TYPE_MOUSE_BUTTON_DOWN && ev->mouse_button.button == 1) {
        int mx = ev->mouse_button.x, my = ev->mouse_button.y;
        int in_signal = nui_ui_rect_contains(app->wave_rect, mx, my) ||
                        (app->show_spectrogram && nui_ui_rect_contains(app->spec_rect, mx, my));
        if (app->has_audio && in_signal) {
            app->dragging_wave = 1;
            app->drag_start_time = px_to_time(app, mx);
            app->has_sel = 1;
            app->sel_start = app->drag_start_time;
            app->sel_end = app->drag_start_time;
        } else if (app->has_audio && nui_ui_rect_contains(app->minimap_rect, mx, my)) {
            app->dragging_minimap = 1;
            double ratio = (double)(mx - app->minimap_rect.x) / (double)app->minimap_rect.w;
            if (ratio < 0.0) ratio = 0.0;
            if (ratio > 1.0) ratio = 1.0;
            double center = ratio * get_dur(app);
            double half = 0.5 * (app->view_end - app->view_start);
            app->view_start = center - half;
            app->view_end = center + half;
            clamp_view(app);
        }
    } else if (ev->type == NUI_EVT_TYPE_MOUSE_MOTION) {
        int mx = ev->mouse_motion.x;
        if (app->dragging_wave) {
            double t = px_to_time(app, mx);
            app->sel_start = fmin(app->drag_start_time, t);
            app->sel_end = fmax(app->drag_start_time, t);
        } else if (app->dragging_minimap && app->minimap_rect.w > 0) {
            double ratio = (double)(mx - app->minimap_rect.x) / (double)app->minimap_rect.w;
            if (ratio < 0.0) ratio = 0.0;
            if (ratio > 1.0) ratio = 1.0;
            double center = ratio * get_dur(app);
            double half = 0.5 * (app->view_end - app->view_start);
            app->view_start = center - half;
            app->view_end = center + half;
            clamp_view(app);
        }
    } else if (ev->type == NUI_EVT_TYPE_MOUSE_BUTTON_UP && ev->mouse_button.button == 1) {
        if (app->dragging_wave) {
            app->dragging_wave = 0;
            if (fabs(app->sel_end - app->sel_start) < 0.005) {
                app->has_sel = 0;
                if (!app->playing_ref_synth) audio_player_set_pos(app->player, app->sel_start);
            } else {
                app->has_analysis = 0;
            }
        }
        app->dragging_minimap = 0;
    } else if (ev->type == NUI_EVT_TYPE_MOUSE_WHEEL && app->has_audio) {
        int in_signal = nui_ui_rect_contains(app->wave_rect, ev->wheel.x, ev->wheel.y) ||
                        (app->show_spectrogram && nui_ui_rect_contains(app->spec_rect, ev->wheel.x, ev->wheel.y));
        if (in_signal) {
            if (ev->wheel.mod & NUI_EVT_MOD_SHIFT) {
                pan_view(app, ev->wheel.delta > 0 ? -1.0 : 1.0);
            } else {
                double cur = px_to_time(app, ev->wheel.x);
                double vd = app->view_end - app->view_start;
                double f = ev->wheel.delta > 0 ? (1.0 - ZOOM_FACTOR) : (1.0 + ZOOM_FACTOR);
                double nd = vd * f;
                double dur = get_dur(app);
                if (nd < MIN_VIEW_DUR) nd = MIN_VIEW_DUR;
                if (nd > dur) nd = dur;
                double ratio = (cur - app->view_start) / vd;
                app->view_start = cur - ratio * nd;
                app->view_end = app->view_start + nd;
                clamp_view(app);
            }
        }
    } else if (ev->type == NUI_EVT_TYPE_KEY_DOWN && !nui_ui_text_focused(app->ui)) {
        int k = ev->key.keycode;
        if (k == ' ') toggle_play(app);
        else if (k == NUI_EVT_KEY_ENTER && app->has_sel) assign_selection(app);
        else if (k == NUI_EVT_KEY_DOWN) {
            if (app->list_tab == 0 && app->proj.word_count > 0) {
                app->selected_word = (app->selected_word < 0) ? 0 : (app->selected_word + 1 < app->proj.word_count ? app->selected_word + 1 : app->proj.word_count - 1);
                app->has_analysis = 0;
            } else if (app->list_tab == 1 && app->proj.sentence_count > 0) {
                app->selected_sent = (app->selected_sent < 0) ? 0 : (app->selected_sent + 1 < app->proj.sentence_count ? app->selected_sent + 1 : app->proj.sentence_count - 1);
            }
        } else if (k == NUI_EVT_KEY_UP) {
            if (app->list_tab == 0 && app->proj.word_count > 0) {
                app->selected_word = (app->selected_word <= 0) ? 0 : app->selected_word - 1;
                app->has_analysis = 0;
            } else if (app->list_tab == 1 && app->proj.sentence_count > 0) {
                app->selected_sent = (app->selected_sent <= 0) ? 0 : app->selected_sent - 1;
            }
        } else if (k == 'a' || k == 'A') pan_view(app, -1.0);
        else if (k == 'd' || k == 'D') pan_view(app, 1.0);
        else if (k == '+' || k == '=') zoom_in(app);
        else if (k == '-') zoom_out(app);
        else if (k == NUI_EVT_KEY_HOME) { app->view_start = 0.0; app->view_end = get_dur(app); }
    }
}

static void draw_frame(AppState *app) {
    NuiUiContext *ui = app->ui;
    int win_w = 0, win_h = 0;
    nui_wsi_get_window_size(app->win, &win_w, &win_h);

    refresh_analysis(app);
    nui_ui_begin(ui);

    /* ── Header bar ── */
    int hdr_w[8] = { 210, 92, 92, 110, 86, 86, 92, 0 };
    nui_ui_row(ui, 8, hdr_w, 30);
    nui_ui_label_ex(ui, "ALIGN · Pronunciacion", app->font_reg, COL_ACCENT, NUI_UI_ALIGN_LEFT);

    if (nui_ui_button_ex(ui, "Abrir Audio", NUI_UI_BUTTON_PRIMARY, NULL)) {
        char *path = nui_wsi_show_open_file_dialog(app->win, "Abrir audio", "Audio (*.wav;*.flac;*.ogg)\0*.wav;*.flac;*.ogg\0All (*.*)\0*.*\0");
        if (path) {
            audio_player_stop(app->player);
            app->playing_ref_synth = 0;
            if (audio_load_file(path, &app->audio) == 0) on_audio_loaded(app);
            else snprintf(app->status_msg, sizeof(app->status_msg), "Error al cargar: %s", path);
            nui_wsi_free(path);
        }
    }
    int is_rec = audio_recorder_is_recording(app->recorder);
    nui_ui_push_id_int(ui, 9901);
    char rec_lbl[32];
    if (is_rec) snprintf(rec_lbl, sizeof(rec_lbl), "Stop %.1fs", audio_recorder_get_elapsed_sec(app->recorder));
    else snprintf(rec_lbl, sizeof(rec_lbl), "%s", app->rec_auto_2s ? "Rec 2s" : "Grabar");
    if (nui_ui_button_ex(ui, rec_lbl, NUI_UI_BUTTON_DANGER, NULL)) {
        if (is_rec) finish_async_recording(app);
        else start_async_recording(app, 0, 0);
    }
    nui_ui_pop_id(ui);

    if (nui_ui_button(ui, app->rec_auto_2s ? "Modo: Auto 2s" : "Modo: Start/Stop")) {
        app->rec_auto_2s = !app->rec_auto_2s;
    }
    if (nui_ui_button(ui, "Import JSON")) {
        char *path = nui_wsi_show_open_file_dialog(app->win, "Importar JSON", "JSON (*.json)\0*.json\0");
        if (path) {
            if (align_import_json(&app->proj, path) == 0) {
                nui_gapbuf_set_text(app->trans_buf, app->proj.transcription, strlen(app->proj.transcription));
                app->selected_word = -1;
                app->selected_sent = -1;
                app->has_analysis = 0;
                snprintf(app->status_msg, sizeof(app->status_msg), "JSON importado: %s", path);
            } else {
                snprintf(app->status_msg, sizeof(app->status_msg), "Error al importar JSON: %s", path);
            }
            nui_wsi_free(path);
        }
    }
    if (nui_ui_button(ui, "Export JSON")) {
        char *path = nui_wsi_show_save_file_dialog_ex(app->win, "Exportar JSON", "JSON (*.json)\0*.json\0", "json");
        if (path) {
            if (align_export_json(&app->proj, path) == 0)
                snprintf(app->status_msg, sizeof(app->status_msg), "JSON guardado: %s", path);
            else
                snprintf(app->status_msg, sizeof(app->status_msg), "Error al guardar JSON: %s", path);
            nui_wsi_free(path);
        }
    }
    if (nui_ui_button(ui, "Export WAVs")) {
        int exported = 0;
        for (int i = 0; i < app->proj.word_count; i++) {
            const AlignWord *w = &app->proj.words[i];
            if (w->has_time && app->has_audio) {
                char safe[64], out_name[128];
                sanitize_filename(w->text, safe, sizeof(safe));
                snprintf(out_name, sizeof(out_name), "word_%d_%s.wav", w->id, safe);
                if (audio_export_wav_segment(&app->audio, w->start_time, w->end_time, out_name) == 0)
                    exported++;
            }
        }
        snprintf(app->status_msg, sizeof(app->status_msg), "Exportados %d segmentos WAV en el directorio actual", exported);
    }
    if (is_rec) {
        double el = audio_recorder_get_elapsed_sec(app->recorder);
        double mx = audio_recorder_get_max_sec(app->recorder);
        float frac = (mx > 0.0) ? (float)(el / mx) : 0.0f;
        nui_ui_progress(ui, frac, COL_RED);
    } else {
        nui_ui_label_ex(ui, app->status_msg, app->font_small, COL_TEXT_DIM, NUI_UI_ALIGN_RIGHT);
    }

    /* ── Waveform, Spectrogram & Minimap Panel ── */
    if (app->show_spectrogram) {
        nui_ui_row(ui, 1, (const int[]){0}, 84);
        NuiUiRect wr = nui_ui_next_rect(ui);
        draw_waveform(app, wr);

        nui_ui_row(ui, 1, (const int[]){0}, 86);
        NuiUiRect sr = nui_ui_next_rect(ui);
        draw_spectrogram(app, sr);
    } else {
        nui_ui_row(ui, 1, (const int[]){0}, 125);
        NuiUiRect wr = nui_ui_next_rect(ui);
        draw_waveform(app, wr);
    }

    nui_ui_row(ui, 1, (const int[]){0}, 20);
    NuiUiRect mr = nui_ui_next_rect(ui);
    draw_minimap(app, mr);

    /* Waveform controls */
    int ctrl_w[12] = { 66, 66, 68, 90, 96, 68, 42, 28, 28, 28, 28, 0 };
    nui_ui_row(ui, 12, ctrl_w, 26);
    nui_ui_push_id_int(ui, 9902);
    if (nui_ui_button_ex(ui, (audio_player_is_playing(app->player) && !app->playing_ref_synth) ? "Pausa" : "Play", NUI_UI_BUTTON_PRIMARY, NULL)) {
        toggle_play(app);
    }
    nui_ui_pop_id(ui);
    if (nui_ui_button(ui, "Play Sel")) {
        if (app->has_audio && app->has_sel) {
            app->playing_ref_synth = 0;
            audio_player_play(app->player, &app->audio, app->sel_start, app->sel_end);
        }
    }
    if (nui_ui_button(ui, "Auto-Sel")) {
        if (auto_select_active(app)) {
            snprintf(app->status_msg, sizeof(app->status_msg),
                     "VAD auto-seleccion: %.2fs -> %.2fs (%.0f ms)",
                     app->sel_start, app->sel_end, (app->sel_end - app->sel_start) * 1000.0);
        } else {
            snprintf(app->status_msg, sizeof(app->status_msg), "VAD: no se detecto voz activa.");
        }
    }
    if (nui_ui_button(ui, "Auto-Alinear")) {
        int n_al = auto_align_words_energy(app);
        if (n_al > 0) snprintf(app->status_msg, sizeof(app->status_msg), "Auto-alineadas %d palabras (CTC Viterbi acustico)", n_al);
        else snprintf(app->status_msg, sizeof(app->status_msg), "Auto-Alinear: carga audio y escribe palabras primero.");
    }
    if (nui_ui_button(ui, "Asignar [Ent]")) assign_selection(app);
    if (nui_ui_button_ex(ui, "Espectr.", app->show_spectrogram ? NUI_UI_BUTTON_PRIMARY : NUI_UI_BUTTON_NORMAL, NULL)) {
        app->show_spectrogram = !app->show_spectrogram;
    }
    if (nui_ui_button(ui, "Fit")) { app->view_start = 0.0; app->view_end = get_dur(app); }
    if (nui_ui_button(ui, "<")) pan_view(app, -1.0);
    if (nui_ui_button(ui, ">")) pan_view(app, 1.0);
    if (nui_ui_button(ui, "+")) zoom_in(app);
    if (nui_ui_button(ui, "-")) zoom_out(app);

    char info[128];
    if (app->has_sel) {
        char s1[24], s2[24];
        fmt_time(app->sel_start, s1, sizeof(s1));
        fmt_time(app->sel_end, s2, sizeof(s2));
        snprintf(info, sizeof(info), "Sel: %s -> %s (%.0f ms)", s1, s2, (app->sel_end - app->sel_start) * 1000.0);
        nui_ui_label_ex(ui, info, app->font_small, COL_BLUE, NUI_UI_ALIGN_LEFT);
    } else if (app->has_audio) {
        char p1[24], p2[24];
        fmt_time(audio_player_get_pos(app->player), p1, sizeof(p1));
        fmt_time(app->audio.duration, p2, sizeof(p2));
        snprintf(info, sizeof(info), "%s / %s · %d Hz · Zoom %.1fx",
                 p1, p2, app->audio.sample_rate, get_dur(app) / (app->view_end - app->view_start));
        nui_ui_label_ex(ui, info, app->font_small, COL_TEXT_DIM, NUI_UI_ALIGN_LEFT);
    } else {
        nui_ui_label_dim(ui, "Scroll: zoom · Shift+Scroll: pan · Drag: seleccionar");
    }

    /* ── Transcription input ── */
    nui_ui_row(ui, 1, (const int[]){0}, 56);
    if (nui_ui_text_area(ui, "trans_area", app->trans_buf) & NUI_UI_TEXT_CHANGED) {
        char *txt = nui_gapbuf_get_text(app->trans_buf);
        if (txt) {
            align_sync_words(&app->proj, txt);
            nui_wsi_free(txt);
            if (app->selected_word >= app->proj.word_count)
                app->selected_word = app->proj.word_count - 1;
        }
    }

    /* ── Bottom Work Area: Splitter (Left List | Right Editor & Judge) ── */
    NuiUiRect rem = nui_ui_content_rect(ui);
    int used_y = app->show_spectrogram ? 310 : 266;
    NuiUiRect work_r = { rem.x, rem.y + used_y, rem.w, win_h - (rem.y + used_y) - 10 };
    if (work_r.h < 220) work_r.h = 220;

    NuiUiRect left_r, right_r;
    nui_ui_splitter(ui, "main_split", work_r, NUI_UI_SPLIT_LEFT_RIGHT, &app->split_pos, 260, 420, &left_r, &right_r);

    /* ── Left Panel: Words / Sentences ── */
    nui_ui_begin_panel(ui, left_r, COL_BG_PANEL);
    const char *ltabs[2] = { "Words", "Sentences" };
    nui_ui_tabs(ui, ltabs, 2, &app->list_tab);

    NuiUiRect lcont = nui_ui_content_rect(ui);
    NuiUiRect scroll_r = { lcont.x, lcont.y + 34, lcont.w, lcont.h - 38 };
    nui_ui_begin_scroll(ui, "left_scroll", scroll_r);
    if (app->list_tab == 0) {
        for (int i = 0; i < app->proj.word_count; i++) {
            AlignWord *w = &app->proj.words[i];
            nui_ui_push_id_int(ui, i);
            int rw[4] = { 0, 72, 26, 26 };
            nui_ui_row(ui, 4, rw, 26);
            char lbl[128];
            if (w->has_time) snprintf(lbl, sizeof(lbl), "%d %s [%.2f-%.2f]", i, w->text, w->start_time, w->end_time);
            else snprintf(lbl, sizeof(lbl), "%d %s", i, w->text);
            if (nui_ui_selectable(ui, lbl, i == app->selected_word)) {
                app->selected_word = i;
                app->has_analysis = 0;
            }
            nui_ui_text_input(ui, "ipa_in", w->ipa, ALIGN_MAX_TEXT, "/ipa/");
            if (w->has_time && nui_ui_button_ex(ui, ">", NUI_UI_BUTTON_FLAT, NULL)) {
                audio_player_play(app->player, &app->audio, w->start_time, w->end_time);
            } else if (!w->has_time) {
                nui_ui_label_dim(ui, "-");
            }
            if (w->has_time && nui_ui_button_ex(ui, "x", NUI_UI_BUTTON_DANGER, NULL)) {
                w->has_time = 0;
            } else if (!w->has_time) {
                nui_ui_label_dim(ui, "");
            }
            nui_ui_pop_id(ui);
        }
    } else {
        for (int i = 0; i < app->proj.sentence_count; i++) {
            AlignSentence *s = &app->proj.sentences[i];
            nui_ui_push_id_int(ui, 1000 + i);
            int rw[3] = { 0, 28, 28 };
            nui_ui_row(ui, 3, rw, 28);
            char lbl[160];
            snprintf(lbl, sizeof(lbl), "S%d: %.40s", i, s->text);
            if (nui_ui_selectable(ui, lbl, i == app->selected_sent)) app->selected_sent = i;
            if (s->has_time && nui_ui_button_ex(ui, ">", NUI_UI_BUTTON_FLAT, NULL))
                audio_player_play(app->player, &app->audio, s->start_time, s->end_time);
            else if (!s->has_time) nui_ui_label_dim(ui, "-");
            if (s->has_time && nui_ui_button_ex(ui, "x", NUI_UI_BUTTON_DANGER, NULL))
                s->has_time = 0;
            else if (!s->has_time) nui_ui_label_dim(ui, "");
            nui_ui_pop_id(ui);
        }
    }
    nui_ui_end_scroll(ui);
    nui_ui_end_panel(ui);

    /* ── Right Panel: Juez L2 | Calibracion L1 | Sentences | IPA <-> Grapheme | Shortcuts ── */
    nui_ui_begin_panel(ui, right_r, COL_BG_PANEL);
    const char *rtabs[5] = { "Juez L2", "Calibracion L1", "Sentences", "IPA <-> Grapheme", "Shortcuts" };
    nui_ui_tabs(ui, rtabs, 5, &app->right_tab);

    NuiUiRect rcont = nui_ui_content_rect(ui);
    NuiUiRect rscroll = { rcont.x, rcont.y + 34, rcont.w, rcont.h - 38 };
    nui_ui_begin_scroll(ui, "right_scroll", rscroll);

    if (app->right_tab == 0) {
        /* 1. L1 Profile summary */
        char prof_lbl[180];
        snprintf(prof_lbl, sizeof(prof_lbl),
                 "Perfil L1 (%d/5 voc): VTL=%.1f cm | alpha=%.3f | maxF=%.0f Hz | /s/=%.0f Hz | F0=[%.0f..%.0f]",
                 phon_profile_calibrated_vowel_count(&app->profile),
                 app->profile.vtl_cm, app->profile.alpha_nearey, phon_profile_max_formant_hz(&app->profile),
                 app->profile.s_cog_hz, app->profile.f0_min_hz, app->profile.f0_max_hz);
        nui_ui_label_ex(ui, prof_lbl, app->font_small, COL_GREEN, NUI_UI_ALIGN_LEFT);

        /* 2. Target L2 selection (row 1) + Actions (row 2) for clean 920x620 layout */
        const char *langs[2] = { "Chino Mandarin", "Aleman" };
        int lang_w[2] = { 140, 0 };
        nui_ui_row(ui, 2, lang_w, 26);
        if (nui_ui_select(ui, "lang_sel", langs, 2, &app->target_lang)) {
            app->target_idx = 0;
            app->hist_count = 0;
        }
        int n_targets = phon_get_target_count((TargetLanguage)app->target_lang);
        if (n_targets > 32) n_targets = 32;
        const char *t_labels[32];
        for (int i = 0; i < n_targets; i++) {
            t_labels[i] = phon_get_target((TargetLanguage)app->target_lang, i)->label;
        }
        if (nui_ui_select(ui, "target_sel", t_labels, n_targets, &app->target_idx)) {
            app->hist_count = 0;
        }

        const L2TargetNorm *target = phon_get_target((TargetLanguage)app->target_lang, app->target_idx);
        int act_w[4] = { 112, 134, 112, 0 };
        nui_ui_row(ui, 4, act_w, 26);
        if (nui_ui_button(ui, "Escuchar Obj.")) {
            if (target) {
                audio_player_stop(app->player);
                if (synth_target_reference(&app->profile, target, 16000, &app->ref_synth) == 0) {
                    app->playing_ref_synth = 1;
                    audio_player_play(app->player, &app->ref_synth, 0.0, app->ref_synth.duration);
                    snprintf(app->status_msg, sizeof(app->status_msg),
                             "Sintesis Klatt personalizada para /%s/ (alpha=%.2f)",
                             target->ipa, app->profile.alpha_nearey);
                }
            }
        }
        nui_ui_push_id_int(ui, 9903);
        if (nui_ui_button_ex(ui, is_rec ? "Detener y Evaluar" : "Grabar y Evaluar",
                             is_rec ? NUI_UI_BUTTON_DANGER : NUI_UI_BUTTON_PRIMARY, NULL)) {
            if (is_rec) finish_async_recording(app);
            else start_async_recording(app, 1, 0);
        }
        nui_ui_pop_id(ui);
        if (nui_ui_button(ui, "Evaluar Frase")) {
            if (app->has_audio && app->phrase_eval && app->proj.word_count > 0) {
                int has_any_time = 0;
                for (int wi = 0; wi < app->proj.word_count; wi++) {
                    if (app->proj.words[wi].has_time) { has_any_time = 1; break; }
                }
                if (!has_any_time) auto_align_words_energy(app);
                int ne = phon_evaluate_phrase(&app->profile, (TargetLanguage)app->target_lang,
                                              app->audio.samples, app->audio.num_frames, app->audio.sample_rate,
                                              app->proj.words, app->proj.word_count, app->phrase_eval);
                app->has_phrase_eval = (ne > 0);
                if (ne > 0) {
                    snprintf(app->status_msg, sizeof(app->status_msg),
                             "Frase evaluada: %d/%d aprobadas (promedio %.1f%%)",
                             app->phrase_eval->passed_count, ne, app->phrase_eval->mean_score_0_100);
                } else {
                    snprintf(app->status_msg, sizeof(app->status_msg),
                             "Evaluar Frase: no se encontraron palabras alineadas para este idioma.");
                }
            } else {
                snprintf(app->status_msg, sizeof(app->status_msg),
                         "Evaluar Frase: graba o carga audio y escribe palabras en la transcripcion.");
            }
        }
        if (target && target->example) {
            char ex_lbl[96];
            snprintf(ex_lbl, sizeof(ex_lbl), "Ej: %s", target->example);
            nui_ui_label_ex(ui, ex_lbl, app->font_small, COL_ACCENT, NUI_UI_ALIGN_LEFT);
        } else {
            nui_ui_label_dim(ui, "");
        }

        JudgeResult jr = {0};
        if (app->has_analysis && target) {
            jr = phon_judge_production(&app->profile, target, &app->last_analysis);
        }

        /* 3. Live Acoustic Readout + Verdict */
        if (app->has_analysis) {
            const AcousticAnalysis *a = &app->last_analysis;
            char meas[256];
            char vot_str[24];
            if (a->vot_ms <= PRON_VOT_NA + 10.0) snprintf(vot_str, sizeof(vot_str), "N/A");
            else snprintf(vot_str, sizeof(vot_str), "%.1f", a->vot_ms);
            if (target && target->pclass == PHONEME_VOWEL && jr.f2_prime_hz > 0.0) {
                snprintf(meas, sizeof(meas),
                         "F1=%.0f F2=%.0f F3=%.0f Hz (p=%d) | F2'=%.0f | VISC=%.1f Bk | F0=%.0f | %.0f ms",
                         a->formants.freq[0], a->formants.freq[1], a->formants.freq[2],
                         a->formants.selected_lpc_order, jr.f2_prime_hz, jr.visc_glide_bark,
                         a->pitch.voiced ? a->pitch.f0_hz : 0.0, a->duration_ms);
            } else {
                snprintf(meas, sizeof(meas),
                         "F1=%.0f F2=%.0f F3=%.0f F4=%.0f Hz (p=%d) | CoG=%.0f | F0=%.1f | VOT=%s | %.0f ms",
                         a->formants.freq[0], a->formants.freq[1], a->formants.freq[2], a->formants.freq[3],
                         a->formants.selected_lpc_order, a->moments.cog,
                         a->pitch.voiced ? a->pitch.f0_hz : 0.0, vot_str, a->duration_ms);
            }
            nui_ui_label_ex(ui, meas, app->font_small, COL_BLUE, NUI_UI_ALIGN_LEFT);

            int vw[3] = { 90, 110, 0 };
            nui_ui_row(ui, 3, vw, 24);
            nui_ui_badge(ui, jr.pass ? "APROBADO" : "AJUSTAR", jr.pass ? COL_GREEN : COL_RED);
            nui_ui_progress(ui, (float)(jr.score_0_100 / 100.0), jr.pass ? COL_GREEN : COL_ACCENT);
            nui_ui_label_ex(ui, jr.feedback, app->font_small, COL_TEXT, NUI_UI_ALIGN_LEFT);
        } else {
            nui_ui_label_dim(ui, "Usa [Grabar y Evaluar] o selecciona una region en la forma de onda.");
        }

        /* Recent practice history strip */
        if (app->hist_count > 0) {
            char hbuf[256] = "Historial reciente: ";
            for (int i = 0; i < app->hist_count; i++) {
                char item[48];
                snprintf(item, sizeof(item), "%s#%d: %.0f%% (D=%.1f)",
                         i > 0 ? "  |  " : "", i + 1, app->hist_score[i], app->hist_dm[i]);
                strncat(hbuf, item, sizeof(hbuf) - strlen(hbuf) - 1);
            }
            nui_ui_label_ex(ui, hbuf, app->font_small, COL_TEXT_DIM, NUI_UI_ALIGN_LEFT);
        }

        /* 4. F1-F2 Vowel Triangle Plot or Chao Tone Contour Plot */
        nui_ui_row(ui, 1, (const int[]){0}, 230);
        NuiUiRect plot_r = nui_ui_next_rect(ui);
        if (target && target->pclass == PHONEME_TONE) {
            draw_tone_plot(app, plot_r, target, &jr);
        } else {
            draw_vowel_plot(app, plot_r, target, &jr);
        }

        /* 5. Word-by-word Phrase Evaluation Scorecard (click any word to inspect) */
        if (app->has_phrase_eval && app->phrase_eval && app->phrase_eval->evaluated_count > 0) {
            nui_ui_separator(ui);
            const PhraseEvalResult *pe = app->phrase_eval;
            char psum[192];
            if (pe->worst_item_idx >= 0 && pe->worst_item_idx < pe->count) {
                const WordEvalResult *wr = &pe->items[pe->worst_item_idx];
                snprintf(psum, sizeof(psum), "Frase: %d/%d OK | Prom: %.1f%% | Foco: '%s' (%.0f%%)",
                         pe->passed_count, pe->evaluated_count, pe->mean_score_0_100,
                         app->proj.words[wr->word_idx].text, wr->combined_score);
            } else {
                snprintf(psum, sizeof(psum), "Frase: %d/%d OK | Prom: %.1f%%",
                         pe->passed_count, pe->evaluated_count, pe->mean_score_0_100);
            }
            int sw[2] = { 0, 100 };
            nui_ui_row(ui, 2, sw, 22);
            nui_ui_label_ex(ui, psum, app->font_small, COL_ACCENT, NUI_UI_ALIGN_LEFT);
            nui_ui_progress(ui, (float)(pe->mean_score_0_100 / 100.0),
                            (pe->passed_count == pe->evaluated_count) ? COL_GREEN : COL_ACCENT);

            for (int k = 0; k < pe->count; k++) {
                const WordEvalResult *it = &pe->items[k];
                if (!it->evaluated || !it->target) continue;
                const AlignWord *aw = &app->proj.words[it->word_idx];
                nui_ui_push_id_int(ui, 7000 + k);
                int rw[3] = { 76, 155, 0 };
                nui_ui_row(ui, 3, rw, 22);
                nui_ui_badge(ui, it->combined_pass ? "OK" : "AJUSTE", it->combined_pass ? COL_GREEN : COL_RED);
                char wlbl[96];
                if (it->has_tone_judge && it->tone_target) {
                    snprintf(wlbl, sizeof(wlbl), "%s /%s/ [%s] %.0f%%",
                             aw->text, it->target->ipa, it->tone_target->ipa, it->combined_score);
                } else {
                    snprintf(wlbl, sizeof(wlbl), "%s /%s/ %.0f%%",
                             aw->text, it->target->ipa, it->combined_score);
                }
                if (nui_ui_selectable(ui, wlbl, app->selected_word == it->word_idx)) {
                    app->selected_word = it->word_idx;
                    app->has_sel = 1;
                    app->sel_start = aw->start_time;
                    app->sel_end = aw->end_time;
                    app->has_analysis = 0;
                    int nt = phon_get_target_count((TargetLanguage)app->target_lang);
                    for (int ti = 0; ti < nt; ti++) {
                        if (phon_get_target((TargetLanguage)app->target_lang, ti) == it->target) {
                            app->target_idx = ti;
                            break;
                        }
                    }
                }
                nui_ui_label_ex(ui, it->judge.feedback, app->font_small, COL_TEXT_DIM, NUI_UI_ALIGN_LEFT);
                nui_ui_pop_id(ui);
            }
        }
    } else if (app->right_tab == 1) {
        /* ── Guided L1 Calibration Wizard (8 steps) ── */
        static const char *WIZ_TITLES[8] = {
            "1/8 Vocal /i/", "2/8 Vocal /e/", "3/8 Vocal /a/", "4/8 Vocal /o/",
            "5/8 Vocal /u/", "6/8 Fricativa /s/", "7/8 Tono F0 grave", "8/8 Tono F0 agudo"
        };
        static const char *WIZ_PROMPTS[8] = {
            "Deci 'pi' o 'si' sosteniendo la /i/ clara (contexto bilabial/alveolar).",
            "Deci 'pe' o 'te' sosteniendo la /e/ clara.",
            "Deci 'pa' o 'ta' sosteniendo la /a/ clara.",
            "Deci 'po' o 'to' sosteniendo la /o/ clara.",
            "Deci 'pu' o 'tu' sosteniendo la /u/ clara.",
            "Sostene una /s/ espanola nitida ('sssss') durante ~1 segundo.",
            "Deci una /a/ en tu tono comodo mas GRAVE (sin forzar ni voz rota).",
            "Deci una /a/ en tu tono comodo mas AGUDO (sin pasar a falsete)."
        };

        int done_steps = phon_profile_calibrated_vowel_count(&app->profile)
                       + (app->profile.s_calibrated ? 1 : 0)
                       + (app->profile.f0_min_cal ? 1 : 0)
                       + (app->profile.f0_max_cal ? 1 : 0);

        int pw[2] = { 180, 0 };
        nui_ui_row(ui, 2, pw, 22);
        char p_txt[64];
        snprintf(p_txt, sizeof(p_txt), "Progreso L1: %d / 8 pasos", done_steps);
        nui_ui_label_ex(ui, p_txt, app->font_small, COL_GREEN, NUI_UI_ALIGN_LEFT);
        nui_ui_progress(ui, (float)done_steps / 8.0f, COL_GREEN);

        char stats[180];
        snprintf(stats, sizeof(stats),
                 "VTL=%.2f cm | alpha=%.3f | maxF=%.0f Hz | F0 span=%.1f st | /s/=%.0f Hz",
                 app->profile.vtl_cm, app->profile.alpha_nearey, phon_profile_max_formant_hz(&app->profile),
                 phon_hz_to_semitones(app->profile.f0_max_hz, app->profile.f0_min_hz),
                 app->profile.s_cog_hz);
        nui_ui_label_ex(ui, stats, app->font_small, COL_BLUE, NUI_UI_ALIGN_LEFT);
        nui_ui_separator(ui);

        /* Active step prompt & controls */
        nui_ui_label_ex(ui, WIZ_TITLES[app->wiz_step], app->font_reg, COL_ACCENT, NUI_UI_ALIGN_LEFT);
        nui_ui_label_ex(ui, WIZ_PROMPTS[app->wiz_step], app->font_small, COL_TEXT, NUI_UI_ALIGN_LEFT);

        int bw[4] = { 150, 110, 62, 0 };
        nui_ui_row(ui, 4, bw, 28);
        nui_ui_push_id_int(ui, 9904);
        if (nui_ui_button_ex(ui, is_rec ? "Detener y Capturar" : "Grabar y Capturar",
                             is_rec ? NUI_UI_BUTTON_DANGER : NUI_UI_BUTTON_PRIMARY, NULL)) {
            if (is_rec) finish_async_recording(app);
            else start_async_recording(app, 2, app->wiz_step);
        }
        nui_ui_pop_id(ui);
        if (nui_ui_button(ui, "Usar Seleccion")) {
            apply_wizard_capture(app, app->wiz_step);
        }
        if (nui_ui_button(ui, "< Ant")) {
            if (app->wiz_step > 0) app->wiz_step--;
        }
        if (nui_ui_button(ui, "Sig >")) {
            if (app->wiz_step < 7) app->wiz_step++;
        }

        int bw2[4] = { 105, 110, 100, 0 };
        nui_ui_row(ui, 4, bw2, 24);
        if (nui_ui_button(ui, "Guardar JSON")) {
            if (phon_profile_save_json(&app->profile, "speaker_profile.json") == 0)
                snprintf(app->status_msg, sizeof(app->status_msg), "Perfil guardado en speaker_profile.json");
            else
                snprintf(app->status_msg, sizeof(app->status_msg), "Error al guardar speaker_profile.json");
        }
        if (nui_ui_button(ui, "Guardar como...")) {
            char *path = nui_wsi_show_save_file_dialog_ex(app->win, "Guardar perfil L1", "JSON (*.json)\0*.json\0", "json");
            if (path) {
                if (phon_profile_save_json(&app->profile, path) == 0)
                    snprintf(app->status_msg, sizeof(app->status_msg), "Perfil guardado: %s", path);
                else
                    snprintf(app->status_msg, sizeof(app->status_msg), "Error al guardar: %s", path);
                nui_wsi_free(path);
            }
        }
        if (nui_ui_button(ui, "Cargar Perfil")) {
            char *path = nui_wsi_show_open_file_dialog(app->win, "Cargar perfil L1", "JSON (*.json)\0*.json\0");
            if (path) {
                if (phon_profile_load_json(&app->profile, path) == 0) {
                    app->has_analysis = 0;
                    snprintf(app->status_msg, sizeof(app->status_msg), "Perfil cargado: %s", path);
                } else {
                    snprintf(app->status_msg, sizeof(app->status_msg), "Error al cargar: %s", path);
                }
                nui_wsi_free(path);
            }
        }
        if (nui_ui_button_ex(ui, "Reset Perfil", NUI_UI_BUTTON_DANGER, NULL)) {
            phon_profile_init_default(&app->profile);
            app->wiz_step = 0;
            app->has_analysis = 0;
        }

        nui_ui_separator(ui);

        /* Step selector table (click any step to re-record or add repetitions) */
        for (int s = 0; s < 8; s++) {
            nui_ui_push_id_int(ui, 8000 + s);
            int sw[2] = { 155, 0 };
            nui_ui_row(ui, 2, sw, 22);
            int is_done = (s < 5) ? app->profile.l1_vowel_set[s]
                                  : (s == 5 ? app->profile.s_calibrated : (s == 6 ? app->profile.f0_min_cal : app->profile.f0_max_cal));
            char slbl[64];
            snprintf(slbl, sizeof(slbl), "%s %s", is_done ? "[OK]" : "[  ]", WIZ_TITLES[s]);
            if (nui_ui_selectable(ui, slbl, s == app->wiz_step)) {
                app->wiz_step = s;
            }
            char val[128];
            if (s < 5) {
                snprintf(val, sizeof(val), "F1=%.0f F2=%.0f F3=%.0f Hz (reps=%d)",
                         app->profile.l1_f1[s], app->profile.l1_f2[s],
                         app->profile.l1_f3[s], app->profile.l1_vowel_reps[s]);
            } else if (s == 5) {
                snprintf(val, sizeof(val), "CoG=%.0f Hz (beta=%.2f)",
                         app->profile.s_cog_hz, app->profile.beta_sibilant);
            } else if (s == 6) {
                snprintf(val, sizeof(val), "F0 min=%.1f Hz", app->profile.f0_min_hz);
            } else {
                snprintf(val, sizeof(val), "F0 max=%.1f Hz", app->profile.f0_max_hz);
            }
            nui_ui_label_ex(ui, val, app->font_small, is_done ? COL_GREEN : COL_TEXT_DIM, NUI_UI_ALIGN_LEFT);
            nui_ui_pop_id(ui);
        }

        nui_ui_space(ui, 6);
        nui_ui_row(ui, 1, (const int[]){0}, 180);
        NuiUiRect wiz_plot_r = nui_ui_next_rect(ui);
        draw_vowel_plot(app, wiz_plot_r, NULL, NULL);
    } else if (app->right_tab == 2) {
        nui_ui_label_dim(ui, "Click en un separador para dividir o unir oraciones:");
        if (nui_ui_button(ui, "Re-detectar por puntuacion")) align_redetect_breaks(&app->proj);
        nui_ui_space(ui, 6);
        for (int i = 0; i < app->proj.sentence_count; i++) {
            const AlignSentence *s = &app->proj.sentences[i];
            char line[576];
            snprintf(line, sizeof(line), "S%d [%d..%d]: %s", s->id, s->word_start, s->word_end, s->text);
            nui_ui_label_ex(ui, line, app->font_small, SENT_BORDERS[i % 4], NUI_UI_ALIGN_LEFT);
        }
        nui_ui_space(ui, 6);
        int per_row = 6;
        for (int i = 1; i < app->proj.word_count; i += per_row) {
            int cnt = (app->proj.word_count - i) < per_row ? (app->proj.word_count - i) : per_row;
            int w_arr[6] = {0,0,0,0,0,0};
            nui_ui_row(ui, cnt, w_arr, 24);
            for (int k = 0; k < cnt; k++) {
                int wi = i + k;
                nui_ui_push_id_int(ui, 5000 + wi);
                char bl[96];
                snprintf(bl, sizeof(bl), "%s %s", app->proj.sentence_breaks[wi] ? "[|]" : " . ", app->proj.words[wi].text);
                if (nui_ui_button_ex(ui, bl, app->proj.sentence_breaks[wi] ? NUI_UI_BUTTON_DANGER : NUI_UI_BUTTON_NORMAL, NULL)) {
                    align_toggle_break(&app->proj, wi);
                }
                nui_ui_pop_id(ui);
            }
        }
    } else if (app->right_tab == 3) {
        if (app->selected_word < 0 || app->selected_word >= app->proj.word_count) {
            nui_ui_label_dim(ui, "Selecciona una palabra en la lista izquierda para editar IPA <-> Grafema.");
        } else {
            AlignWord *w = &app->proj.words[app->selected_word];
            char hdr[160];
            snprintf(hdr, sizeof(hdr), "Palabra: %s   /%s/", w->text, w->ipa);
            nui_ui_label_ex(ui, hdr, app->font_reg, COL_ACCENT, NUI_UI_ALIGN_LEFT);
            nui_ui_space(ui, 4);
            for (int g = 0; g < w->group_count; g++) {
                nui_ui_push_id_int(ui, 9000 + g);
                int gw[4] = { 90, 110, 70, 70 };
                nui_ui_row(ui, 4, gw, 26);
                nui_ui_label(ui, w->groups[g].graphemes);
                nui_ui_text_input(ui, "g_ipa", w->groups[g].ipa, ALIGN_MAX_TEXT, "IPA");
                if (g + 1 < w->group_count && nui_ui_button(ui, "Unir ->")) {
                    align_merge_ipa_groups(&app->proj, app->selected_word, g);
                    nui_ui_pop_id(ui);
                    break;
                } else if (g + 1 >= w->group_count) {
                    nui_ui_label_dim(ui, "");
                }
                if (strlen(w->groups[g].graphemes) > 1 && nui_ui_button(ui, "Dividir")) {
                    align_split_ipa_group(&app->proj, app->selected_word, g, 1);
                    nui_ui_pop_id(ui);
                    break;
                } else {
                    nui_ui_label_dim(ui, "");
                }
                nui_ui_pop_id(ui);
            }
        }
    } else {
        nui_ui_label(ui, "Atajos de teclado (ALIGN C11):");
        nui_ui_label_dim(ui, "Space         - Play / Pausa");
        nui_ui_label_dim(ui, "Enter         - Asignar seleccion a la palabra/oracion activa");
        nui_ui_label_dim(ui, "Arriba/Abajo  - Navegar lista de palabras u oraciones");
        nui_ui_label_dim(ui, "Scroll        - Zoom sobre la forma de onda");
        nui_ui_label_dim(ui, "Shift+Scroll  - Desplazar (pan) forma de onda");
        nui_ui_label_dim(ui, "A / D         - Pan izquierda / derecha");
        nui_ui_label_dim(ui, "+ / - / Home  - Zoom in / Zoom out / Ajustar todo");
    }

    nui_ui_end_scroll(ui);
    nui_ui_end_panel(ui);
}

/* Prefer fonts with broad Unicode IPA coverage (FreeSans / DejaVuSans / NotoSans)
 * because NATIVEGUI_FREETYPE=ON does not chain fallback fonts for missing IPA glyphs. */
static const char *find_ipa_font_static(void) {
    static const char *CANDS[] = {
        "/usr/share/fonts/gnu-free/FreeSans.otf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        NULL
    };
    for (int i = 0; CANDS[i]; i++) {
        FILE *f = fopen(CANDS[i], "rb");
        if (f) { fclose(f); return CANDS[i]; }
    }
    return NULL;
}

int main(int argc, char **argv) {
    nui_wsi_enable_high_dpi();
    NuiWindow *win = nui_wsi_create_window("Pronunciacion — ALIGN + Juez Fonetico L1->L2 (C11)", 1280, 820);
    if (!win) {
        fprintf(stderr, "Error: no se pudo crear la ventana X11/Win32.\n");
        return 1;
    }
    nui_wsi_set_min_window_size(win, 920, 620);
    nui_evt_set_wheel_mode(win, NUI_EVT_WHEEL_EVENTS);
    nui_wsi_set_timer(win, 1, 33);

    const char *ipa_font = find_ipa_font_static();
    char *sys_font = ipa_font ? NULL : nui_gfx_find_system_font(NUI_GFX_FONT_UI);
    const char *use_font = ipa_font ? ipa_font : sys_font;
    NuiFont *f_reg = use_font ? nui_gfx_load_font(use_font, 15.0f) : NULL;
    NuiFont *f_sml = use_font ? nui_gfx_load_font(use_font, 12.0f) : NULL;
    if (sys_font) nui_wsi_free(sys_font);

    NuiUiContext *ui = nui_ui_create(win, f_reg, f_sml);
    if (!ui) {
        fprintf(stderr, "Error: no se pudo inicializar NuiUiContext.\n");
        if (f_reg) nui_gfx_free_font(f_reg);
        if (f_sml) nui_gfx_free_font(f_sml);
        nui_wsi_destroy_window(win);
        return 1;
    }
    NuiUiTheme th = nui_ui_default_theme();
    th.bg = COL_BG_DEEP;
    th.panel = COL_BG_PANEL;
    th.panel_alt = COL_BG_ITEM;
    th.border = COL_BORDER;
    th.text = COL_TEXT;
    th.text_dim = COL_TEXT_DIM;
    th.accent = COL_ACCENT;
    th.accent_text = COL_BG_DEEP;
    th.success = COL_GREEN;
    th.danger = COL_RED;
    nui_ui_set_theme(ui, &th);

    AppState app;
    memset(&app, 0, sizeof(app));
    app.win = win;
    app.ui = ui;
    app.font_reg = f_reg;
    app.font_small = f_sml;
    app.player = audio_player_create();
    app.recorder = audio_recorder_create();
    app.phrase_eval = (PhraseEvalResult *)calloc(1, sizeof(PhraseEvalResult));
    app.rec_auto_2s = 0; /* Start/Stop manual by default */
    app.selected_word = -1;
    app.selected_sent = -1;
    app.split_pos = 340;
    app.show_spectrogram = 1;
    app.spec_s = -1.0;
    app.spec_e = -1.0;
    app.spec_max_f = -1.0;
    app.view_start = 0.0;
    app.view_end = 1.0;

    align_project_init(&app.proj);
    phon_profile_init_default(&app.profile);
    int loaded_saved_prof = (phon_profile_load_json(&app.profile, "speaker_profile.json") == 0);

    app.trans_buf = nui_gapbuf_create(1024);
    if (!app.trans_buf) {
        fprintf(stderr, "Error: sin memoria para NuiGapBuf.\n");
        audio_recorder_destroy(app.recorder);
        audio_player_destroy(app.player);
        nui_ui_destroy(ui);
        if (f_reg) nui_gfx_free_font(f_reg);
        if (f_sml) nui_gfx_free_font(f_sml);
        nui_wsi_destroy_window(win);
        return 1;
    }
    const char *sample = "papa pepe pipi popo pupu. nǚ hē shī xī. müde schön ich ach.";
    nui_gapbuf_set_text(app.trans_buf, sample, strlen(sample));
    align_sync_words(&app.proj, sample);
    snprintf(app.status_msg, sizeof(app.status_msg), "%s",
             loaded_saved_prof ? "Perfil cargado (speaker_profile.json)" : "Listo · C11 + libnativegui");

    if (argc > 1 && audio_load_file(argv[1], &app.audio) == 0) {
        on_audio_loaded(&app);
    }

    nui_wsi_show_window(win, 1);

    int was_playing = 0;
    int was_recording = 0;
    NuiEvent ev;
    while (nui_evt_wait(&ev)) {
        if (ev.type == NUI_EVT_TYPE_QUIT) break;
        nui_ui_handle_event(ui, &ev);
        handle_direct_events(&app, &ev);

        int now_playing = audio_player_is_playing(app.player);
        int now_recording = audio_recorder_is_recording(app.recorder);

        /* Auto-finalize recording when max duration (2s or 5s) elapses */
        if (was_recording && !now_recording) {
            finish_async_recording(&app);
        }

        /* Update real-time F0/Chao & F1-F3 tracker every ~66 ms while recording */
        if (ev.type == NUI_EVT_TYPE_TIMER && now_recording) {
            app.live_tick++;
            if ((app.live_tick & 1) == 0) {
                update_live_tracker(&app);
            }
        }

        int state_changed = (was_playing != now_playing) || (was_recording != now_recording);
        was_playing = now_playing;
        was_recording = now_recording;

        if (ev.type == NUI_EVT_TYPE_TIMER && !now_playing && !now_recording &&
            !state_changed && !nui_ui_text_focused(ui)) {
            continue;
        }

        int passes = 0;
        do {
            draw_frame(&app);
            passes++;
        } while (nui_ui_end(ui) && passes < 3);
        nui_wsi_present(win);
    }

    nui_gapbuf_destroy(app.trans_buf);
    dsp_spectrogram_free(&app.spec);
    free(app.phrase_eval);
    audio_recorder_destroy(app.recorder);
    audio_player_destroy(app.player);
    audio_free(&app.ref_synth);
    audio_free(&app.audio);
    nui_ui_destroy(ui);
    if (f_reg) nui_gfx_free_font(f_reg);
    if (f_sml) nui_gfx_free_font(f_sml);
    nui_wsi_destroy_window(win);
    return 0;
}
