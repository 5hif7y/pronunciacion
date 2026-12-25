#ifndef PRON_SYNTH_H
#define PRON_SYNTH_H

#include "audio_io.h"
#include "phonetics.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Synthesize a speaker-adapted L2 reference audio clip using a pure-C11 Klatt (1980)
 * cascade/parallel formant synthesizer (JASA 67(3), 971-995):
 * - Vowels & Diphthongs: 5-resonator cascade (R5..R1) scaled by profile->alpha_nearey,
 *   glottal source (RGP + RGZ) with fractional-phase accumulator & radiation diff.
 * - Mandarin Tones: vowel /a/ carrier with smooth Chao [1..5] F0(t) trajectory mapped
 *   to the speaker's [f0_min_hz, f0_max_hz] range.
 * - Fricatives: parallel noise branch (R2'..R6' + bypass) scaled by profile->beta_sibilant,
 *   differentiating obstacle sibilants vs palatal/velar wall sources (Halle & Stevens 1997; Shadle 1991).
 * - Stops: brief burst + aspiration noise (VOT mid-range) + carrier vowel /a/.
 *
 * Returns 0 on success (caller owns out_buf and must free with audio_free), -1 on error. */
int synth_target_reference(const SpeakerProfile *profile,
                           const L2TargetNorm *target,
                           int sample_rate,
                           AudioBuffer *out_buf);

#ifdef __cplusplus
}
#endif

#endif /* PRON_SYNTH_H */
