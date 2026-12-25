# Investigación: Fonética Acústica y Modelos Matemáticos para un Juez de Pronunciación L1 $\rightarrow$ L2

Este documento recopila la base bibliográfica (libros clásicos y papers fundacionales) y las fórmulas matemáticas que permiten **calibrar la anatomía acústica de un hablante a partir de muestras de su idioma nativo (L1)** y **predecir los objetivos acústicos que debería alcanzar al pronunciar fonemas de otro idioma (L2)**, con foco inicial en **Chino Mandarín** y **Alemán**.

---

## 1. Libros Fundamentales (La base físico-matemática)

Para construir un motor basado en física y matemática (no solo cajas negras de ML), estos son los cinco textos pilares del área:

1. **Fant, G. (1960).** *Acoustic Theory of Speech Production*. Mouton.
   - **Qué aporta:** Formaliza la **Teoría Lineal Fuente-Filtro** (*Source-Filter Theory*). Modela el tracto vocal como una serie de tubos acústicos concatenados con áreas de sección transversal variables, usando analogías de líneas de transmisión eléctrica para derivar frecuencias formánticas ($F_1, F_2, F_3, \dots$) a partir de la geometría vocal.
2. **Stevens, K. N. (1999).** *Acoustic Phonetics*. MIT Press.
   - **Qué aporta:** Desarrolla la **Teoría Cuántica del Habla** (*Quantal Theory*) y la aeroacústica de consonantes: ecuaciones de flujo glotal, generación de ruido turbulento en fricativas y oclusivas, y cómo la posición de la constricción determina el espectro de salida.
3. **Chiba, T., & Kajiyama, M. (1941).** *The Vowel: Its Nature and Structure*. Tokyo-Kaiseikan.
   - **Qué aporta:** Primer mapeo anatómico-acústico riguroso de funciones de área del tracto vocal y ondas estacionarias dentro de la cavidad bucal.
4. **Johnson, K. (2012, 3ª ed.).** *Acoustic and Auditory Phonetics*. Wiley-Blackwell.
   - **Qué aporta:** Conecta la física acústica con la **psicoacústica** (escalas Bark, ERB, procesamiento digital de señales, FFT, LPC), clave para saber qué diferencias en Hz realmente importan al oído humano.
5. **Kent, R. D., & Read, C. (2002, 2ª ed.).** *The Acoustic Analysis of Speech*. Singular/Thomson Learning (junto con **Ladefoged, P. & Maddieson, I. (1996)**, *The Sounds of the World's Languages*).
   - **Qué aporta:** Traducción práctica de la teoría a mediciones en laboratorio (espectrogramas, formantes, VOT, momentos espectrales) y tipología acústica de sonidos de todos los idiomas del mundo.
6. **Martínez Celdrán, E., & Fernández Planas, A. M. (2007/2013).** *Manual de fonética española: Articulaciones y sonidos del español*. Ariel.
   - **Qué aporta:** Normas acústicas de referencia para el español (útil si el usuario tiene español como L1).

---

## 2. El Corazón Matemático: De Muestras Nativas (L1) a Predicción de Objetivos (L2)

El problema central de evaluar pronunciación es que **dos personas diciendo la misma vocal producen frecuencias en Hz completamente distintas** debido a la longitud de su tracto vocal ($L$, aprox. 17.5 cm en hombres adultos, 14.5 cm en mujeres, 10–12 cm en niños).

La idea de tu herramienta —tomar muestras L1 para calibrar variables y predecir L2— corresponde matemáticamente a **estimar los parámetros del hablante y aplicar la transformación inversa de normalización**.

### 2.1. Estimación de la Longitud del Tracto Vocal ($L$)

1. **Modelo de tubo uniforme (resonador de cuarto de onda):**
   $$F_n = \frac{(2n - 1) c}{4L} \quad (n = 1, 2, 3, \dots)$$
   donde $c \approx 35\,000\text{ cm/s}$ es la velocidad del sonido en aire cálido y húmedo dentro del tracto vocal.

2. **Dispersión Formántica — Fitch (1997):**
   - *Paper:* Fitch, W. T. (1997). *"Vocal tract length and formant frequency dispersion correlate with body size in rhesus macaques."* JASA, 102(2), 1213–1222.
   - Como $F_1$ y $F_2$ varían fuertemente según la vocal, el espaciado promedio entre formantes consecutivos cancela parte de la variación articulatoria:
     $$\Delta F = \frac{1}{N-1} \sum_{i=1}^{N-1} (F_{i+1} - F_i) \approx \frac{c}{2L} \implies \hat{L} \approx \frac{c}{2 \Delta F}$$

3. **Teoría de Perturbación — Schroeder (1967) y Mermelstein (1967):**
   - *Papers:* Schroeder, M. R. (1967), *"Determination of the geometry of the human vocal tract by acoustic measurements"*, JASA 41(4B); Mermelstein, P. (1967), *"Determination of the vocal-tract shape from measured formant frequencies"*, JASA 41(5).
   - Demuestra que una constricción en un **nodo de velocidad** (máximo de presión) sube la frecuencia del formante, y en un **antinodo de velocidad** (mínimo de presión) la baja.
   - **Consecuencia práctica:** Los formantes superiores ($F_3, F_4$) son mucho menos sensibles a la posición de la lengua que $F_1, F_2$, por lo que sirven como ancla estable para estimar $\hat{L}$ (ver también **Wakita, 1977**, estimación de VTL por LPC).

---

### 2.2. Normalización del Espacio Vocálico y Predicción Inversa

Papers clave de comparación:
- **Lobanov, B. M. (1971).** *"Classification of Russian vowels spoken by different listeners."* JASA, 49(2B), 606–608.
- **Nearey, T. M. (1977).** *"Phonetic Feature Systems for Vowels."* Tesis doctoral, Univ. of Alberta.
- **Adank, P., Smits, R., & van Hout, R. (2004).** *"A comparison of vowel normalization procedures for language variation research."* JASA, 116(5), 3099–3107. *(Demuestra que Lobanov y Nearey son los mejores para remover variación anatómica preservando contrastes lingüísticos).*
- **Barreda, S., & Nearey, T. M. (2018).** *"A regression approach to vowel normalization for missing and unbalanced data."* JASA, 144(1), 500.
- **Eide, E., & Gish, H. (1996).** *"A parametric approach to vocal tract length normalization."* ICASSP.

#### Método A: Escalado Logarítmico Uniforme (Nearey 2 / VTLN) — *Recomendado para empezar*
La relación entre dos tractos vocales es aproximadamente multiplicativa ($F' = \alpha \cdot F$), lo que en espacio logarítmico se vuelve una traslación aditiva:

1. **Calibración con vocales L1 del usuario** (por ej., `/i, e, a, o, u/` en español, cuyas normas poblacionales conocemos por **Bradlow, 1995**):
   Calculamos el factor de escala anatómico $\alpha_{\text{usuario}}$ respecto a un hablante de referencia (ref):
   $$\log(\alpha_{\text{usuario}}) = \frac{1}{K \cdot M} \sum_{v \in \text{L1}} \sum_{m \in \{1,2,3\}} \left( \log F_{m,\text{usuario}}(v) - \log F_{m,\text{ref}}(v) \right)$$
2. **Predicción del objetivo L2 para este usuario:**
   Para cualquier vocal nueva $w \in \text{L2}$ (por ejemplo, alemán `/øː/` o mandarín `/y/`) cuya norma poblacional en el mismo espacio de referencia sea $F_{m,\text{ref}}(w)$:
   $$\hat{F}_{m,\text{usuario}}(w) = \alpha_{\text{usuario}} \cdot F_{m,\text{ref}}(w)$$

#### Método B: Transformación Afín / Lobanov Inverso (por formante)
Si el usuario tiene proporciones cavidad oral / cavidad faríngea distintas al promedio (frecuente entre sexos biológicos, donde la escala de $F_1$ difiere ligeramente de la de $F_2$), se calibra media y desviación estándar por cada formante $m$:
$$z_{m}(v) = \frac{F_{m}(v) - \mu_m}{\sigma_m}$$
Conociendo las coordenadas normalizadas $z_{m,\text{L2}}(w)$ de la vocal objetivo respecto a las vocales ancla compartidas (`/i, a, u/`):
$$\hat{F}_{m,\text{usuario}}(w) = \mu_{m,\text{usuario}} + \sigma_{m,\text{usuario}} \cdot z_{m,\text{L2}}(w)$$

#### Escala Psicoacústica (Bark)
Para que el "juez" evalúe distancias como las percibe el oído humano (y no en Hz lineales), se convierten los formantes a **Bark** (Traunmüller, 1990):
$$Z(f) = \frac{26.81 \cdot f}{1960 + f} - 0.53$$
Una diferencia menor a $\approx 1\text{ Bark}$ en $F_1$ o $F_2$ suele corresponder a una pronunciación perceptualmente aceptable dentro de la categoría.

---

## 3. Modelado Matemático de Consonantes y Tonos

Las consonantes no se describen con formantes estables; cada clase articulatoria requiere su propio conjunto de variables matemáticas.

### 3.1. Fricativas y Africadas: Momentos Espectrales

- *Papers fundacionales:*
  - **Forrest, K., Weismer, G., Milenkovic, P., & Dougall, R. N. (1988).** *"Statistical analysis of word-initial voiceless obstruents."* JASA, 84(1), 115–123.
  - **Jongman, A., Wayland, R., & Wong, S. (2000).** *"Acoustic characteristics of English fricatives."* JASA, 108(3), 1252–1263.
  - **Shadle, C. H. (1991).** *"The effect of geometry on source mechanisms of fricative consonants."* Journal of Phonetics.

Se toma la densidad espectral de potencia $P(f)$ del ruido fricativo (vía FFT) y se trata como una **distribución de probabilidad** normalizada $p(f) = \frac{P(f)}{\sum P(f)}$. Se calculan sus 4 momentos estadísticos:

1. **Centro de Gravedad ($M_1$, CoG):** frecuencia media de la energía. Depende inversamente del tamaño de la cavidad anterior a la constricción.
   $$M_1 = \sum_f f \cdot p(f)$$
2. **Desviación Estándar ($M_2$, Spread):** ancho de banda de la energía.
   $$M_2 = \sqrt{\sum_f (f - M_1)^2 \cdot p(f)}$$
3. **Asimetría ($M_3$, Skewness):** si la energía se concentra en frecuencias altas (negativa) o bajas (positiva).
   $$M_3 = \frac{\sum_f (f - M_1)^3 \cdot p(f)}{M_2^3}$$
4. **Curtosis ($M_4$, Kurtosis):** cuán picudo o plano es el espectro.
   $$M_4 = \frac{\sum_f (f - M_1)^4 \cdot p(f)}{M_2^4} - 3$$

**Calibración desde L1:** La geometría dental y del paladar duro de cada persona desplaza su CoG base. Midiendo el $M_1$ del `/s/` nativo del usuario ($M_{1,\text{usuario}}(/s/)$), se puede escalar el objetivo para otras sibilantes (como `/ʂ/` o `/ɕ/` en mandarín) usando la razón relativa $\beta = M_{1,\text{usuario}}(/s/) / M_{1,\text{ref}}(/s/)$.

---

### 3.2. Oclusivas y Aspiración: Voice Onset Time (VOT)

- *Paper fundacional:* **Lisker, L., & Abramson, A. S. (1964).** *"A cross-language study of voicing in initial stops: Acoustical measurements."* Word, 20(3), 384–422.

$$\text{VOT} = t_{\text{inicio vibración vocal}} - t_{\text{explosión (burst)}}$$

- **VOT negativo** ($< -20\text{ ms}$): oclusiva sonora pre-sonorizada (español `/b, d, g/`).
- **VOT corto positivo** ($0\text{ a }30\text{ ms}$): sorda no aspirada (español `/p, t, k/`, mandarín *b, d, g* `[p, t, k]`).
- **VOT largo positivo** ($> 50\text{–}60\text{ ms}$): sorda aspirada (mandarín *p, t, k* `[pʰ, tʰ, kʰ]`, alemán inicial `/pʰ, tʰ, kʰ/`).

*Ventaja:* El VOT es mayormente invariante respecto al tamaño del tracto vocal, aunque sí depende de la velocidad de habla del usuario (se puede calibrar midiendo la duración silábica media o el VOT nativo de `/p, t, k/` en L1).

---

### 3.3. Punto de Articulación Dinámico: Ecuaciones de Locus

- *Paper fundacional:* **Sussman, H. M., Hoemke, K. A., & Ahmed, F. S. (1993).** *"A cross-linguistic investigation of locus equations as a phonetic descriptor for place of articulation."* JASA, 94(3), 1256–1268.

Modela la coarticulación entre una consonante y la vocal siguiente mediante regresión lineal:
$$F_{2,\text{onset}} = k \cdot F_{2,\text{vocal}} + c$$
donde la pendiente $k$ y la ordenada al origen $c$ identifican de forma robusta el punto de articulación (labial vs alveolar vs velar/retroflejo).

---

### 3.4. Tonos Léxicos (Mandarín): Semitonos y Valores $T$ de Chao

- *Referencias:* **Chao, Y. R. (1930)**; **Lee, W.-S., & Zee, E. (2003)** (*"Standard Chinese (Beijing)"*, Journal of the IPA, 33(1)); **Svantesson, J.-O.** (estudios acústicos de tonos y perturbaciones consonánticas en mandarín).

El $F_0$ en Hz varía enormemente entre personas. Para normalizarlo a partir de muestras L1 del usuario (donde medimos su piso cómodo $F_{0,\min}$ y su techo cómodo $F_{0,\max}$ al hablar):

1. **Escala de Semitonos:**
   $$\text{ST}(t) = 12 \log_2 \left(\frac{F_0(t)}{F_{0,\text{ref}}}\right)$$
2. **Escala de 5 niveles de Chao ($T \in [0, 5]$):**
   $$T(t) = 5 \cdot \frac{\log_{10} F_0(t) - \log_{10} F_{0,\min}}{\log_{10} F_{0,\max} - \log_{10} F_{0,\min}}$$

Los 4 tonos del Mandarín quedan modelados como curvas temporales $T(t)$ normalizadas en duración $\tau \in [0, 1]$:
- **Tono 1 (55):** constante alta ($T(\tau) \approx 4.5\text{–}5$, pendiente $\approx 0$).
- **Tono 2 (35):** ascendente ($T(0) \approx 2.5\text{–}3 \rightarrow T(1) \approx 4.5\text{–}5$, pendiente positiva).
- **Tono 3 (214 / 21):** descendente baja con posible creaky voice / laringealización al mínimo ($T_{\min} \approx 1$).
- **Tono 4 (51):** descendente rápida ($T(0) \approx 4.5\text{–}5 \rightarrow T(1) \approx 1$, pendiente fuertemente negativa).

---

## 4. Casos de Prueba Iniciales: Chino Mandarín y Alemán

Asumiendo inicialmente un usuario con **español como L1** (aunque el marco matemático sirve para cualquier L1).

### 4.1. Calibración L1 (Español — ~30 segundos de grabación)
El usuario graba:
- **Vocales ancla:** `/a/, /e/, /i/, /o/, /u/` (en contexto neutro, ej. *papa, pepe, pipi, popo, pupu*) $\rightarrow$ entrega $F_1, F_2, F_3, F_4$, $\hat{L}$, $\alpha_{\text{usuario}}$, $\mu_m, \sigma_m$.
  - *Referencia masculina Bradlow (1995):* `/i/` (F1≈286, F2≈2147), `/e/` (458, 1814), `/a/` (738, 1414), `/o/` (501, 956), `/u/` (315, 812 Hz).
- **Fricativa ancla:** `/s/` sostenida (*sasa*) $\rightarrow$ entrega $M_{1,\text{usuario}}(/s/)$, $M_2, M_3$.
- **Oclusivas ancla:** `/p, t, k/` $\rightarrow$ entrega VOT basal no aspirado.
- **Rango tonal:** una frase declarativa + una pregunta enfática $\rightarrow$ entrega $F_{0,\min}, F_{0,\max}$.

### 4.2. Objetivos y Criterios del Juez — Chino Mandarín

| Fonema / Contraste | Dificultad para L1 Español | Variables Acústicas Clave | Predicción / Criterio del Juez |
| :--- | :--- | :--- | :--- |
| **Sibilantes: `/s/` vs `/ʂ/` (*sh*) vs `/ɕ/` (*x*)** | El español no tiene contraste triple coronal. | $M_1$ (CoG), $M_2$, $M_3$ y transición $F_2$/$F_3$ | Orden relativo obligatorio respecto al `/s/` calibrado: $M_1(/ʂ/) < M_1(/ɕ/) \lesssim M_1(/s/)$ (típico: `/ʂ/` ~2.5–4 kHz, `/ɕ/` ~4.5–6.5 kHz con $F_2$ alto en la vocal siguiente, `/s/` ~6–8+ kHz). |
| **Oclusivas/Africadas: *b/p, d/t, g/k, z/c, zh/ch, j/q*** | Confundir aspiración con sonoridad. | VOT (ms) | No aspiradas: VOT $\in [5, 30]\text{ ms}$. Aspiradas: VOT $> 60\text{ ms}$ (ajustado por tasa de habla). |
| **Vocal `/y/` (*ü*)** | No existe en español (se sustituye por `/u/` o `/i/`). | $F_1, F_2, F_3$ (en Bark) | $F_1 \approx F_1(/i/)$, $F_2$ ligeramente más bajo que `/i/` pero muy por encima de `/u/`, y **$F_3$ notablemente más bajo que `/i/`** (efecto del redondeamiento labial). |
| **Vocal `/ɤ/` (*e* en *hē*)** | Se sustituye por `/e/` española. | $F_1, F_2$ | Vocal media-posterior no redondeada: $F_1 \approx F_1(/o/)$, pero $F_2$ intermedio-bajo (entre `/o/` y `/a/`). |
| **Tonos 1, 2, 3, 4** | El español no es tonal. | Curva $T(\tau)$, pendiente, mínimo | Ajuste por polinomio de grado 2 (o DTW) contra plantillas Chao `[55], [35], [214], [51]` calibradas con $[F_{0,\min}, F_{0,\max}]$ del usuario. |

### 4.3. Objetivos y Criterios del Juez — Alemán

*Normas de referencia:* **Pätzold, M., & Simpson, A. P. (1997)**, *"Acoustic analysis of German vowels in the Kiel Corpus of Read Speech"*; **Gao, Y., Ding, H., & Birkholz, P. (2020)**; **Strange & Bohn** (percepción de vocales alemanas por hablantes L2).

| Fonema / Contraste | Dificultad para L1 Español | Variables Acústicas Clave | Predicción / Criterio del Juez |
| :--- | :--- | :--- | :--- |
| **Vocales anteriores redondeadas `/yː, ʏ/` (*ü*) y `/øː, œ/` (*ö*)** | No existen en español; tendencia a desredondear (`/i, e/`) o posteriorizar (`/u, o/`). | $F_1, F_2, F_3$ (Bark) + Duración | Para `/yː/`: $F_1 \approx F_1(/i/)$, $F_2$ alto, $F_3$ descendido respecto a `/i/`. Para `/øː/`: $F_1 \approx F_1(/e/)$, $F_2$ medio-alto, $F_3$ descendido respecto a `/e/`. |
| **Contraste Tensa (larga) vs Laja (corta)** (`/iː/ vs /ɪ/`, `/yː/ vs /ʏ/`, `/eː/ vs /ɛ/`, `/uː/ vs /ʊ/`) | El español no contrasta duración ni centralización fonémica. | Distancia espectral en $(F_1, F_2)$ + relación de duración | La vocal laja no solo es más corta ($\approx 0.5\text{–}0.6\times$ la larga), sino **más centralizada** ($F_1$ más alto, $F_2$ desplazado hacia el centro del triángulo vocálico). |
| ***ich-Laut* `[ç]` vs *ach-Laut* `[x]`** | El español tiene `/x/` (*jota*), pero no la fricativa palatal `[ç]`. | $M_1$ (CoG), $M_2$, $M_3$ | `[ç]` presenta $M_1$ alto ($\approx 3.5\text{–}5.5\text{ kHz}$, energía concentrada cerca de $F_3/F_4$ de `/i/`), mientras `[x]` presenta $M_1$ bajo ($\approx 1.2\text{–}2.5\text{ kHz}$). |
| **Oclusivas iniciales `/p, t, k/`** | En español no son aspiradas. | VOT (ms) | VOT $> 50\text{ ms}$ en posición inicial acentuada. |
| **Uvular `[ʁ]`** | Se sustituye por la vibrante alveolar española `/r/`. | Pulsos de baja frecuencia / espectro de fricción | Fricción o vibración de baja frecuencia ($< 2\text{ kHz}$) sin el descenso típico de $F_3$ de la /ɹ/ inglesa ni el patrón apical de `/r/`. |

---

## 5. Diseño del "Juez" Matemático (Scoring y Feedback)

Para que el sistema funcione como un juez justo y útil, no alcanza un simple "bien/mal":

1. **Distancia de Mahalanobis en espacio normalizado (Bark / z-score):**
   Dado el vector observado $\mathbf{x}$ del usuario (ej. $[F_1, F_2, F_3]$ en Bark) y la distribución objetivo predicha $(\hat{\boldsymbol{\mu}}_{\text{usuario}}, \hat{\boldsymbol{\Sigma}})$:
   $$D_M(\mathbf{x}) = \sqrt{(\mathbf{x} - \hat{\boldsymbol{\mu}}_{\text{usuario}})^T \hat{\boldsymbol{\Sigma}}^{-1} (\mathbf{x} - \hat{\boldsymbol{\mu}}_{\text{usuario}})}$$
   - $D_M \le 1.5$: Pronunciación dentro de la zona nativa esperada.
   - $1.5 < D_M \le 2.5$: Aceptable / con acento perceptible.
   - $D_M > 2.5$: Fuera de categoría (error fonémico).

2. **Feedback articulatorio interpretable (derivado del vector error $\mathbf{e} = \mathbf{x} - \hat{\boldsymbol{\mu}}$):**
   - Si $e_{F_1} > 0$ (F1 demasiado alto) $\rightarrow$ *"Subí un poco más la lengua / cerrá más la mandíbula"*.
   - Si $e_{F_2} < 0$ (F2 demasiado bajo) $\rightarrow$ *"Llevá la lengua más hacia adelante"*.
   - Si $e_{F_3} > 0$ en `/y/` o `/ø/` (F3 demasiado alto) $\rightarrow$ *"Redondeá y proyectá más los labios"*.
   - Si $e_{M_1} > 0$ en mandarín `/ʂ/` $\rightarrow$ *"Curvá la punta de la lengua más hacia atrás (retrofleja)"*.
   - Si $\text{VOT} < 45\text{ ms}$ en oclusiva aspirada $\rightarrow$ *"Soltá una ráfaga de aire más fuerte antes de empezar la vocal"*.

---

## 6. Stack Técnico Sugerido para el Prototipo

- **Extracción acústica de referencia:** `praat-parselmouth` (bindings directos en Python al motor C++ de **Praat**: algoritmo de Burg para formantes, momentos espectrales, pitch/F0 y pulsos glotales para VOT).
- **Cálculo matemático y estadístico:** `numpy`, `scipy` (transformaciones Bark/semitonos, Mahalanobis, DTW, regresiones).
- **Captura de audio local:** `sounddevice` + `soundfile`.
- **Visualización (feedback en tiempo real):** `matplotlib` o interfaz web ligera (FastAPI + WebAudio/Canvas) mostrando el triángulo vocálico del usuario y el punto objetivo L2 proyectado.
