#include "align_model.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int utf8_char_len(unsigned char c) {
    if ((c & 0x80) == 0) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

static void init_word_groups(AlignWord *w) {
    w->group_count = 0;
    const char *p = w->text;
    while (*p && w->group_count < ALIGN_MAX_GROUPS) {
        int clen = utf8_char_len((unsigned char)*p);
        int i = 0;
        for (; i < clen && p[i] && i < ALIGN_MAX_TEXT - 1; i++) {
            w->groups[w->group_count].graphemes[i] = p[i];
        }
        w->groups[w->group_count].graphemes[i] = '\0';
        w->groups[w->group_count].ipa[0] = '\0';
        w->group_count++;
        p += i;
    }
}

void align_project_init(AlignProject *proj) {
    if (!proj) return;
    memset(proj, 0, sizeof(*proj));
    proj->sentence_breaks[0] = 1;
}

static void auto_detect_breaks(AlignProject *proj, const char *raw_text) {
    memset(proj->sentence_breaks, 0, sizeof(proj->sentence_breaks));
    if (proj->word_count == 0) return;
    proj->sentence_breaks[0] = 1;

    const char *cursor = raw_text;
    for (int i = 0; i < proj->word_count - 1; i++) {
        const char *w = proj->words[i].text;
        const char *found = strstr(cursor, w);
        const char *after = found ? (found + strlen(w)) : cursor;
        cursor = after;

        const char *next_w = proj->words[i + 1].text;
        const char *next_found = strstr(after, next_w);
        int has_nl = 0;
        if (next_found) {
            for (const char *q = after; q < next_found; q++) {
                if (*q == '\n') { has_nl = 1; break; }
            }
        }

        size_t len = strlen(w);
        char last = len > 0 ? w[len - 1] : '\0';
        int end_punct = (last == '.' || last == '!' || last == '?' || last == ';');
        if (end_punct || has_nl) {
            proj->sentence_breaks[i + 1] = 1;
        }
    }
}

void align_sync_words(AlignProject *proj, const char *raw_text) {
    if (!proj || !raw_text) return;

    /* Heap-allocated to avoid ~2.18 MB stack overflow (especially on Windows 1 MB stack) */
    AlignWord *prev = (AlignWord *)calloc(ALIGN_MAX_WORDS, sizeof(AlignWord));
    if (!prev) return;
    int prev_count = proj->word_count;
    memcpy(prev, proj->words, (size_t)prev_count * sizeof(AlignWord));

    strncpy(proj->transcription, raw_text, sizeof(proj->transcription) - 1);
    proj->transcription[sizeof(proj->transcription) - 1] = '\0';

    proj->word_count = 0;
    const char *p = raw_text;
    while (*p && proj->word_count < ALIGN_MAX_WORDS) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        size_t len = (size_t)(p - start);
        if (len >= ALIGN_MAX_TEXT) len = ALIGN_MAX_TEXT - 1;

        int idx = proj->word_count;
        AlignWord *w = &proj->words[idx];
        memset(w, 0, sizeof(*w));
        w->id = idx;
        memcpy(w->text, start, len);
        w->text[len] = '\0';

        if (idx < prev_count && strcmp(prev[idx].text, w->text) == 0) {
            *w = prev[idx];
            w->id = idx;
        } else {
            init_word_groups(w);
        }
        proj->word_count++;
    }

    if (!proj->user_edited_breaks || prev_count == 0) {
        auto_detect_breaks(proj, raw_text);
    } else {
        proj->sentence_breaks[0] = 1;
        for (int i = proj->word_count; i < ALIGN_MAX_WORDS; i++) {
            proj->sentence_breaks[i] = 0;
        }
    }
    align_derive_sentences(proj);
    free(prev);
}

void align_derive_sentences(AlignProject *proj) {
    if (!proj) return;
    if (proj->word_count == 0) {
        proj->sentence_count = 0;
        return;
    }

    AlignSentence prev[ALIGN_MAX_SENTS];
    int prev_count = proj->sentence_count;
    memcpy(prev, proj->sentences, (size_t)prev_count * sizeof(AlignSentence));

    proj->sentence_breaks[0] = 1;
    proj->sentence_count = 0;

    int i = 0;
    while (i < proj->word_count && proj->sentence_count < ALIGN_MAX_SENTS) {
        int start = i;
        int end = start;
        while (end + 1 < proj->word_count && !proj->sentence_breaks[end + 1]) {
            end++;
        }

        AlignSentence *s = &proj->sentences[proj->sentence_count];
        memset(s, 0, sizeof(*s));
        s->id = proj->sentence_count;
        s->word_start = start;
        s->word_end = end;

        size_t pos = 0;
        for (int w = start; w <= end && pos + 1 < sizeof(s->text); w++) {
            int written = snprintf(s->text + pos, sizeof(s->text) - pos,
                                   "%s%s", (w > start ? " " : ""), proj->words[w].text);
            if (written > 0) {
                if (pos + (size_t)written < sizeof(s->text)) pos += (size_t)written;
                else pos = sizeof(s->text) - 1;
            }
        }

        for (int k = 0; k < prev_count; k++) {
            if (prev[k].word_start == start && prev[k].word_end == end) {
                s->has_time = prev[k].has_time;
                s->start_time = prev[k].start_time;
                s->end_time = prev[k].end_time;
                break;
            }
        }

        proj->sentence_count++;
        i = end + 1;
    }
}

void align_toggle_break(AlignProject *proj, int word_idx) {
    if (!proj || word_idx <= 0 || word_idx >= proj->word_count) return;
    proj->sentence_breaks[word_idx] = !proj->sentence_breaks[word_idx];
    proj->user_edited_breaks = 1;
    align_derive_sentences(proj);
}

void align_redetect_breaks(AlignProject *proj) {
    if (!proj) return;
    proj->user_edited_breaks = 0;
    auto_detect_breaks(proj, proj->transcription);
    align_derive_sentences(proj);
}

void align_merge_ipa_groups(AlignProject *proj, int word_idx, int group_idx) {
    if (!proj || word_idx < 0 || word_idx >= proj->word_count) return;
    AlignWord *w = &proj->words[word_idx];
    if (group_idx < 0 || group_idx >= w->group_count - 1) return;

    char tmp_g[ALIGN_MAX_TEXT * 2], tmp_i[ALIGN_MAX_TEXT * 2];
    snprintf(tmp_g, sizeof(tmp_g), "%s%s", w->groups[group_idx].graphemes, w->groups[group_idx + 1].graphemes);
    snprintf(tmp_i, sizeof(tmp_i), "%s%s", w->groups[group_idx].ipa, w->groups[group_idx + 1].ipa);
    memcpy(w->groups[group_idx].graphemes, tmp_g, ALIGN_MAX_TEXT - 1);
    w->groups[group_idx].graphemes[ALIGN_MAX_TEXT - 1] = '\0';
    memcpy(w->groups[group_idx].ipa, tmp_i, ALIGN_MAX_TEXT - 1);
    w->groups[group_idx].ipa[ALIGN_MAX_TEXT - 1] = '\0';

    for (int i = group_idx + 1; i < w->group_count - 1; i++) {
        w->groups[i] = w->groups[i + 1];
    }
    w->group_count--;
}

void align_split_ipa_group(AlignProject *proj, int word_idx, int group_idx, int byte_pos) {
    if (!proj || word_idx < 0 || word_idx >= proj->word_count) return;
    AlignWord *w = &proj->words[word_idx];
    if (group_idx < 0 || group_idx >= w->group_count || w->group_count >= ALIGN_MAX_GROUPS) return;

    const char *g = w->groups[group_idx].graphemes;
    size_t len = strlen(g);
    if (byte_pos <= 0 || (size_t)byte_pos >= len) return;

    /* Advance byte_pos to the next valid UTF-8 codepoint boundary (avoid splitting multibyte chars) */
    size_t split_at = (size_t)byte_pos;
    while (split_at < len && (((unsigned char)g[split_at] & 0xC0u) == 0x80u)) {
        split_at++;
    }
    if (split_at >= len) return;

    for (int i = w->group_count; i > group_idx + 1; i--) {
        w->groups[i] = w->groups[i - 1];
    }
    w->group_count++;

    strncpy(w->groups[group_idx + 1].graphemes, w->groups[group_idx].graphemes + split_at,
            ALIGN_MAX_TEXT - 1);
    w->groups[group_idx + 1].graphemes[ALIGN_MAX_TEXT - 1] = '\0';
    w->groups[group_idx + 1].ipa[0] = '\0';
    w->groups[group_idx].graphemes[split_at] = '\0';
}

static void write_json_str(FILE *f, const char *s) {
    fputc('"', f);
    for (const char *p = s; *p; p++) {
        if (*p == '"') fputs("\\\"", f);
        else if (*p == '\\') fputs("\\\\", f);
        else if (*p == '\n') fputs("\\n", f);
        else if (*p == '\r') fputs("\\r", f);
        else if (*p == '\t') fputs("\\t", f);
        else fputc(*p, f);
    }
    fputc('"', f);
}

int align_export_json(const AlignProject *proj, const char *path) {
    if (!proj || !path) return -1;
    FILE *f = fopen(path, "w");
    if (!f) return -1;

    fprintf(f, "{\n  \"fileName\": ");
    write_json_str(f, proj->file_name);
    fprintf(f, ",\n  \"duration\": %.6f,\n  \"sampleRate\": %d,\n  \"transcription\": ",
            proj->duration, proj->sample_rate);
    write_json_str(f, proj->transcription);

    fprintf(f, ",\n  \"sentenceBreaks\": [");
    int first_b = 1;
    for (int i = 0; i < proj->word_count; i++) {
        if (proj->sentence_breaks[i]) {
            fprintf(f, "%s%d", first_b ? "" : ", ", i);
            first_b = 0;
        }
    }
    fprintf(f, "],\n  \"words\": [\n");
    for (int i = 0; i < proj->word_count; i++) {
        const AlignWord *w = &proj->words[i];
        fprintf(f, "    {\n      \"text\": ");
        write_json_str(f, w->text);
        fprintf(f, ",\n      \"ipa\": ");
        write_json_str(f, w->ipa);
        if (w->has_time) {
            fprintf(f, ",\n      \"startTime\": %.6f,\n      \"endTime\": %.6f",
                    w->start_time, w->end_time);
        } else {
            fprintf(f, ",\n      \"startTime\": null,\n      \"endTime\": null");
        }
        fprintf(f, ",\n      \"ipaAlignment\": [");
        for (int g = 0; g < w->group_count; g++) {
            fprintf(f, "%s{\"graphemes\": ", g > 0 ? ", " : "");
            write_json_str(f, w->groups[g].graphemes);
            fprintf(f, ", \"ipa\": ");
            write_json_str(f, w->groups[g].ipa);
            fprintf(f, "}");
        }
        fprintf(f, "]\n    }%s\n", (i + 1 < proj->word_count) ? "," : "");
    }
    fprintf(f, "  ],\n  \"sentences\": [\n");
    for (int i = 0; i < proj->sentence_count; i++) {
        const AlignSentence *s = &proj->sentences[i];
        fprintf(f, "    {\n      \"id\": %d,\n      \"wordStart\": %d,\n      \"wordEnd\": %d,\n      \"text\": ",
                s->id, s->word_start, s->word_end);
        write_json_str(f, s->text);
        if (s->has_time) {
            fprintf(f, ",\n      \"startTime\": %.6f,\n      \"endTime\": %.6f\n    }%s\n",
                    s->start_time, s->end_time, (i + 1 < proj->sentence_count) ? "," : "");
        } else {
            fprintf(f, ",\n      \"startTime\": null,\n      \"endTime\": null\n    }%s\n",
                    (i + 1 < proj->sentence_count) ? "," : "");
        }
    }
    fprintf(f, "  ]\n}\n");
    fclose(f);
    return 0;
}

/* Minimal JSON string value extractor for ALIGN JSON import */
static int extract_json_string(const char *src, const char *key, char *out, size_t out_cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(src, pat);
    if (!p) return 0;
    p = strchr(p + strlen(pat), ':');
    if (!p) return 0;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '"') return 0;
    p++;
    size_t n = 0;
    while (*p && *p != '"' && n + 1 < out_cap) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') out[n++] = '\n';
            else if (*p == 't') out[n++] = '\t';
            else out[n++] = *p;
        } else {
            out[n++] = *p;
        }
        p++;
    }
    out[n] = '\0';
    return 1;
}

int align_import_json(AlignProject *proj, const char *path) {
    if (!proj || !path) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return -1; }

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return -1; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    buf[rd] = '\0';
    fclose(f);

    char trans[8192] = "";
    if (extract_json_string(buf, "transcription", trans, sizeof(trans))) {
        align_sync_words(proj, trans);
    }
    extract_json_string(buf, "fileName", proj->file_name, sizeof(proj->file_name));

    /* Parse word-level times & IPA if present */
    const char *wsec = strstr(buf, "\"words\"");
    if (wsec) {
        const char *p = wsec;
        for (int i = 0; i < proj->word_count; i++) {
            const char *obj = strstr(p, "\"text\"");
            if (!obj) break;
            const char *next_obj = strstr(obj + 6, "\"text\"");
            char ipa_buf[ALIGN_MAX_TEXT] = "";
            if (extract_json_string(obj, "ipa", ipa_buf, sizeof(ipa_buf))) {
                const char *ipa_pos = strstr(obj, "\"ipa\"");
                if (!next_obj || (ipa_pos && ipa_pos < next_obj)) {
                    snprintf(proj->words[i].ipa, ALIGN_MAX_TEXT, "%s", ipa_buf);
                }
            }
            const char *st = strstr(obj, "\"startTime\"");
            const char *et = strstr(obj, "\"endTime\"");
            if (st && et && (!next_obj || (st < next_obj && et < next_obj))) {
                double s_val = 0.0, e_val = 0.0;
                if (sscanf(st + 11, " : %lf", &s_val) == 1 &&
                    sscanf(et + 9, " : %lf", &e_val) == 1) {
                    proj->words[i].has_time = 1;
                    proj->words[i].start_time = s_val;
                    proj->words[i].end_time = e_val;
                }
            }
            p = obj + 6;
        }
    }

    free(buf);
    return 0;
}
