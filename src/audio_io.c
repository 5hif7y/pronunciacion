#include "audio_io.h"

#include <math.h>
#include <portaudio.h>
#include <sndfile.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct AudioPlayer {
    PaStream *stream;
    const float *samples;
    size_t total_frames;
    int sample_rate;
    _Atomic size_t cursor;
    _Atomic size_t end_frame;
    _Atomic int playing;
    int pa_init;
};

struct AudioRecorder {
    PaStream *stream;
    float *samples;
    size_t capacity;
    int sample_rate;
    int channels;
    double max_sec;
    _Atomic size_t written;
    _Atomic int recording;
    _Atomic int level_x1000; /* peak level in [0..1000] */
    int pa_init;
};

int audio_load_file(const char *path, AudioBuffer *out) {
    if (!path || !out) return -1;

    SF_INFO info;
    memset(&info, 0, sizeof(info));
    SNDFILE *sf = sf_open(path, SFM_READ, &info);
    if (!sf) return -1;

    if (info.channels <= 0 || info.channels > 32 || info.samplerate <= 0) {
        sf_close(sf);
        return -1;
    }

    /* Streamed block read + stereo->mono downmix (avoids 2x-3x peak RAM & size_t overflow) */
    const size_t chunk_frames = 4096;
    float *chunk = (float *)malloc(chunk_frames * (size_t)info.channels * sizeof(float));
    if (!chunk) {
        sf_close(sf);
        return -1;
    }

    size_t cap = (info.frames > 0 && info.frames < (sf_count_t)(1ULL << 28))
                     ? (size_t)info.frames
                     : chunk_frames * 4;
    float *mono = (float *)malloc(cap * sizeof(float));
    if (!mono) {
        free(chunk);
        sf_close(sf);
        return -1;
    }

    size_t total_read = 0;
    for (;;) {
        sf_count_t got = sf_readf_float(sf, chunk, (sf_count_t)chunk_frames);
        if (got <= 0) break;
        if (total_read + (size_t)got > cap) {
            size_t new_cap = cap * 2;
            if (new_cap < total_read + (size_t)got) new_cap = total_read + (size_t)got;
            float *grown = (float *)realloc(mono, new_cap * sizeof(float));
            if (!grown) {
                free(mono);
                free(chunk);
                sf_close(sf);
                return -1;
            }
            mono = grown;
            cap = new_cap;
        }
        double inv_ch = 1.0 / (double)info.channels;
        for (sf_count_t i = 0; i < got; i++) {
            double sum = 0.0;
            for (int c = 0; c < info.channels; c++) {
                sum += (double)chunk[(size_t)i * (size_t)info.channels + (size_t)c];
            }
            mono[total_read + (size_t)i] = (float)(sum * inv_ch);
        }
        total_read += (size_t)got;
    }

    free(chunk);
    sf_close(sf);

    if (total_read == 0) {
        free(mono);
        return -1;
    }

    /* Commit only after full load succeeds (prevents leaving *out with NULL on failure) */
    audio_free(out);
    out->samples = mono;
    out->num_frames = total_read;
    out->sample_rate = info.samplerate;
    out->orig_channels = info.channels;
    out->duration = (double)total_read / (double)info.samplerate;

    strncpy(out->file_path, path, sizeof(out->file_path) - 1);
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *base = path;
    if (slash && bslash) base = (slash > bslash ? slash : bslash) + 1;
    else if (slash) base = slash + 1;
    else if (bslash) base = bslash + 1;
    strncpy(out->file_name, base, sizeof(out->file_name) - 1);
    return 0;
}

void audio_free(AudioBuffer *buf) {
    if (!buf) return;
    free(buf->samples);
    memset(buf, 0, sizeof(*buf));
}

int audio_export_wav_segment(const AudioBuffer *buf, double start_sec, double end_sec, const char *out_path) {
    if (!buf || !buf->samples || !out_path || buf->sample_rate <= 0) return -1;
    if (start_sec < 0.0) start_sec = 0.0;
    if (end_sec <= start_sec) return -1;
    size_t s = (size_t)floor(start_sec * (double)buf->sample_rate);
    size_t e = (size_t)ceil(end_sec * (double)buf->sample_rate);
    if (e > buf->num_frames) e = buf->num_frames;
    if (s >= e) return -1;

    SF_INFO info;
    memset(&info, 0, sizeof(info));
    info.samplerate = buf->sample_rate;
    info.channels = 1;
    info.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16;

    SNDFILE *sf = sf_open(out_path, SFM_WRITE, &info);
    if (!sf) return -1;
    sf_writef_float(sf, buf->samples + s, (sf_count_t)(e - s));
    sf_close(sf);
    return 0;
}

void audio_compute_peaks(const AudioBuffer *buf, float *out_peaks, int num_bins) {
    if (!buf || !buf->samples || !out_peaks || num_bins <= 0 || buf->num_frames == 0) return;
    double step = (double)buf->num_frames / (double)num_bins;
    for (int i = 0; i < num_bins; i++) {
        size_t s = (size_t)floor((double)i * step);
        size_t e = (size_t)ceil((double)(i + 1) * step);
        if (s >= buf->num_frames) s = buf->num_frames - 1;
        if (e <= s) e = s + 1;
        if (e > buf->num_frames) e = buf->num_frames;
        float mx = 0.0f;
        for (size_t j = s; j < e; j++) {
            float v = fabsf(buf->samples[j]);
            if (v > mx) mx = v;
        }
        out_peaks[i] = mx;
    }
}

static int pa_play_callback(const void *input, void *output, unsigned long frames,
                            const PaStreamCallbackTimeInfo *time_info,
                            PaStreamCallbackFlags status_flags, void *user_data) {
    (void)input; (void)time_info; (void)status_flags;
    AudioPlayer *p = (AudioPlayer *)user_data;
    float *out = (float *)output;

    if (!atomic_load(&p->playing) || !p->samples) {
        memset(out, 0, frames * sizeof(float));
        return paContinue;
    }

    size_t cur = atomic_load(&p->cursor);
    size_t end = atomic_load(&p->end_frame);
    for (unsigned long i = 0; i < frames; i++) {
        if (cur < end && cur < p->total_frames) {
            out[i] = p->samples[cur++];
        } else {
            out[i] = 0.0f;
            atomic_store(&p->playing, 0);
        }
    }
    atomic_store(&p->cursor, cur);
    return paContinue;
}

AudioPlayer *audio_player_create(void) {
    AudioPlayer *p = (AudioPlayer *)calloc(1, sizeof(AudioPlayer));
    if (!p) return NULL;
    if (Pa_Initialize() == paNoError) {
        p->pa_init = 1;
    }
    return p;
}

void audio_player_stop(AudioPlayer *p) {
    if (!p) return;
    atomic_store(&p->playing, 0);
    if (p->stream) {
        Pa_StopStream(p->stream);
        Pa_CloseStream(p->stream);
        p->stream = NULL;
    }
    p->samples = NULL;
    p->total_frames = 0;
}

void audio_player_destroy(AudioPlayer *p) {
    if (!p) return;
    audio_player_stop(p);
    if (p->pa_init) Pa_Terminate();
    free(p);
}

int audio_player_play(AudioPlayer *p, const AudioBuffer *buf, double start_sec, double end_sec) {
    if (!p || !p->pa_init || !buf || !buf->samples || buf->num_frames == 0 || buf->sample_rate <= 0)
        return -1;

    /* Always stop stream before swapping sample pointers to eliminate UAF / data races */
    if (p->stream) {
        atomic_store(&p->playing, 0);
        Pa_StopStream(p->stream);
        if (p->sample_rate != buf->sample_rate) {
            Pa_CloseStream(p->stream);
            p->stream = NULL;
        }
    }

    p->samples = buf->samples;
    p->total_frames = buf->num_frames;
    p->sample_rate = buf->sample_rate;

    if (start_sec < 0.0) start_sec = 0.0;
    size_t s = (size_t)floor(start_sec * (double)buf->sample_rate);
    size_t e = (end_sec > start_sec) ? (size_t)ceil(end_sec * (double)buf->sample_rate) : buf->num_frames;
    if (e > buf->num_frames) e = buf->num_frames;
    if (s >= e) s = 0;

    atomic_store(&p->cursor, s);
    atomic_store(&p->end_frame, e);
    atomic_store(&p->playing, 1);

    if (!p->stream) {
        PaError err = Pa_OpenDefaultStream(&p->stream, 0, 1, paFloat32,
                                           (double)buf->sample_rate, 256,
                                           pa_play_callback, p);
        if (err != paNoError) {
            p->stream = NULL;
            atomic_store(&p->playing, 0);
            return -1;
        }
    }

    if (Pa_StartStream(p->stream) != paNoError) {
        atomic_store(&p->playing, 0);
        return -1;
    }
    return 0;
}

void audio_player_pause(AudioPlayer *p) {
    if (!p) return;
    atomic_store(&p->playing, 0);
    if (p->stream && Pa_IsStreamActive(p->stream) == 1) {
        Pa_StopStream(p->stream);
    }
}

int audio_player_is_playing(AudioPlayer *p) {
    if (!p) return 0;
    return atomic_load(&p->playing);
}

double audio_player_get_pos(AudioPlayer *p) {
    if (!p || p->sample_rate <= 0) return 0.0;
    return (double)atomic_load(&p->cursor) / (double)p->sample_rate;
}

void audio_player_set_pos(AudioPlayer *p, double sec) {
    if (!p || p->sample_rate <= 0) return;
    if (sec < 0.0) sec = 0.0;
    size_t f = (size_t)floor(sec * (double)p->sample_rate);
    if (f > p->total_frames) f = p->total_frames;
    atomic_store(&p->cursor, f);
}

/* Try opening the default input device with preferred_sr -> device default -> 48k -> 44.1k,
 * and mono -> stereo (downmixed to mono on capture). */
static PaError open_input_stream_with_fallback(int preferred_sr, PaStreamCallback *cb, void *ud,
                                               PaStream **out_stream, int *out_sr, int *out_ch) {
    int rates[4];
    int n_rates = 0;
    rates[n_rates++] = preferred_sr > 0 ? preferred_sr : 16000;

    PaDeviceIndex def_in = Pa_GetDefaultInputDevice();
    if (def_in != paNoDevice) {
        const PaDeviceInfo *di = Pa_GetDeviceInfo(def_in);
        if (di && di->defaultSampleRate > 0.0) {
            int dsr = (int)round(di->defaultSampleRate);
            int dup = 0;
            for (int i = 0; i < n_rates; i++) if (rates[i] == dsr) dup = 1;
            if (!dup && n_rates < 4) rates[n_rates++] = dsr;
        }
    }
    int fallbacks[2] = { 48000, 44100 };
    for (int f = 0; f < 2; f++) {
        int dup = 0;
        for (int i = 0; i < n_rates; i++) if (rates[i] == fallbacks[f]) dup = 1;
        if (!dup && n_rates < 4) rates[n_rates++] = fallbacks[f];
    }

    int chs[2] = { 1, 2 };
    PaError last_err = paUnanticipatedHostError;
    for (int ci = 0; ci < 2; ci++) {
        for (int ri = 0; ri < n_rates; ri++) {
            PaStream *s = NULL;
            last_err = Pa_OpenDefaultStream(&s, chs[ci], 0, paFloat32,
                                            (double)rates[ri], 512, cb, ud);
            if (last_err == paNoError && s) {
                *out_stream = s;
                *out_sr = rates[ri];
                *out_ch = chs[ci];
                return paNoError;
            }
        }
    }
    return last_err;
}

int audio_record_mic(int preferred_sr, double duration_sec, AudioBuffer *out) {
    if (!out || preferred_sr <= 0 || duration_sec <= 0.1) return -1;
    if (Pa_Initialize() != paNoError) return -1;

    PaStream *stream = NULL;
    int actual_sr = preferred_sr;
    int actual_ch = 1;
    PaError err = open_input_stream_with_fallback(preferred_sr, NULL, NULL,
                                                  &stream, &actual_sr, &actual_ch);
    if (err != paNoError || !stream) {
        Pa_Terminate();
        return -1;
    }

    size_t total = (size_t)round((double)actual_sr * duration_sec);
    float *raw = (float *)calloc(total * (size_t)actual_ch, sizeof(float));
    float *mono = (float *)calloc(total, sizeof(float));
    if (!raw || !mono) {
        free(raw); free(mono);
        Pa_CloseStream(stream);
        Pa_Terminate();
        return -1;
    }

    err = Pa_StartStream(stream);
    if (err == paNoError) {
        err = Pa_ReadStream(stream, raw, (unsigned long)total);
    }
    Pa_StopStream(stream);
    Pa_CloseStream(stream);
    Pa_Terminate();

    if (err != paNoError && err != paInputOverflowed) {
        free(raw); free(mono);
        return -1;
    }

    if (actual_ch == 1) {
        memcpy(mono, raw, total * sizeof(float));
    } else {
        for (size_t i = 0; i < total; i++) {
            mono[i] = 0.5f * (raw[2 * i] + raw[2 * i + 1]);
        }
    }
    free(raw);

    audio_free(out);
    out->samples = mono;
    out->num_frames = total;
    out->sample_rate = actual_sr;
    out->orig_channels = actual_ch;
    out->duration = (double)total / (double)actual_sr;
    snprintf(out->file_name, sizeof(out->file_name), "mic_recording.wav");
    snprintf(out->file_path, sizeof(out->file_path), "mic_recording.wav");
    return 0;
}

static int pa_rec_callback(const void *input, void *output, unsigned long frames,
                           const PaStreamCallbackTimeInfo *time_info,
                           PaStreamCallbackFlags status_flags, void *user_data) {
    (void)output; (void)time_info; (void)status_flags;
    AudioRecorder *rec = (AudioRecorder *)user_data;
    if (!atomic_load(&rec->recording) || !input || !rec->samples) {
        return paComplete;
    }

    const float *in = (const float *)input;
    size_t w = atomic_load(&rec->written);
    float peak = 0.0f;
    for (unsigned long i = 0; i < frames; i++) {
        if (w >= rec->capacity) {
            atomic_store(&rec->recording, 0);
            atomic_store(&rec->written, w);
            return paComplete;
        }
        float v = (rec->channels == 1) ? in[i] : 0.5f * (in[2 * i] + in[2 * i + 1]);
        rec->samples[w++] = v;
        float av = fabsf(v);
        if (av > peak) peak = av;
    }
    atomic_store(&rec->written, w);
    int lvl = (int)roundf(peak * 1000.0f);
    if (lvl > 1000) lvl = 1000;
    atomic_store(&rec->level_x1000, lvl);
    return (w >= rec->capacity) ? paComplete : paContinue;
}

AudioRecorder *audio_recorder_create(void) {
    AudioRecorder *rec = (AudioRecorder *)calloc(1, sizeof(AudioRecorder));
    if (!rec) return NULL;
    if (Pa_Initialize() == paNoError) rec->pa_init = 1;
    return rec;
}

void audio_recorder_destroy(AudioRecorder *rec) {
    if (!rec) return;
    atomic_store(&rec->recording, 0);
    if (rec->stream) {
        Pa_StopStream(rec->stream);
        Pa_CloseStream(rec->stream);
        rec->stream = NULL;
    }
    free(rec->samples);
    if (rec->pa_init) Pa_Terminate();
    free(rec);
}

int audio_recorder_start(AudioRecorder *rec, int preferred_sr, double max_duration_sec) {
    if (!rec || !rec->pa_init || max_duration_sec <= 0.1) return -1;

    atomic_store(&rec->recording, 0);
    if (rec->stream) {
        Pa_StopStream(rec->stream);
        Pa_CloseStream(rec->stream);
        rec->stream = NULL;
    }
    free(rec->samples);
    rec->samples = NULL;

    PaStream *stream = NULL;
    int actual_sr = preferred_sr > 0 ? preferred_sr : 16000;
    int actual_ch = 1;
    PaError err = open_input_stream_with_fallback(actual_sr, pa_rec_callback, rec,
                                                  &stream, &actual_sr, &actual_ch);
    if (err != paNoError || !stream) return -1;

    size_t cap = (size_t)ceil((double)actual_sr * max_duration_sec);
    float *buf = (float *)calloc(cap, sizeof(float));
    if (!buf) {
        Pa_CloseStream(stream);
        return -1;
    }

    rec->stream = stream;
    rec->samples = buf;
    rec->capacity = cap;
    rec->sample_rate = actual_sr;
    rec->channels = actual_ch;
    rec->max_sec = max_duration_sec;
    atomic_store(&rec->written, 0);
    atomic_store(&rec->level_x1000, 0);
    atomic_store(&rec->recording, 1);

    if (Pa_StartStream(rec->stream) != paNoError) {
        atomic_store(&rec->recording, 0);
        Pa_CloseStream(rec->stream);
        rec->stream = NULL;
        free(rec->samples);
        rec->samples = NULL;
        return -1;
    }
    return 0;
}

int audio_recorder_is_recording(const AudioRecorder *rec) {
    if (!rec) return 0;
    return atomic_load(&rec->recording);
}

double audio_recorder_get_elapsed_sec(const AudioRecorder *rec) {
    if (!rec || rec->sample_rate <= 0) return 0.0;
    return (double)atomic_load(&rec->written) / (double)rec->sample_rate;
}

double audio_recorder_get_max_sec(const AudioRecorder *rec) {
    return rec ? rec->max_sec : 0.0;
}

float audio_recorder_get_level(const AudioRecorder *rec) {
    if (!rec) return 0.0f;
    return (float)atomic_load(&rec->level_x1000) / 1000.0f;
}

size_t audio_recorder_peek_recent(const AudioRecorder *rec, float *out_buf, size_t max_frames, int *out_sr) {
    if (out_sr) *out_sr = 0;
    if (!rec || !out_buf || max_frames == 0 || !rec->samples || rec->sample_rate <= 0) return 0;
    if (!atomic_load(&rec->recording)) return 0;
    size_t w = atomic_load(&rec->written);
    if (w == 0) return 0;
    if (w > rec->capacity) w = rec->capacity;
    size_t n = (w < max_frames) ? w : max_frames;
    memcpy(out_buf, rec->samples + (w - n), n * sizeof(float));
    if (out_sr) *out_sr = rec->sample_rate;
    return n;
}

int audio_recorder_stop_and_take(AudioRecorder *rec, AudioBuffer *out) {
    if (!rec || !out) return -1;
    atomic_store(&rec->recording, 0);
    if (rec->stream) {
        Pa_StopStream(rec->stream);
        Pa_CloseStream(rec->stream);
        rec->stream = NULL;
    }

    size_t n = atomic_load(&rec->written);
    if (!rec->samples || n < 64) {
        free(rec->samples);
        rec->samples = NULL;
        return -1;
    }

    audio_free(out);
    out->samples = rec->samples;
    out->num_frames = n;
    out->sample_rate = rec->sample_rate;
    out->orig_channels = rec->channels;
    out->duration = (double)n / (double)rec->sample_rate;
    snprintf(out->file_name, sizeof(out->file_name), "mic_recording.wav");
    snprintf(out->file_path, sizeof(out->file_path), "mic_recording.wav");

    rec->samples = NULL;
    rec->capacity = 0;
    atomic_store(&rec->written, 0);
    atomic_store(&rec->level_x1000, 0);
    return 0;
}
