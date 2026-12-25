# Pronunciación — Juez Acústico-Matemático de Fonética L2 (C11)

Herramienta nativa en **C11** (con [`libnativegui`](https://github.com/5hif7y/libnativegui)) para alinear audio/texto/IPA (port de [`TigreGotico/ALIGN`](https://github.com/TigreGotico/ALIGN)) y evaluar matemáticamente la pronunciación de vocales, consonantes y tonos que no forman parte del inventario fonético nativo (L1) de una persona.

## Concepto central

1. **Calibración en L1 (Muestras nativas):** El usuario graba o abre muestras de su idioma nativo (vocales `/i, e, a, o, u/`, fricativa `/s/`, rango tonal $F_{0,\min}\text{–}F_{0,\max}$).
2. **Proyección Matemática (Anatomía $\rightarrow$ Objetivo L2):** A partir de esas muestras se extraen variables fisiológicas y acústicas (longitud efectiva del tracto vocal $\hat{L}$ de Fitch, dispersión formántica $\Delta F$, escalado logarítmico Nearey-2 $\alpha_{\text{usuario}}$, momentos espectrales $M_1\text{–}M_4$) y se proyectan los objetivos L2 al tracto vocal del usuario.
3. **El Juez Acústico + Interfaz ALIGN:** Interfaz nativa en C11 con forma de onda navegable, minimapa, alineación por palabras/oraciones, mapeo IPA $\leftrightarrow$ grafema, análisis acústico en vivo (Burg LPC, FFT, autocorrelación $F_0$, VOT), gráfico del triángulo vocálico $F_1\text{–}F_2$ y motor de alineamiento forzado CTC porteado a C11.

## Arquitectura en C11

- `include/dsp.h`, `src/dsp.c`: DSP puro en C11 (FFT radix-2, momentos espectrales $M_1\text{–}M_4$, LPC de Burg + raíces de polinomios Aberth-Ehrlich para formantes $F_1\text{–}F_5$, pitch $F_0$ por autocorrelación, estimación de VOT).
- `include/phonetics.h`, `src/phonetics.c`: Escala Bark (Traunmüller 1990), semitonos, valores $T$ de Chao, VTL de Fitch (1997), normalización Nearey-2/Lobanov, normas para **Chino Mandarín** y **Alemán**, distancia de Mahalanobis y feedback articulatorio.
- `include/ctc_align.h`, `src/ctc_align.c`: Port puro en C11 del Viterbi DP de `ctc-forced-aligner`.
- `include/align_model.h`, `src/align_model.c`: Modelo de datos de `ALIGN` (palabras, oraciones, grupos IPA $\leftrightarrow$ grafema, import/export JSON).
- `include/audio_io.h`, `src/audio_io.c`: Carga/exportación de audio (`libsndfile`) y reproducción/grabación de micrófono en tiempo real (`PortAudio`).
- `src/main.c`: Aplicación gráfica nativa en C11 con `libnativegui` (`nui.h`).
- `tests/test_dsp_phonetics.c`: Suite de pruebas unitarias C11.

## Compilación (Linux / CMake)

```bash
# 1. Clonar libnativegui en third_party/ (si aún no está)
git clone --depth 1 https://github.com/5hif7y/libnativegui third_party/libnativegui

# 2. Configurar, compilar y correr tests
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure -V

# 3. Ejecutar la aplicación gráfica
./build/pronunciacion [opcional_archivo.wav]
```

Dependencias del sistema en Linux: `cmake`, compilador C11 (`gcc`/`clang`), `libx11-dev`, `libfreetype-dev`, `libharfbuzz-dev`, `libsndfile1-dev`, `portaudio19-dev`.

## Documentación

- [Investigación de fonética acústica y modelos matemáticos](docs/investigacion-fonetica-matematica.md)
- [Bibliografía con DOI verificados](docs/bibliografia.md)
