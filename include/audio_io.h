#ifndef PRON_AUDIO_IO_H
#define PRON_AUDIO_IO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float *samples;     /* mono interleaved downmix in [-1, 1] */
    size_t num_frames;
    int sample_rate;
    int orig_channels;
    double duration;
    char file_path[512];
    char file_name[256];
} AudioBuffer;

typedef struct AudioPlayer AudioPlayer;
typedef struct AudioRecorder AudioRecorder;

/* Load any audio file supported by libsndfile (WAV, FLAC, OGG, AIFF, etc.).
 * Leaves *out untouched on failure. */
int audio_load_file(const char *path, AudioBuffer *out);
void audio_free(AudioBuffer *buf);

/* Export a segment [start_sec, end_sec] as 16-bit PCM WAV */
int audio_export_wav_segment(const AudioBuffer *buf, double start_sec, double end_sec, const char *out_path);

/* Compute waveform peak envelope into out_peaks[0..num_bins-1] */
void audio_compute_peaks(const AudioBuffer *buf, float *out_peaks, int num_bins);

/* Real-time playback via PortAudio */
AudioPlayer *audio_player_create(void);
void audio_player_destroy(AudioPlayer *player);
int audio_player_play(AudioPlayer *player, const AudioBuffer *buf, double start_sec, double end_sec);
void audio_player_pause(AudioPlayer *player);
void audio_player_stop(AudioPlayer *player); /* Stops stream & detaches buffer pointer safely */
int audio_player_is_playing(AudioPlayer *player);
double audio_player_get_pos(AudioPlayer *player);
void audio_player_set_pos(AudioPlayer *player, double sec);

/* Synchronous microphone recording (with automatic sample-rate / channel fallback) */
int audio_record_mic(int preferred_sr, double duration_sec, AudioBuffer *out);

/* Non-blocking microphone recording via PortAudio callback */
AudioRecorder *audio_recorder_create(void);
void audio_recorder_destroy(AudioRecorder *rec);
int audio_recorder_start(AudioRecorder *rec, int preferred_sr, double max_duration_sec);
int audio_recorder_is_recording(const AudioRecorder *rec);
double audio_recorder_get_elapsed_sec(const AudioRecorder *rec);
double audio_recorder_get_max_sec(const AudioRecorder *rec);
float audio_recorder_get_level(const AudioRecorder *rec);
/* Lock-free peek of the most recent mono samples while recording (returns frames copied). */
size_t audio_recorder_peek_recent(const AudioRecorder *rec, float *out_buf, size_t max_frames, int *out_sr);
/* Stops recording and transfers captured mono samples into *out (leaves *out untouched on failure). */
int audio_recorder_stop_and_take(AudioRecorder *rec, AudioBuffer *out);

#ifdef __cplusplus
}
#endif

#endif /* PRON_AUDIO_IO_H */
