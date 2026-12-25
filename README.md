# Pronunciación — Juez Acústico-Matemático de Fonética L2 (C11)

Herramienta nativa en **C11** (con [`libnativegui`](https://github.com/5hif7y/libnativegui)) para alinear audio/texto/IPA (port de [`TigreGotico/ALIGN`](https://github.com/TigreGotico/ALIGN)), sintetizar referencias personalizadas a tu anatomía y evaluar matemáticamente la pronunciación de vocales, diptongos, consonantes y tonos que no forman parte del inventario fonético nativo (L1).

## Concepto central

1. **Asistente Guiado de Calibración L1 (8 pasos):** El usuario graba muestras de su idioma nativo (vocales `/i, e, a, o, u/`, fricativa `/s/`, rango tonal $F_{0,\min}\text{–}F_{0,\max}$) con grabación no-bloqueante (Start/Stop manual o Auto 2 s) y auto-selección VAD, guardando su perfil en `speaker_profile.json`.
2. **Proyección Matemática (Anatomía $\rightarrow$ Objetivo L2):** A partir de esas muestras se estiman el VTL por mínimos cuadrados ($\hat{L}_{\text{LS}}$), el techo formántico adaptativo ($5000/5500\text{ Hz}$), el factor uniforme Nearey-2 ($\alpha_{\text{Nearey}}$ con peso igual por categoría vocálica) y el escalado sibilante $\beta_s$, proyectando las normas de **Chino Mandarín** (13 targets: Zee & Lee 2001, Svantesson 1983, Chao 1930) y **Alemán** (22 targets: Kiel Corpus completo + contraste bimodal duración/calidad Gao et al. 2020).
3. **Síntesis Klatt Personalizada + Juez Acústico + Espectrograma:** Escuchá cualquier objetivo L2 sintetizado en C11 puro con tu propio VTL y rango $F_0$ (Klatt 1980), grabá tu intento y recibí feedback articulatorio físico inmediato sobre triángulo vocálico $F_1\text{–}F_2$, contorno tonal Chao `[1..5]` y espectrograma STFT sincronizado.

## Arquitectura en C11

- `include/dsp.h`, `src/dsp.c`: DSP puro en C11 — FFT radix-2, momentos espectrales lineales (Jongman 2000), Bark ponderados y burst de 40 ms (Forrest 1988), selector multi-orden Burg LPC ($p \in \{10,12,14\}$) + Aberth-Ehrlich + mediana sonora, pitch Boersma (1993) ($r_a/r_w$ + Viterbi DP hasta 50 Hz), VOT con soporte de pre-sonorización (*voicing lead*), VAD de isla única y multi-isla, y espectrograma STFT de banda ancha (8 ms Gaussiana).
- `include/phonetics.h`, `src/phonetics.c`: Escala Bark (Traunmüller 1990), integración auditiva $F_2'$ (Stevens 1998), escala Chao `[1..5]` con piso de 8 semitonos, VTL por mínimos cuadrados, normalización Nearey-2 / Morrison & Nearey (2006), persistencia JSON del perfil, catálogos de **Chino Mandarín** y **Alemán**, juez de Mahalanobis bimodal y feedback articulatorio en ejes sinérgicos $(\phi_1, \phi_2)$ (Story 2005).
- `include/synth.h`, `src/synth.c`: Sintetizador de formantes híbrido cascada/paralelo **Klatt (1980)** en C11 puro adaptado al `SpeakerProfile` del usuario.
- `include/ctc_align.h`, `src/ctc_align.c`: Port puro en C11 del Viterbi DP de `ctc-forced-aligner` *(listo para conectar posteriors neurales ONNX/wav2vec2; actualmente la GUI usa auto-alineación energética VAD multi-isla)*.
- `include/align_model.h`, `src/align_model.c`: Modelo de datos de `ALIGN` (palabras, oraciones, grupos IPA $\leftrightarrow$ grafema UTF-8 safe, import/export JSON).
- `include/audio_io.h`, `src/audio_io.c`: Carga por bloques y exportación WAV (`libsndfile`), reproducción thread-safe y grabación de micrófono no-bloqueante con fallback automático de frecuencia de muestreo (`PortAudio`).
- `src/main.c`: Aplicación gráfica nativa en C11 con `libnativegui` (`nui.h`), fuentes con cobertura IPA, espectrograma interactivo y wizard L1.
- `tests/test_dsp_phonetics.c`: Suite de pruebas unitarias, benchmarks (Boersma 1993, Hillenbrand 1995), regresiones de auditoría y ciclo cerrado Klatt $\to$ DSP $\to$ Juez.

## Compilación (Linux / CMake)

```bash
# 1. Clonar libnativegui en third_party/ (si aún no está)
git clone --depth 1 https://github.com/5hif7y/libnativegui third_party/libnativegui

# 2. Configurar, compilar y correr tests
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V

# 3. Ejecutar la aplicación gráfica
./build/pronunciacion [opcional_archivo.wav]
```

Dependencias del sistema en Linux: `cmake`, compilador C11 (`gcc`/`clang`), `libx11-dev`, `libfreetype-dev`, `libharfbuzz-dev`, `libsndfile1-dev`, `portaudio19-dev`.

## Documentación

- [Investigación de fonética acústica y modelos matemáticos](docs/investigacion-fonetica-matematica.md)
- [Resumen técnico de la bibliografía digerida (39 textos)](docs/resumen-bibliografia.md)
- [Bibliografía con DOI verificados](docs/bibliografia.md)
- [Textos adeudados y cross-referencing](docs/textos-adeudados.md)
- [Auditoría técnica integral del proyecto](docs/auditoria-integral.md)
