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

int audio_load_file(const char *path, AudioBuffer *out) {
    if (!path || !out) return -1;
    audio_free(out);

    SF_INFO info;
    memset(&info, 0, sizeof(info));
    SNDFILE *sf = sf_open(path, SFM_READ, &info);
    if (!sf) return -1;

    if (info.frames <= 0 || info.channels <= 0 || info.samplerate <= 0) {
        sf_close(sf);
        return -1;
    }

    size_t n_frames = (size_t)info.frames;
    float *raw = (float *)malloc(n_frames * (size_t)info.channels * sizeof(float));
    float *mono = (float *)malloc(n_frames * sizeof(float));
    if (!raw || !mono) {
        free(raw); free(mono);
        sf_close(sf);
        return -1;
    }

    sf_count_t read_frames = sf_readf_float(sf, raw, info.frames);
    sf_close(sf);

    if (read_frames <= 0) {
        free(raw); free(mono);
        return -1;
    }

    for (size_t i = 0; i < (size_t)read_frames; i++) {
        double sum = 0.0;
        for (int c = 0; c < info.channels; c++) {
            sum += (double)raw[i * (size_t)info.channels + (size_t)c];
        }
        mono[i] = (float)(sum / (double)info.channels);
    }
    free(raw);

    out->samples = mono;
    out->num_frames = (size_t)read_frames;
    out->sample_rate = info.samplerate;
    out->orig_channels = info.channels;
    out->duration = (double)read_frames / (double)info.samplerate;

    strncpy(out->file_path, path, sizeof(out->file_path) - 1);
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *base = slash > bslash ? slash + 1 : (bslash ? bslash + 1 : path);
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
    if (!buf || !buf->samples || !out_peaks || num_bins <= 0) return;
    size_t bin = buf->num_frames / (size_t)num_bins;
    if (bin < 1) bin = 1;
    for (int i = 0; i < num_bins; i++) {
        size_t s = (size_t)i * bin;
        size_t e = s + bin;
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

void audio_player_destroy(AudioPlayer *p) {
    if (!p) return;
    if (p->stream) {
        Pa_StopStream(p->stream);
        Pa_CloseStream(p->stream);
    }
    if (p->pa_init) Pa_Terminate();
    free(p);
}

int audio_player_play(AudioPlayer *p, const AudioBuffer *buf, double start_sec, double end_sec) {
    if (!p || !p->pa_init || !buf || !buf->samples) return -1;

    if (p->stream && p->sample_rate != buf->sample_rate) {
        Pa_StopStream(p->stream);
        Pa_CloseStream(p->stream);
        p->stream = NULL;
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
        Pa_StartStream(p->stream);
    }
    return 0;
}

void audio_player_pause(AudioPlayer *p) {
    if (!p) return;
    atomic_store(&p->playing, 0);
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

int audio_record_mic(int sample_rate, double duration_sec, AudioBuffer *out) {
    if (!out || sample_rate <= 0 || duration_sec <= 0.1) return -1;
    audio_free(out);

    size_t total = (size_t)round((double)sample_rate * duration_sec);
    float *buf = (float *)calloc(total, sizeof(float));
    if (!buf) return -1;

    PaStream *stream = NULL;
    PaError err = Pa_OpenDefaultStream(&stream, 1, 0, paFloat32,
                                       (double)sample_rate, 512, NULL, NULL);
    if (err != paNoError) {
        free(buf);
        return -1;
    }
    Pa_StartStream(stream);
    err = Pa_ReadStream(stream, buf, (unsigned long)total);
    Pa_StopStream(stream);
    Pa_CloseStream(stream);

    if (err != paNoError && err != paInputOverflowed) {
        free(buf);
        return -1;
    }

    out->samples = buf;
    out->num_frames = total;
    out->sample_rate = sample_rate;
    out->orig_channels = 1;
    out->duration = (double)total / (double)sample_rate;
    snprintf(out->file_name, sizeof(out->file_name), "mic_recording.wav");
    snprintf(out->file_path, sizeof(out->file_path), "mic_recording.wav");
    return 0;
}
