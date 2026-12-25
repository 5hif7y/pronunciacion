# Auditoría Integral del Proyecto `5hif7y/pronunciacion`

Consolidación de **dos pasadas de auditoría** (revisión de seguridad C11/concurrencia/UX/documentación + auditoría profunda numérica/algorítmica/libnativegui/PortAudio + pruebas adversariales dinámicas bajo `ASan + UBSan` y compilación con `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Wfloat-equal -Wnull-dereference -Wformat=2 -Wstrict-prototypes`).

- **Base auditada:** 5,894 líneas de C11 puro (`include/*.h`, `src/*.c`, `tests/*.c`), `CMakeLists.txt`, `third_party/libnativegui` (integración), `README.md` y `docs/`.
- **Chequeo dinámico base:** `test_pron_core` bajo `ASan + UBSan + -Wshadow` pasa con **0 warnings, 0 leaks, 0 errores de memoria/UB**. Con flags ultra-estrictos aparecen solo 4 avisos de `-Wfloat-equal` en `src/dsp.c:1046-1048`.
- **Verificaciones limpias confirmadas:**
  - `dsp_burg_lpc()` (`src/dsp.c:364-420`) coincide exactamente en índices y signos con Marple / Praat `NUMburg`.
  - El bucle multi-pass de `libnativegui` (`nui_ui_end()`) limpia eventos de entrada al final del pass 1, por lo que ningún botón dispara efectos secundarios dos veces.
  - `pa_play_callback()` siempre retorna `paContinue` (no sufre el bloqueo clásico de `paComplete`).
  - `nui_ui_text_focused()` bloquea correctamente los atajos globales al escribir en `trans_area` o `ipa_in`.

---

## Resumen Ejecutivo

| Severidad | Total | Categorías afectadas |
|---|---:|---|
| **CRÍTICO** | **6** | Concurrencia/UAF PortAudio, estado `has_audio` corrupto, stack overflow 2.18 MB, Viterbi CTC, HNR=-26/-42 dB en Klatt (`synth.c`), solapamiento 40/240 vocales alemanas + `/i/` española aprobando `/y/` mandarín. |
| **ALTO** | **13** | Fallback de fuentes inoperante con FreeType (tofu `□` en IPA), timer salta fin de reproducción, `audio_record_mic` falla a 16 kHz en mics Linux, `Pa_Initialize` sin balancear, `f2_onset_hz` desfasado, VOT ciego a $F_0 < 100\text{ Hz}$, `min_f0=75` pisando Tono 3 *creaky*, `NaN` evade filtros LPC + silencio blanco en espectrograma, corrupción UTF-8 en `align_split_ipa_group`, sesgo favorable al perder $F_3$, promedio incremental corrupto en `l1_f4`, `rgz` +26 dB / salto +8.9 dB en Klatt, clipping `920×620` + UI bloqueante + JSON sin flags + portabilidad `CMakeLists.txt`. |
| **MEDIO** | **11** | Aliasing en `resample_for_formants`, `OctaveJumpCost` sin escalar por `0.01/dt`, `lag/n` vs `lag/(n-1)` en Boersma, código sin cablear (`dsp_stop_burst_moments`, `dsp_spectral_moments_bark`, `ctc_forced_align`), brechas científicas en fricativas/duración/tonos, cursor desincronizado tras Klatt, RAM pico en `audio_load_file`, espectrograma sin mouse, exportación WAV sin sanitizar, documentación desactualizada. |
| **BAJO** | **7** | `audio_compute_peaks` en audios < 0.25 s, `next_pow2` overflow, ID inestable `"Play"/"Pausa"`, `orig_channels=0` en Klatt, `align_import_json` parcial/frágil, rutas absolutas en `docs/`, validaciones `NULL` en `main()`. |

---

## 1. Hallazgos CRÍTICOS

### [C1] Use-After-Free y Data Race / Heap Over-Read en `AudioPlayer` + PortAudio
- **Archivos:** [src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L11-L20), [src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L120-L190), [src/synth.c](file:///home/shifty/DEV/pronunciacion/src/synth.c#L95), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L886-L896), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1113-L1121), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1243).
- **Problema:** `AudioPlayer` almacena el puntero crudo `p->samples = buf->samples` y el hilo RT de PortAudio (`pa_play_callback`) lo lee continuamente. Al pulsar *Abrir Audio*, *Rec 3s*, *Grabar y Evaluar*, *Grabar y Capturar* o pulsar *Escuchar Obj.* dos veces rápido, `audio_free()` libera `samples` mientras PortAudio lo está leyendo. Además, `audio_player_play()` sobrescribe `p->samples` y `p->total_frames` sin detener el stream ni sincronizar antes de actualizar `cursor`/`end_frame` (heap over-read al pasar de un audio largo a `ref_synth` de 0.4 s).

### [C2] Estado `has_audio = 1` con `audio.samples == NULL` tras fallo de carga/grabación
- **Archivos:** [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L886-L896), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1121-L1138), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1243-L1250), [src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L24), [src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L227).
- **Problema:** `audio_load_file()` y `audio_record_mic()` llaman `audio_free(out)` al principio. Si fallan cuando ya había un audio cargado, `app->audio.samples` queda en `NULL` pero `app->has_audio` sigue en `1` y `app->has_analysis`/`app->spec` no se limpian.

### [C3] Stack Overflow (~2.18 MB en stack) en `align_sync_words()`
- **Archivo:** [src/align_model.c](file:///home/shifty/DEV/pronunciacion/src/align_model.c#L72).
- **Problema:** `AlignWord prev[ALIGN_MAX_WORDS]` (`512 × ~4,256 B ≈ 2.18 MB`) se reserva en el stack en cada edición de texto (crash inmediato en Windows donde el stack por defecto es 1 MB).

### [C4] Bugs de memoria y desempate Viterbi en `ctc_forced_align()`
- **Archivo:** [src/ctc_align.c](file:///home/shifty/DEV/pronunciacion/src/ctc_align.c#L18-L23), [src/ctc_align.c](file:///home/shifty/DEV/pronunciacion/src/ctc_align.c#L97-L119), [src/ctc_align.c](file:///home/shifty/DEV/pronunciacion/src/ctc_align.c#L145).
- **Problema:**
  1. Sin validación de rango `0 <= blank < V` ni `0 <= targets[i] < V` (lectura OOB en `log_probs`).
  2. Desempate roto en L97–102: si `x1 == x2 > x0` (frecuente con `x0 == -INFINITY`), ambas ramas `>` fallan y elige `x0 = -INFINITY`.
  3. Underflow de `size_t` en backtracking (L119) si `ltr_idx < bp_offset[t - 1]`.

### [C5] Sintetizador Klatt (`src/synth.c`): HNR de -26 a -42 dB (vocales salen como susurro puro)
- **Archivo:** [src/synth.c](file:///home/shifty/DEV/pronunciacion/src/synth.c#L213-L222), [src/synth.c](file:///home/shifty/DEV/pronunciacion/src/synth.c#L288-L307).
- **Problema (verificado empíricamente y analíticamente):** La ganancia de `rgp(0, 100)` (`a = (1-r)^2 ≈ 3.78e-4` a 16 kHz) combinada con la primera diferencia `rad = glot - prev_uglot` atenúa la voz como `1 / sr^1.5` (`voiced_rms = 0.00029` a 16 kHz; `0.000031` a 48 kHz), mientras `asp = 0.008 * next_noise()` se suma después sin escalar (`asp_rms = 0.00605`):
  - **HNR resultante:** `-26.4 dB` a 16 kHz, `-41.2 dB` a 44.1 kHz, `-42.1 dB` a 48 kHz.
  - **Causa directa** del fallo detectado en el harness adversarial (`CLOSED-LOOP MISS [ZH 55]` y `[ZH 51]`: pitch detectado `79.8 Hz` en vez de `~185 Hz`) y de que en `PHONEME_STOP` el burst y la aspiración tapen la vocal `/a/` por `+50–70 dB`.

### [C6] Solapamiento severo del Juez Vocálico (`dm <= 1.8`): 40/240 confusiones en alemán y `/i/` española aprobando `/y/` mandarín
- **Archivo:** [src/phonetics.c](file:///home/shifty/DEV/pronunciacion/src/phonetics.c#L28-L35), [src/phonetics.c](file:///home/shifty/DEV/pronunciacion/src/phonetics.c#L114-L273), [src/phonetics.c](file:///home/shifty/DEV/pronunciacion/src/phonetics.c#L668-L697).
- **Problema (verificado empíricamente):**
  - En los 16 monoptongos de `GERMAN_TARGETS`, **40 de 240** pares ordenados distintos se aprueban mutuamente con `dm <= 1.8`: `/yː ↔ øː` (`dm=1.20`), `/ʏ ↔ øː` (`dm=1.17`, donde `dur_weight=0.25` solo aporta `1.135` incluso ante un error de duración de 2.2×), `/iː ↔ ɪ` (`dm=1.73`), `/ɪ ↔ eː` (`dm=1.30`), `/oː ↔ uː` (`dm=1.34`), `/øː → ə` (`dm=0.43`, score 96.1).
  - En Mandarín, una `/i/` española nativa (`286, 2147, 2950 Hz`) juzgada contra `/y/` obtiene **`dm = 1.662 <= 1.8` (PASS)** incluso con $F_3$ presente.

---

## 2. Hallazgos ALTOS

### [A1] Fallback de fuentes inoperante con `NATIVEGUI_FREETYPE=ON` $\to$ cuadros vacíos (*tofu* `□`) en IPA
- **Archivos:** [CMakeLists.txt](file:///home/shifty/DEV/pronunciacion/CMakeLists.txt#L14), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1406-L1411), `third_party/libnativegui/src/nui_gfx_text_ft.c:21-22`.
- **Problema:** Con `NATIVEGUI_FREETYPE=ON`, `nui__gfx_ft_draw()` no soporta cadena de fallback (`// Not done: falling back to another font for missing glyphs`), haciendo que `nui_gfx_set_font_fallback(f_reg, f_fb)` sea código muerto (y `f_sml` ni siquiera recibe fallback). Al pedir `NUI_GFX_FONT_MONO`, la fuente monoespaciada del sistema carece de glifos IPA (`ɤ, ʂ, ɕ, ɹ̩, ɻ̩, əɚ, ʏ, øː, œ, ɐ, pʰ`), renderizando cuadros vacíos `□`.

### [A2] `NUI_EVT_TYPE_TIMER` omite el último repintado al terminar la reproducción
- **Archivo:** [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1469-L1471).
- **Problema:** Cuando `pa_play_callback` pone `playing = 0` al llegar a `end_frame`, el siguiente tick del timer de 33 ms entra en `continue` y no repinta, dejando el botón atascado visualmente en **"Pausa"** y el cursor congelado antes del final hasta mover el mouse.

### [A3] `audio_record_mic(16000)` falla en micrófonos Linux que solo abren a 44.1/48 kHz + `Pa_Initialize` sin balancear
- **Archivo:** [src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L225-L244).
- **Problema:** Abre directamente a `16000 Hz` mono sin consultar `defaultSampleRate` ni hacer fallback a 48000/44100 Hz (falla con `paInvalidSampleRate` en ALSA directo / USB mics). Además no empareja su propio `Pa_Initialize()`/`Pa_Terminate()`, dependiendo implícitamente de `audio_player_create()`.

### [A4] Bloqueo total de la UI (2–3 s) durante grabación + clipping severo a resolución mínima `920×620`
- **Archivo:** [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L879-L892), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1016-L1375).
- **Problema:**
  - `audio_record_mic()` corre síncronamente dentro de `draw_frame()`, congelando la ventana 2–3 s.
  - El panel derecho carece de `nui_ui_begin_scroll()`: a `920×620` con espectrograma activo, se recortan los pasos 5–8 del wizard L1 y la base de los gráficos, y varias filas con anchos fijos (`bw[5]`, `lang_w[4]`, header) colapsan o desaparecen por debajo de `~480 px`.

### [A5] Desincronización de flags de calibración L1 en JSON + caché de espectrograma sin `max_f`
- **Archivos:** [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L99-L101), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L537-L538), [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1276-L1285), [src/phonetics.c](file:///home/shifty/DEV/pronunciacion/src/phonetics.c#L464-L488).
- **Problema:** `s_calibrated`, `f0_min_cal`, `f0_max_cal` no se persisten en `SpeakerProfile` JSON (un perfil 8/8 recargado muestra `5/8`), y el caché del espectrograma no se invalida si cambia `phon_profile_max_formant_hz()`.

### [A6] Sesgo favorable cuando falta $F_3$ (`obs->formants.count == 2`) en vocales redondeadas o róticas
- **Archivo:** [src/phonetics.c](file:///home/shifty/DEV/pronunciacion/src/phonetics.c#L654-L697).
- **Problema:** Cuando `count == 2`, `e3 = 0` pero el umbral 3D `dm <= 1.8` no cambia: una vocal no redondeada `(310, 1505, 2950 Hz)` pasa de **FAIL (`dm=2.42`)** con $F_3$ a **PASS (`dm=0.00`, score 100)** si el extractor pierde $F_3$, sin ninguna advertencia al usuario.

### [A7] Promedio incremental corrupto en `phon_profile_set_l1_vowel_ex()` cuando `f4 == 0` en alguna repetición
- **Archivo:** [src/phonetics.c](file:///home/shifty/DEV/pronunciacion/src/phonetics.c#L457-L478).
- **Problema:** Usa un solo contador `l1_vowel_reps[idx]` para los 4 formantes. Si Rep 1 tiene `f4 == 0` y Rep 2 mide `f4 = 4400 Hz` (mujer), promedia `4400` con el valor masculino por defecto `REF_ES_F4 = 3700 Hz` nunca medido —y `l1_f4` pesa **58.3%** (`49/84`) en la regresión de `vtl_cm`!

### [A8] `f2_onset_hz` (ecuaciones de locus) medido desde `seg[0]` en vez de `burst_sample`
- **Archivo:** [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L1468-L1476).
- **Problema:** `onset_idx = round((out.vot_ms / 1000.0) * sr)` ignora el offset del burst; si la selección tiene silencio/cierre previo, `f2_onset_hz` se mide sobre el silencio.

### [A9] `dsp_estimate_vot_ms()` ciego a $F_0 < 100\text{ Hz}$ y bucle infinito si `sample_rate < 200`
- **Archivo:** [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L1127-L1195).
- **Problema:** Ventana de voicing de `20 ms` (`max_lag <= 10 ms` $\implies F_0 \ge 100\text{ Hz}$, ciego a voces masculinas graves); `hop = sr / 200` es `0` si `sr < 200`; guarda `sr / 25` antes de comprobar `sr <= 0`.

### [A10] `dsp_analyze_segment()` anula el piso de 50 Hz para Tono 3 *creaky*
- **Archivo:** [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L1455) vs. [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L1003).
- **Problema:** Pasa `min_f0 = 75.0` fijo a `dsp_extract_pitch_contour()`, sobrescribiendo el piso `50.0 Hz` diseñado para Tono 3 glotalizado.

### [A11] Propagación de `NaN`/`Inf` en formantes + overflow >256 kHz y silencio blanco en espectrograma
- **Archivos:** [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L692-L696), [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L1363-L1410).
- **Problema (confirmado en harness):** `NaN` evade los filtros `<` / `>` de `extract_formants_frame()`; `dsp_compute_spectrogram()` desborda `fft[2048]` si `sr > 256 kHz` y renderiza silencio total (`-120 dB`) como brillo máximo `1.00`.

### [A12] Corrupción UTF-8 en `align_split_ipa_group()` + UB `double -> size_t` y `slash > bslash`
- **Archivos:** [src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1277), [src/align_model.c](file:///home/shifty/DEV/pronunciacion/src/align_model.c#L191-L209), [src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L69-L85), [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L1430).
- **Problema:** `byte_pos = 1` parte caracteres multibyte (`ü, ö, ñ, ǚ`, hanzi) por la mitad; `slash > bslash` con `NULL` y `(size_t)ceil(neg)` son UB en C11.

### [A13] Ganancia excesiva de `rgz` a 44.1/48 kHz (+26 dB), salto de +8.9 dB por `(f0/120)` en Klatt y portabilidad `CMakeLists.txt`
- **Archivos:** [src/synth.c](file:///home/shifty/DEV/pronunciacion/src/synth.c#L138), [src/synth.c](file:///home/shifty/DEV/pronunciacion/src/synth.c#L213), [CMakeLists.txt](file:///home/shifty/DEV/pronunciacion/CMakeLists.txt#L6-L73).
- **Problema:** `rgz(1500, 6000)` amplifica `+26.5 dB` en Nyquist a 48 kHz; `imp = (f0/120)*env` introduce `+8.9 dB` de variación de sonoridad en contornos tonales; `R4`/`R5` colisionan en `0.48*sr` a 8 kHz femenino. En `CMakeLists.txt`, `PkgConfig REQUIRED`, `-lm` incondicional y `-O2` hardcodeado rompen Windows/MSVC, macOS/Homebrew y builds `Debug`.

---

## 3. Hallazgos MEDIOS

### [M1] Aliasing en `resample_for_formants()` (-9.4 dB en Nyquist)
- **Archivo:** [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L488-L513).
- **Problema:** Con `cutoff = 0.48 / ratio` y ventana Hann truncada, la atenuación en Nyquist (5 kHz) es solo `-9.4 dB` (`-14.1 dB` a 5.2 kHz), plegando energía de $F_5$/fricación sobre 4.2–5 kHz. Además, a `sr < 2*max_formant_hz` (8 kHz), `max_formant_hz` no se ajusta a Nyquist.

### [M2] Detalles numéricos de Boersma (1993) en `src/dsp.c`
- **Archivos:** [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L909-L944), [src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L993-L1025).
- **Problema:**
  - `oct_jump_cost` y `vuv_cost` no se escalan por `0.01 / dt` (3–4× demasiado altos en sílabas de 400 ms; 1.8× bajos en vocales de 70 ms).
  - `hann_window_ac(lag / n)` debería usar `lag / (n - 1)` (baja error discreto de 1.69% a 0.000%).
  - `r_score` puede superar `1.0` (incumpliendo `[0, 1]` de `dsp.h:35`).
  - En segmentos `< 60 ms`, los 11 puntos del contorno evalúan la misma ventana `off = 0`.

### [M3] Código implementado pero desconectado (*Dead Code* en producción)
- `dsp_stop_burst_moments()` (Forrest 1988), `dsp_spectral_moments_bark()` (Forrest 1988), `ctc_forced_align()` y `phon_hz_to_bark_ext()` solo existen en `tests/` o no se llaman; `moments.std_dev`, `kurtosis`, `energy_ratio_low_high` y `f2_prime_hz` no entran al score/feedback.

### [M4] Brechas científicas frente a los papers digeridos
- **Fricativas (`phonetics.c`):** faltan `M3` en Bark, amplitud relativa ruido/vocal ($\eta^2 = 0.591$) y $F_{2,\text{onset}}$ post-fricativa para separar `/ɕ/` de `/ʂ/`.
- **Diptongos (`phonetics.c`):** DEs fijas `0.75/0.90/0.85` en vez de `effective_sd_bark()`.
- **Duración alemán (`phonetics.c`):** usa `ref_dur_ms` absoluto sin normalizar por velocidad de habla.
- **Burst de oclusivas en Klatt (`synth.c:296`):** pasa por la cascada `R5..R1` en vez de la rama paralela.
- **Tonos mandarín (`phonetics.c:858`):** vértice fijo en $\tau = 0.5$ (no modela valle tardío ~65% ni *half-third* `[21]` de Tono 3).
- **Normas aún pendientes de paper (`TODO(biblio)`):** `/ç, x/` en corpus alemán y $F_3/F_4$ del español.

### [M5] Fricciones de UX y manejo de audio en `src/main.c` y `src/audio_io.c`
- **Espectrograma sin mouse** (no guarda `spec_rect` para selección/zoom/pan).
- **`"Escuchar Obj."` corrompe cursor y `audio_player_set_pos()`** del audio principal (recorta seek a ~0.4 s).
- **Stream de salida PortAudio abierto permanentemente** (puede bloquear mic en ALSA/Bluetooth) y `Pa_StartStream()` sin chequear retorno.
- **`audio_load_file()`** duplica RAM (buffer raw + mono completos: ~345 MB para 10 min estéreo 48 kHz) en lugar de downmix por bloques.
- **`target->example`** nunca se muestra en `Juez L2`; `t_labels[32]` no acota `n_targets` al pasarlo a `nui_ui_select`; `Export WAVs` no sanitiza `w->text`; fallos en Import/Export JSON son silenciosos y no resetean `selected_word`; atajos `+`/`-` rotos en Win32/numpad; `draw_spectrogram()` redibuja 27k rects dos veces en multi-pass.

### [M6] Documentación desactualizada o con contradicciones internas
- [README.md](file:///home/shifty/DEV/pronunciacion/README.md): omite `synth.c` (Klatt 1980), espectrograma STFT, wizard L1, Boersma (1993), `resumen-bibliografia.md` y `textos-adeudados.md`, y sobrevende la conexión de CTC en la GUI.
- [docs/bibliografia.md](file:///home/shifty/DEV/pronunciacion/docs/bibliografia.md): faltan ~14 papers ya integrados en el código.
- [docs/textos-adeudados.md](file:///home/shifty/DEV/pronunciacion/docs/textos-adeudados.md): Morrison & Nearey (2006), Hillenbrand (1995) y Story (2005) aparecen `[x]` arriba y pendientes abajo; Martínez Celdrán duplicado; rutas absolutas `file:///home/shifty/...`.

---

## 4. Hallazgos BAJOS

- **`audio_compute_peaks()`** ([src/audio_io.c](file:///home/shifty/DEV/pronunciacion/src/audio_io.c#L103-L118)): aplasta a la izquierda audios cortos `< 4000` muestras (< 0.25 s).
- **`next_pow2()`** ([src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L11-L15)): bucle infinito si `n > SIZE_MAX/2 + 1`.
- **`find_poly_roots()`** ([src/dsp.c](file:///home/shifty/DEV/pronunciacion/src/dsp.c#L428-L472)): parada temprana y `c_div` subóptimos en raíces múltiples exactas.
- **ID inestable `"Play"/"Pausa"`** ([src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L954)): si la reproducción termina durante un click, el ID del botón cambia.
- **`synth_target_reference()`** ([src/synth.c](file:///home/shifty/DEV/pronunciacion/src/synth.c#L331)): deja `orig_channels = 0` en vez de `1`.
- **`align_import_json()`** ([src/align_model.c](file:///home/shifty/DEV/pronunciacion/src/align_model.c#L318-L371)): no restaura `sentence_breaks`, timestamps de oraciones ni `ipaAlignment`, y usa `strstr` plano.
- **`main()`** ([src/main.c](file:///home/shifty/DEV/pronunciacion/src/main.c#L1415-L1450)): no valida `NULL` en `nui_ui_create()` / `nui_gapbuf_create()`; comentario de `right_tab` desactualizado; falta chequeo previo de `third_party/libnativegui` en `CMakeLists.txt`.
