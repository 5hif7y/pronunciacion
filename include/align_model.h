#ifndef PRON_ALIGN_MODEL_H
#define PRON_ALIGN_MODEL_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ALIGN_MAX_TEXT 64
#define ALIGN_MAX_GROUPS 32
#define ALIGN_MAX_WORDS 512
#define ALIGN_MAX_SENTS 128

typedef struct {
    char graphemes[ALIGN_MAX_TEXT];
    char ipa[ALIGN_MAX_TEXT];
} IpaGroup;

typedef struct {
    int id;
    char text[ALIGN_MAX_TEXT];
    char ipa[ALIGN_MAX_TEXT];
    int has_time;
    double start_time;
    double end_time;
    IpaGroup groups[ALIGN_MAX_GROUPS];
    int group_count;
} AlignWord;

typedef struct {
    int id;
    int word_start;
    int word_end; /* inclusive */
    char text[512];
    int has_time;
    double start_time;
    double end_time;
} AlignSentence;

typedef struct {
    char file_name[256];
    double duration;
    int sample_rate;
    char transcription[8192];

    AlignWord words[ALIGN_MAX_WORDS];
    int word_count;

    int sentence_breaks[ALIGN_MAX_WORDS]; /* 1 if word i starts a new sentence */
    int user_edited_breaks;

    AlignSentence sentences[ALIGN_MAX_SENTS];
    int sentence_count;
} AlignProject;

void align_project_init(AlignProject *proj);
void align_sync_words(AlignProject *proj, const char *raw_text);
void align_derive_sentences(AlignProject *proj);
void align_toggle_break(AlignProject *proj, int word_idx);
void align_redetect_breaks(AlignProject *proj);

void align_merge_ipa_groups(AlignProject *proj, int word_idx, int group_idx);
void align_split_ipa_group(AlignProject *proj, int word_idx, int group_idx, int byte_pos);

/* Export/Import ALIGN-compatible JSON */
int align_export_json(const AlignProject *proj, const char *path);
int align_import_json(AlignProject *proj, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* PRON_ALIGN_MODEL_H */
