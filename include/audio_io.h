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

/* Load any audio file supported by libsndfile (WAV, FLAC, OGG, AIFF, etc.) */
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
int audio_player_is_playing(AudioPlayer *player);
double audio_player_get_pos(AudioPlayer *player);
void audio_player_set_pos(AudioPlayer *player, double sec);

/* Synchronous microphone recording (duration_sec at sample_rate, mono) */
int audio_record_mic(int sample_rate, double duration_sec, AudioBuffer *out);

#ifdef __cplusplus
}
#endif

#endif /* PRON_AUDIO_IO_H */
