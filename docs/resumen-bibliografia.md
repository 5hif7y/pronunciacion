# Resumen Técnico de la Bibliografía Digerida

Síntesis consolidada de ecuaciones verificadas, tablas numéricas de referencia, algoritmos implementables en C11, advertencias físicas/estadísticas e implicancias directas para [`src/dsp.c`](file:///home/shifty/DEV/pronunciacion/src/dsp.c), [`src/phonetics.c`](file:///home/shifty/DEV/pronunciacion/src/phonetics.c) y [`src/synth.c`](file:///home/shifty/DEV/pronunciacion/src/synth.c), extraída de los **39 textos distintos** incorporados en `refs/biblio/`.

---

## Inventario de textos digeridos

| Grupo | Textos leídos / inspeccionados | Estado |
|---|---|---|
| **Acústica física, fuente–filtro y síntesis** | Fant (1960/1970); Stevens (1998/2000); Chiba & Kajiyama (1941/1958); Shadle (1991); Klatt (1980); Fujimura Festschrift (1997: Fant LF, Pierrehumbert, Halle & Stevens, Perkell & Cohen) | **Completos en núcleos clave** |
| **VTL, perturbación e inversión** | Fitch (1997); Schroeder (1967); Mermelstein (1967); Story (2005) | 4/4 completos |
| **Normalización, escalas y pitch** | Lobanov (1971); Nearey (1978); Traunmüller (1990); Eide & Gish (1996); Wakita (1977); Adank et al. (2004); Barreda & Nearey (2018); Morrison & Nearey (2006); Boersma (1993); Hillenbrand et al. (1995) | 10/10 completos |
| **Lenguas L1/L2, tonos, fricativas y VOT** | Chao (1930); Bradlow (1995); Pätzold & Simpson (1997); Strange et al. (1996); Mayr & Escudero (2010); Gao et al. (2020); Sussman et al. (1993); Lee & Zee (2003); Zee & Lee (2001); Lee (2008); Svantesson (1983); Li & Gu (2015); Li et al. (2009); Hamann (2002); Jongman et al. (2000); Forrest et al. (1988); Badin & Fant (1989); Lisker & Abramson (1964); Martínez Celdrán & Fernández Planas (2013, Cap. 1) | 19/19 procesados |

*(Notas: se deduplicaron 3 variantes idénticas en la carpeta: `barreda2018.pdf`, `uK7p...pdf` y `chao1930-original.pdf`. También se descartó `ishimaru1990.pdf` tras verificar que corresponde a una reseña de patente mecánica de centrífuga de laboratorio en JASA 88(4), p. 2050, sin relación con fonética.)*

---

## 1. Modelo Fuente–Filtro, Perturbación y Acústica del Tracto Vocal

*Fuentes: Fant (1960/1970), Stevens (1998/2000), Chiba & Kajiyama (1941/1958), Schroeder (1967), Mermelstein (1967).*

### 1.1 Ecuaciones base del modelo fuente–filtro (Fant 1960)

- **Constantes físicas en el tracto vocal ($35\text{–}37\,^\circ\text{C}$):** $c = 35\,300\text{ cm/s}$ (Fant) a $35\,400\text{ cm/s}$ (Stevens), $\rho c \approx 40.0\text{ dyne}\cdot\text{s/cm}^3$.
- **Espectro vocálico todo-polos:**
  $$|P(f)| = |U(f)|\,|H(f)|\,|R(f)|, \qquad H(s) \approx \frac{K_G\,K_{rg}(s)}{\prod_{n=1}^{g}(1 - s/s_n)(1 - s/s_n^*)}$$
  con $s_n = -\pi B_n + j 2\pi F_n$, donde $B_n = -\sigma_n/\pi$ es el ancho de banda a $-3\text{ dB}$.
- **Pendiente combinada fuente + radiación:** La fuente glotal cae a $-12\text{ dB/oct}$ arriba de $100\text{ Hz}$ y la radiación labial sube a $+6\text{ dB/oct}$, dejando una pendiente neta de **$-6\text{ dB/oct}$** (que justifica físicamente el pre-énfasis $1 - \alpha z^{-1}$ en `src/dsp.c`).
- **Factor de corrección de polos superiores $k_{rg}(f)$** (con $f_1 = c/(4 l_{\text{tot}})$ y $x = f/f_1$):
  $$20\log_{10} k_{r4}(f) = 0.54\,x^2 + 0.00143\,x^4\text{ dB}, \qquad 20\log_{10} k_{r3}(f) = 0.72\,x^2 + 0.0033\,x^4\text{ dB}$$
- **Condición de fusión de picos espectrales:** Dos formantes adyacentes se funden en un único máximo FFT cuando $|F_{n+1} - F_n| \le B$ (frecuente en `/u, o, a/` para $F_1\text{–}F_2$ y en `/i, y/` para $F_2\text{–}F_3$), aunque sus polos LPC permanezcan separados si el orden es suficiente.
- **Impedancia de radiación y corrección de extremo labial:**
  $$l_0 = 0.8\sqrt{\frac{A_0}{\pi}}\text{ cm} \quad (\text{Fant}), \qquad \Delta L = \frac{8a}{3\pi} \approx 0.849\,a \quad (\text{Flanagan/Mermelstein})$$

### 1.2 Rangos fisiológicos de formantes y anchos de banda (Fant 1960, Tablas 2.31-1, 2.34-1 y §A.12)

| Parámetro | Hombres adultos | Mujeres adultas | Notas de filtrado para `src/dsp.c` |
|---|---|---|---|
| $F_1$ | $150\text{–}850\text{ Hz}$ | $\sim +17\%$ promedio | Piso físico por paredes vibrantes: $F_1 \ge 150\text{ Hz}$ |
| $F_2$ | $500\text{–}2500\text{ Hz}$ | $\sim +17\%$ promedio | No uniforme: faringe masculina $+25\%$ vs. boca $+10\%$ |
| $F_3$ | $1500\text{–}3500\text{ Hz}$ | $\sim +17\%$ promedio | Cae $\sim 250\text{–}300\text{ Hz}$ en vocales anteriores redondeadas |
| $F_4$ | $2500\text{–}4500\text{ Hz}$ | $\sim +17\%$ promedio | Muy estable frente a postura lingual; útil para VTL |
| $B_1, B_2$ | $30\text{–}100\text{ Hz}$ (típ. $40\text{–}125$) | — | Rechazar raíces LPC con $B < 20\text{ Hz}$ o $B > 350\text{–}400\text{ Hz}$ |
| $B_3, B_4$ | $40\text{–}200\text{ Hz}$ (típ. $75\text{–}250$) | — | Vocales redondeadas tienen $B_3$ menor (menor radiación) |

### 1.3 Teoría de perturbación y reglas físicas de feedback articulatorio

- **Ley de perturbación de primer orden (Schroeder 1967; Mermelstein 1967; Chiba & Kajiyama 1941; Stevens 1998):**
  Expandiendo el log-área en serie de Fourier coseno $\log A(x) = \log A_0 + \sum_{m=1}^{\infty} a_m \cos(m\pi x / L)$ ($x=0$ glotis, $x=L$ labios):
  $$\frac{\delta f_n}{f_n} = -\frac{1}{2}\,a_{2n-1} \qquad (n = 1, 2, 3, \dots)$$
  - **Regla nodo/antinodo:** Una constricción ($\delta A < 0$) en un **máximo de presión** (nodo de velocidad) **sube** $f_n$; en un **máximo de velocidad de volumen** (nodo de presión) **baja** $f_n$.
  - **Labios ($x = L$):** $\cos[(2n-1)\pi] = -1$ para todo $n$. Redondear/protruir los labios ($\delta A(L) < 0$, aumentando $l_1/A_1$) **baja todos los formantes simultáneamente**.
  - **Efecto diferencial en vocales anteriores (`/i/ \to /y/`, `/e/ \to /ø/`):** Fant (Tabla 2.33-4) y Stevens (Fig. 6.20, p. 292) demuestran que al redondear `/i/`, **$F_3$ cae primero y con mayor sensibilidad** ($5.6\%$ por $0.5\text{ cm}$ labial en `[i]`, bajando de $\sim 2.8\text{ kHz}$ a $\sim 2.1\text{ kHz}$), acercándose a $F_2$. Por ello, un $F_3$ alto en `/y, ø/` diagnostica específicamente **falta de protrusión/redondeamiento labial**, no retracción lingual.
  - **No-unicidad / compensación articulatoria:** Los coeficientes pares $a_{2n}$ no afectan los formantes a primer orden (solo los ceros de admitancia con labios cerrados, inobservables en habla normal). Por tanto, un mismo $(F_1, F_2, F_3)$ puede lograrse con distintas combinaciones de longitud de tracto y postura lingual (Mermelstein 1967, Fig. 6).

### 1.4 Modos sinérgicos del tracto vocal (Story 2005)

A partir de MRI 3D (6 hablantes, 11 vocales del inglés), PCA sobre diámetros equivalentes $D(i,j) = \sqrt{\frac{4}{\pi}A(i,j)}$ descompone el tracto en:
$$A(i, j) = \frac{\pi}{4}\left(\Omega(i) + \sum_{k=1}^{3} q_k(j)\,\phi_k(i)\right)^2$$
- **$\phi_1$ y $\phi_2$ explican el $83\%\text{–}91.7\%$ de la varianza** (con $\phi_3$: $90.5\%\text{–}97.3\%$) y son altamente invariantes entre hablantes y sexos ($\bar{R}_1 = 0.94$, $\bar{R}_2 = 0.91$).
- **$\Omega(i)$ (forma media del tracto)** es más idiosincrática ($\bar{R} = 0.71$) y controla sobre todo **$F_3$ en adelante**, dejando $(F_1, F_2)$ en posición neutra. Esto valida asignar un **peso reducido a $F_3$ en vocales no redondeadas** ($\sim 0.35$) y reservar peso alto ($0.7\text{–}1.0$) para vocales anteriores redondeadas (`/yː, ʏ, øː, œ, y/`).
- **Mapeo casi biyectivo $(q_1, q_2) \leftrightarrow (F_1, F_2)$ para feedback acoplado:**
  - Eje $\phi_1$ (`[i] ↔ [ɑ, ɔ]`): $u_1 = (z_1 - z_2)/\sqrt{2}$ (subir/adelantar lengua vs. bajar/retraer).
  - Eje $\phi_2$ (`[u, ʊ] ↔ [æ]`): $u_2 = (z_1 + z_2)/\sqrt{2}$ (cerrar/proyectar labios y elevar dorso posterior vs. abrir boca).
- **Límite de ondas planas:** La ecuación de Webster 1D vale por debajo de $\sim 4\text{–}5\text{ kHz}$ (modos transversales arriba de $\sim 5.7\text{ kHz}$).

### 1.5 Acústica de fricativas y oclusivas (Fant 1960, §2.6 y §A.22; Shadle 1991; Jongman et al. 2000; Lisker & Abramson 1964; Stevens 1998 Cap. 3, 4, 6 y 8)

- **Anchos de banda y piso físico de $F_1$ (Stevens 1998, Cap. 3, Tabla 3.1 y Ec. 3.46–3.47):**
  - Resonancia de tracto cerrado por paredes flexibles: $F_{1c} \approx 180\text{ Hz}$ (hombre) a $190\text{ Hz}$ (mujer), $F_1 = \sqrt{(F_1')^2 + F_{1c}^2}$.
  - Anchos de banda típicos en voz modal (glotis + radiación + paredes + viscosidad/térmica): $B_1 \in [40, 80]\text{ Hz}$, $B_2 \in [50, 100]\text{ Hz}$, $B_3 \in [70, 150]\text{ Hz}$, $B_4 \in [110, 200+]\text{ Hz}$; arriba de $4\text{ kHz}$ la radiación ($B_r \propto f^3$) puede superar $500\text{ Hz}$.
  - **Acoplamiento subglótico (Stevens Sec. 6.8):** con glotis abierta (laxas/breathy/inicio post-aspiración), los polos traqueales en **$1400\text{–}1800\text{ Hz}$** inducen picos espurios de $4\text{–}8\text{ dB}$ o saltos en $F_2$; el gate de sonoridad en `src/dsp.c` protege contra esto.
  - **Resonancia laríngea fija (Chiba & Kajiyama Cap. XI Sec. 48):** existe una quinta resonancia casi invariante en $\sim 3200\text{ Hz}$ ($2.8\text{ cm}$ laríngeos); vigilar que `l1_f4` no la confunda con $F_4$.
- **JNDs perceptuales y $F_2'$ (Stevens 1998, Cap. 4, Sec. 4.2.3–4.2.7):**
  - JND de $F_1 = 10\text{–}30\text{ Hz}$, $F_2 = 20\text{–}100\text{ Hz}$ ($\sim 0.10\text{–}0.35\text{ Bark}$, confirmando que nuestras DEs de $0.55\text{–}0.85\text{ Bark}$ nunca son sub-perceptuales).
  - JND de duración: $\Delta T / T \approx 10\%$ para $100\text{–}500\text{ ms}$; umbral de orden temporal: **$15\text{–}20\text{ ms}$** (base perceptual de la frontera VOT corto vs. largo).
  - Integración auditiva $< 3.5\text{ Bark}$ (Chistovich & Lublinskaya 1979): en `/y, ø/` la caída de $F_3$ ($-600\text{ a }-900\text{ Hz}$ respecto a `/i/`, Stevens Sec. 6.6) colapsa $F_2'$ de $>3\text{ kHz}$ a $\sim 2.0\text{–}2.2\text{ kHz}$.
- **Mecanismos físicos de fuente en fricativas (Shadle 1991; Stevens Cap. 8):**
  - **Fuente de obstáculo (`/s, ʃ/`):** chorro perpendicular contra los dientes (dipolo $\propto V^6$, alta amplitud). `/s/` concentra energía $>4\text{ kHz}$ (valle en $4\text{ kHz}$; cavidad anterior $\sim 4.5\text{ kHz}$ H / $5.2\text{–}5.4\text{ kHz}$ M, $+15\text{–}20\%$ en mujeres); `/ʃ/` tiene bandas en $3\text{–}4\text{ kHz}$ (palatal) y $7\text{–}8\text{ kHz}$ con valle en $6\text{ kHz}$ (cavidad sublingual).
  - **Fuente de pared (`/ç, x/`):** chorro rasante al paladar (fuente distribuida, menor intensidad y espectro más ancho que sibilantes). La diferencia `/ç/` vs `/x/` se controla por la longitud de la cavidad anterior.
- **Momentos espectrales y protocolo DSP estándar para fricativas (Jongman et al. 2000, Tabla I y Figs. 3–6):**
  - Ventana **Hamming de 40 ms en el centro del ruido (W2)** — incluir bordes/transición vocálica (W4) desploma $M_1$ en $2000\text{–}3000\text{ Hz}$! Para `peak_hz`, aplicar preénfasis $98\%$ ($\alpha=0.98$).
  - Valores de referencia en inglés (media global W1..W4 / centro W2):
    - `/s, z/`: pico **6839 Hz**, $M_1 = 6133\text{ Hz}$ (**~7000 Hz en W2**), $\sigma \approx 1709\text{ Hz}$ ($1265$ en W2), $M_3 = -0.229$ (negativa), $M_4 = +2.36$.
    - `/ʃ, ʒ/`: pico **3820 Hz**, $M_1 = 4229\text{ Hz}$ (**~4900 Hz en W2**), $\sigma \approx 1838\text{ Hz}$, $M_3 = +0.693$ (fuertemente positiva), $M_4 = +0.42$.
  - Predictores con mayor tamaño de efecto ($\eta^2$): amplitud normalizada ($0.591$) $>$ **pico espectral ($0.512$)** $>$ amplitud relativa ($0.308$) $>$ varianza $M_2$ ($0.287$) y asimetría $M_3$ (distingue los 4 lugares).
- **Oclusivas y VOT cross-lingüístico (Lisker & Abramson 1964; Fant 1960; Stevens Cap. 8):**
  - Distribución universal trimodal: pre-sonorizadas (**$-100\text{ ms}$**), sordas no aspiradas (**$+10\text{ ms}$**, $0\text{–}25\text{ ms}$) y aspiradas (**$+75\text{ ms}$**, $60\text{–}100\text{ ms}$).
  - **Progresión sistemática por punto de articulación ($\text{labial} < \text{alveolar} < \text{velar}$):**
    - **Español L1 (Tabla 2):** `/b, d, g/` **$-138, -110, -108\text{ ms}$**; `/p/` **4 ms** (0–15), `/t/` **9 ms** (0–15), `/k/` **29 ms** (15–55).
    - **Cantonés (Tabla 5):** `/p, t, k/` **9, 14, 34 ms** (hasta 55 en `/k/`); `/pʰ, tʰ, kʰ/` **77, 75, 87 ms** (rango 35–115; comprimido a 50–85 en oración).
    - **Inglés (Tabla 6):** `/p, t, k/` **58, 70, 80 ms** (comprimido a 28, 39, 43 en oración).
  - **Perturbación de $F_0$ post-oclusiva (Stevens Sec. 8.4):** las oclusivas sordas elevan $F_0$ en $+10\text{–}15\%$ al inicio de la vocal, lo que valida muestrear el contorno tonal en $10\%\text{–}90\%$ del segmento. En aspiradas, la transición de $F_2$ ocurre *durante* la aspiración, limitando las ecuaciones de locus post-VOT.

| Clase | Pico principal de ruido | Corte / ceros / skewness distintivos |
|---|---|---|
| Dental/alveolar `[s]` | $6000\text{–}9000\text{ Hz}$ (Jongman: $6839\text{ Hz}$) | Valle $4\text{ kHz}$ (Shadle); $M_3 < 0$ ($\approx -0.23$); $+10\text{–}20\text{ dB}$ sobre vocal en $F_5$ |
| Post-alveolar / retrofleja `[ʂ / ʃ]` | $2500\text{–}3800\text{ Hz}$ (Jongman `/ʃ/`: $3820\text{ Hz}$) | Dos bandas $3\text{–}4$ y $7\text{–}8\text{ kHz}$, valle $6\text{ kHz}$; $M_3 > 0$ ($\approx +0.69$) |
| Alveolo-palatal `[ɕ]` | Doble pico $F_3$ ($2.4\text{–}2.7\text{ kHz}$) + $F_4$ ($3.0\text{–}3.3\text{ kHz}$) | Espectro plano $1.5\text{–}8.0\text{ kHz}$ |
| Palatal `[ç]` / Velar `[x]` | Pared distribuida: `[x]` pico $F_2$ ($1.2\text{–}1.4\text{ kHz}$) | Menor amplitud y mayor ancho espectral que sibilantes de obstáculo (Shadle 1991) |

---

## 2. Longitud del Tracto Vocal (VTL) y Normalización de Hablante

*Fuentes: Fitch (1997), Lobanov (1971), Nearey (1978), Wakita (1977), Eide & Gish (1996), Adank et al. (2004), Barreda & Nearey (2018), Traunmüller (1990), Chiba & Kajiyama (1941).*

### 2.1 Estimación de VTL ($\hat{L}$)

- **Dispersión formántica de Fitch (1997):**
  $$D_f = \frac{1}{N - 1}\sum_{i=1}^{N-1}(F_{i+1} - F_i) = \frac{F_N - F_1}{N - 1}, \qquad \hat{L} = \frac{c}{2 D_f}$$
  ($r = -0.922$ con VTL real). **Hallazgo crítico sobre nuestro código actual:** con $N=3$ (`F1..F3`), la suma telescópica cancela $F_2$ por completo ($D_f = (F_3 - F_1)/2$). Para estabilizar `vtl_cm` en `src/phonetics.c`, conviene incluir $F_4$ (y $F_5$ si es confiable) o reemplazar por mínimos cuadrados del modelo de tubo uniforme $F_n \approx (2n-1)\frac{c}{4L}$:
  $$\hat{L}_{\text{LS}} = \frac{c}{4}\cdot\frac{\sum_{n=1}^{N}(2n - 1)^2}{\sum_{n=1}^{N}(2n - 1)\,F_n}$$
- **Variación intra-hablante de VTL:** En un mismo hablante, la longitud efectiva varía $\sim 2\text{–}3\text{ cm}$ ($\pm 5\%$ en formantes) entre vocales estiradas (`[i, e]`: $16.5\text{ cm}$) y redondeadas (`[u]`: $19.1\text{–}19.5\text{ cm}$, Fant 1960; Wakita 1977; Story 2005). Por ello:
  1. Estimar VTL promediando sobre las 5 vocales L1 (o sobre las no redondeadas `/i, e, a/`).
  2. **Nunca normalizar por VTL instantáneo de cada token de prueba** (como Wakita 1977): destruiría la elongación labial que justamente queremos medir en `/y, ø, u/`.
- **Asimetría anatómica hombre/mujer:** Mujeres tienen tracto $\sim 13\%\text{–}15\%$ más corto (Chiba & Kajiyama 1941: $0.87\times$; Wakita 1977: $15.5\text{ vs }17.8\text{ cm}$), pero la faringe masculina es $+25\%$ más larga mientras la boca es solo $+10\%$ más larga (Fant 1960; Chiba & Kajiyama 1941), generando pequeñas desviaciones del escalado uniforme puro.

### 2.2 Comparativa de normalizadores vocálicos: por qué Nearey-2 (`CLIH`) es óptimo para nuestra app

> **Aclaración terminológica:** En la tesis original de Nearey (1978), `CLIH` = 1 parámetro compartido (= **Nearey-2** en Adank 2004 y `src/phonetics.c`) y `CLIH2` = 1 parámetro por formante (= **Nearey-1** en Adank 2004).

| Método | Fórmula | Rendimiento clasificación (Adank 2004 / Nearey 1978) | Veredicto para nuestra calibración L1 (5 vocales, 1–3 rep.) |
|---|---|---|---|
| **Nearey-2 (`CLIH`, sin $F_0$)** | $G_{vk} - \bar{G}_s \iff \hat{F}_k = \alpha_s F_k^{\text{ref}}$ | $87.7\text{–}90.3\%$ (Nearey); error RMS $< 1\%$ incluso con datos faltantes (Barreda & Nearey 2018) | **ÓPTIMO (mantener como principal).** Libre de sesgo de inventario bajo regresión OLS; preserva periferalidad y no sobrenormaliza. |
| **Nearey-1 (`CLIH2`, por formante)** | $G_{vk} - \bar{G}_{ks} \iff \hat{F}_k = \alpha_{ks} F_k^{\text{ref}}$ | $89.9\text{–}92.9\%$ (Nearey); $90\text{–}91\%$ (Adank; género $49\%$) | **Opcional avanzado** solo si el usuario graba $\ge 3$ repeticiones por vocal (absorbe asimetría boca/faringe). |
| **Lobanov (z-score)** | $(F_k - \mu_k)/\sigma_k$ | $92\text{–}93\%$ con inventario completo (Adank), pero **5–20% error RMS en $\hat{\sigma}_k$** con pocas muestras (Barreda & Nearey 2018) | **NO usar como juez con 5 vocales / 1 rep.** Produce sobrenormalización severa (traza de Pillai $0.072$ vs $0.0087$ en Nearey-2) y sesgo cross-lingüístico. |
| **Escalas puras (Bark/Mel/ERB)** | $z = f_{\text{aud}}(F)$ | $80\text{–}82\%$ (Adank; retiene $80\%$ variación de género) | **No normalizan anatomía solas.** Útiles *después* de proyectar con Nearey-2 para medir distancias perceptuales. |
| **Syrdal & Gopal ($B_1-B_0, B_3-B_2$)** | Diferencias en Bark | $69\text{–}70\%$ (Adank) | Solo como **chequeo diagnóstico auxiliar** (umbrales de Stevens p. 288: $B_1-B_0 \le 3\text{ Bark}$ altas; $B_3-B_2 \le 3\text{ Bark}$ anteriores). |

- **Regla de oro (Adank 2004; Barreda & Nearey 2018; Nearey 1978 Sec. 4.2–4.4):** **Nunca incluir $F_0$** en el factor de escala de formantes (el $F_0$ depende de la laringe, no de la VTL), y **NO añadir correcciones no uniformes por sexo ni transformaciones *voc* de Box–Cox**: Nearey (Sec. 4.4, Tablas 4.4.1–4.4.4) demuestra sobre 7 corpus que `log` puro ya alcanza $R = 0.9856$ ($F_1$) y $0.9917$ ($F_2$), el test de Anscombe–Tukey no muestra no-aditividad removible significativa en $\log$, y las correcciones no uniformes ajustadas a medias H/M ($b = -0.4$) **invierten el signo y empeoran el ajuste en hablantes individuales** ($b_{\text{opt}} = +0.8\text{ a }+1.2$). Además, Chiba & Kajiyama (Cap. XIII Sec. 57) acotan físicamente la razón de escala niño/adulto en $\sim 1.7$ (rango de sanidad $\alpha \in [0.80, 1.75]$) y advierten que $F_0 > 400\text{ Hz}$ degrada la identificación vocálica por submuestreo armónico. Nuestra implementación actual en `src/phonetics.c` equivale exactamente al estimador OLS libre de sesgo de inventario de Barreda & Nearey (2018):
  $$\hat{\psi}_s = \frac{1}{|O|}\sum_{(v,k) \in O} \left(\ln F_{vk}^{\text{user}} - \ln F_{vk}^{\text{ref,L1}}\right), \qquad \alpha_s = \exp(\hat{\psi}_s)$$
- **Piso empírico de variabilidad intra-hablante (Barreda & Nearey 2018, Apéndice):**
  $$\sigma_{\text{rep}}(F) = 0.423 \cdot F^{0.662}\text{ Hz}$$
  ($18.5\text{ Hz}$ a $300\text{ Hz}$; $41.0\text{ Hz}$ a $1000\text{ Hz}$; $75.2\text{ Hz}$ a $2500\text{ Hz}$). Sirve como piso realista para no exigir tolerancias `sd_f*_bark` más estrechas que la variabilidad natural del propio hablante.
- **Filtrado robusto de $F_3$ y *warping* no lineal (Eide & Gish 1996; Wakita 1977):** $F_3$ puede fluctuar hasta $\sim 298\text{ Hz}$ entre tramas en voces agudas. Filtrar tramas por alta sonoridad ($p_v > 0.8$), $F_1 > 400\text{ Hz}$ y rango fisiológico adaptativo ($2000 < F_3 < 3600\text{ Hz}$), usando siempre la **mediana**. El *warping* no lineal $f' = k_s^{3f/8000} f$ modela el menor escalado de $F_1$ en vocales cerradas (resonador de Helmholtz).

### 2.3 Escala Bark verificada (Traunmüller 1990)

$$z = \frac{26.81\,f}{1960 + f} - 0.53 \iff f = 1960\,\frac{z + 0.53}{26.28 - z}, \qquad B(z) = \frac{df}{dz} = \frac{52548}{z^2 - 52.56 z + 690.39}$$
- Precisión: **$\pm 0.05\text{ Bark}$** en $0.2\text{–}6.7\text{ kHz}$ (cubre todos los formantes vocálicos). `phon_hz_to_bark` y `phon_bark_to_hz` en `src/phonetics.c` son **exactas**.
- Solo si se convierten fricativas $> 6.7\text{ kHz}$ ($z > 20.1\text{ Bark}$) a Bark, agregar la corrección de extremo superior: $z' = z + 0.22(z - 20.1)$ (no aplicar la corrección inferior $z < 2.0$, que reproduce un artefacto de redondeo de Zwicker 1961).

---

## 3. Normas Acústicas por Lengua, Tonos y Coarticulación

*Fuentes: Bradlow (1995), Pätzold & Simpson (1997), Gao et al. (2020), Mayr & Escudero (2010), Strange et al. (1996), Chao (1930), Sussman et al. (1993).*

### 3.1 Español L1 y sesgo de "base de articulación" (Bradlow 1995)

**Vocales del español (Madrid, CVCV, hombres, Tabla I):**

| Vocal | $F_1$ (DE) Hz | $F_2$ (DE) Hz | $\text{CV}$ empírico (Tabla III) |
|---|---:|---:|---|
| `/i/` | 286 (6) | 2147 (131) | Español CVCV: $\text{CV}(F_1) = 6.5\%$, $\text{CV}(F_2) = 9.4\%$ |
| `/e/` | 458 (42) | 1814 (131) | Media geométrica 5 vocales: $\text{GM}(F_1) \approx 419\text{ Hz}$, $\text{GM}(F_2) \approx 1397\text{ Hz}$ |
| `/a/` | 638 (36) | 1353 (84) | |
| `/o/` | 460 (19) | 1019 (99) | |
| `/u/` | 322 (20) | 992 (121) | |

- **Advertencia crítica:** Las mismas 5 vocales `/i, e, a, o, u/` difieren entre lenguas por su *base de articulación* (p. ej., `/e, o/` españoles son más abiertos que `/eː, oː/` alemanes). Por eso `alpha_nearey` debe calcularse comparando las 5 vocales L1 del usuario contra las **5 vocales de referencia del mismo idioma L1** (español) y del mismo sexo/talla de referencia que las normas L2, nunca contra el promedio del inventario completo de la L2.

### 3.2 Alemán L2: Normas completas (Kiel Corpus, Pätzold & Simpson 1997) y contraste tenso/laxo (Gao et al. 2020)

**Normas de referencia del alemán estándar — Medianas (Hz) y $\hat{\sigma} \approx (uq - lq)/1.349$ derivable de Tabla 2a/2b (Pätzold & Simpson 1997) + ratios de duración $DR$ y distancia $SD$ (Gao et al. 2020):**

| Vocal (IPA) | Hombres $F_1 / F_2 / F_3$ (Hz) | Mujeres $F_1 / F_2 / F_3$ (Hz) | $DR = D_t/D_l$ nativo (Gao) | $SD$ nativo Bark (Gao) | Clave diagnóstica |
|---|---|---|---|---|---|
| `iː` / `ɪ` | `290 / 1986 / 2493` vs `343 / 1803 / 2483` | `329 / 2316 / 2796` vs `391 / 2136 / 2867` | **2.31** | ~2.08 | Calidad + duración |
| `yː` / `ʏ` | `310 / 1505 / 2205` vs `374 / 1431 / 2284` | `342 / 1667 / 2585` vs `406 / 1612 / 2631` | **2.27** | ~1.50 | **$\Delta F_3 \approx -250\text{ a }-300\text{ Hz}$** (redondeo) |
| `eː` / `ɛ` | `372 / 1879 / 2486` vs `498 / 1639 / 2451` | `431 / 2241 / 2871` vs `592 / 1944 / 2867` | **2.13** | ~2.02 | `/eː/` muy cerrado (estricto en $F_1$) |
| `øː` / `œ` | `375 / 1458 / 2220` vs `437 / 1504 / 2179` | `434 / 1646 / 2573` vs `509 / 1767 / 2640` | **2.23** | ~1.33 | **$\Delta F_3 \approx -260\text{ a }-300\text{ Hz}$**; alta confusión L2 |
| `aː` / `a` | `639 / 1225 / 2477` vs `608 / 1309 / 2466` | `779 / 1347 / 2785` vs `751 / 1460 / 2841` | **2.45** | ~0.87 | **Dominado por duración** ($DD \approx 145\text{ ms}$) |
| `oː` / `ɔ` | `380 / 907 / 2415` vs `506 / 1060 / 2415` | `438 / 953 / 2835` vs `573 / 1174 / 2825` | **2.21** | ~2.86 | **$F_2(\text{o:}) < F_2(\text{u:})$** en ambos sexos |
| `uː` / `ʊ` | `309 / 961 / 2366` vs `382 / 1058 / 2363` | `350 / 1048 / 2760` vs `450 / 1184 / 2749` | **2.23** | ~2.53 | Calidad + duración |
| `ə` / `ɐ` | `370 / 1521 / 2368` vs `503 / 1372 / 2430` | `420 / 1746 / 2811` vs `590 / 1608 / 2829` | — | — | `/ə/` es cerrado (cerca de `/eː/`), no central-bajo |
| Diptongos (`±20 ms`) | `aɪ`: 594/1332→459/1636; `aʊ`: 566/1059→438/967; `ɔʏ`: 477/1046→398/1440 | `aɪ`: 721/1527→499/2006; `aʊ`: 707/1198→456/1068; `ɔʏ`: 550/1210→430/1781 | — | — | Muestrear a $+20\text{ ms}$ y $-20\text{ ms}$ de bordes |

- **Relación inversa duración–calidad (Gao et al. 2020):** En alemán nativo, las vocales altas/medias se distinguen fuertemente por calidad espectral ($SD = 1.3\text{–}2.9\text{ Bark}$) + duración ($DR \approx 2.13\text{–}2.31$), mientras `/aː-a/` depende casi exclusivamente de la duración ($DR = 2.45$, $SD = 0.87\text{ Bark}$). Los aprendices L2 tienden a sub-diferenciar la calidad en `/yː-ʏ/` y `/øː-œ/` y depender solo de duración.
- **Efectos de contexto consonántico e individualidad (Strange et al. 1996; Mayr & Escudero 2010):**
  - 11/14 vocales alemanas cambian su asimilación perceptual según el contexto (hasta $-47\%$ en `/ɪ/` en `[g-k]` vs `[b-p]`). **Calibrar y evaluar inicialmente en contextos bilabiales/alveolares (`/bVt/`, `/dVt/`)** antes de pasar a velares (`/gVk/`).
  - La mera inmersión sin entrenamiento explícito no mejora las vocales redondeadas (Mayr & Escudero: principiantes 50% vs avanzados 59%, n.s. $p=0.514$). Usar el espacio L1 real del usuario para detectar qué vocales L2 caen en escenario *New* (asimilación de categoría única) y focalizar el feedback.

### 3.3 Escala tonal continua de Chao (Chao 1930), algoritmo de Pitch (Boersma 1993) y Normas Cuantitativas del Mandarín de Beijing (Zee & Lee 2001; Lee & Zee 2003; Svantesson 1983; Li & Gu 2015; Lee 2008; Hamann 2002; Halle & Stevens 1997)

- **Normas acústicas de vocales y aproximantes silábicas de Beijing (Zee & Lee 2001, Eurospeech, $n=50$ por sexo, sílabas CV):**

| Sonido | Hombres $F_1 / F_2 / F_3$ (Hz) | Mujeres $F_1 / F_2 / F_3$ (Hz) | Clave diagnóstica |
|---|---|---|---|
| `[i]` | `300.4 / 2443.1 / 3384.8` | `401.2 / 3036.8 / 3847.6` | Referencia anterior no redondeada |
| `[y]` (`ü`) | **`310.1 / 2030.6 / 2418.6`** | `423.8 / 2327.4 / 2999.9` | **$\Delta F_3 = -966\text{ Hz}$ (H) / $-848\text{ Hz}$ (M)** respecto a `[i]` |
| `[ɤ]` (`e`) | **`441.4 / 1059.3 / 2861.2`** | `426.5 / 1314.4 / 3460.7` | Ligeramente diptongada `[ɤ → ʌ]` en sílaba abierta (Lee & Zee 2003) |
| `[u]` | `345.2 / 661.3 / 2783.0` | `345.0 / 758.7 / 3308.8` | Posterior cerrada redondeada |
| `[a]` | `957.0 / 1328.3 / 2813.1` | `1104.0 / 1593.6 / 3188.4` | Abierta central |
| `[ɹ̩]` (`sī/zī`) | **`396.5 / 1295.9 / 2922.6`** | `376.3 / 1680.3 / 3500.8` | Aproximante silábica apico-alveolar (tras `s, z, c`) |
| `[ɻ̩]` (`shī/zhī`) | **`411.0 / 1632.5 / 1962.1`** | `392.8 / 1929.0 / 2465.9` | **Caída rótica $\Delta F_3 = -960\text{ Hz}$** respecto a `[ɹ̩]` |
| `[əɚ]` (`er`) | `654.1/1220.4/2258.3 → 428.3/1434.6/1810.8` | `852.2/1432.8/2925.4 → 443.2/1736.3/2196.2` | Diptongo rótico con caída brusca de $F_3$ |

- **Sibilantes del Mandarín (`/s, ʂ, ɕ/`) y contraste postalveolar (Svantesson 1983; Lee 2008; Li & Gu 2015; Hamann 2002; Halle & Stevens 1997; Li et al. 2009):**
  - **Articulación (Lee 2008; Lee & Zee 2003):** `/ʂ/` (`sh`) y `/ɕ/` (`x`) comparten el mismo lugar **postalveolar**, pero contrastan en el articulador: `/ʂ/` es **apical** (`[-distributed]`, cavidad sublingual amplia, velarización `[+back]` $\implies$ baja $F_3 < 2500\text{ Hz}$ y acopla un pico visible en $F_2 \approx 1360\text{ Hz}$), mientras `/ɕ/` es **anterodorsal** (`[+distributed]`, dorso palatalizado $\implies$ cero libre en $F_2 \approx 1500\text{ Hz}$ y transición vocálica con **$F_{2,\text{onset}}$ alto $\sim 2150\text{–}2320\text{ Hz}$** incluso ante `/a/`).
  - **Rangos cuantitativos masculinos (Svantesson 1983, Tabla 1; ratios Li & Gu 2015):**
    - `/s/`: CoG **$5.17\text{–}7.31\text{ kHz}$**, pico $5\text{–}9\text{ kHz}$, caída abrupta en $3\text{–}5\text{ kHz}$.
    - `/ɕ/` (`x`): CoG **$4.77\text{–}6.40\text{ kHz}$** (ratio `0.766` vs `/ʦ/`), espectro más compacto (menor $M_2$) y $F_{2,\text{onset}}$ alto.
    - `/ʂ/` (`sh`): CoG **$2.96\text{–}3.91\text{ kHz}$** (ratio `0.509` vs `/ʦ/`), meseta hasta $2\text{–}3\text{ kHz}$, skewness más positivo ($\approx +1.2$).
- **Algoritmo de Pitch y Viterbi DP (Boersma 1993, IFA Proc. 17, pp. 97–110):**
  - Autocorrelación corregida por ventana: $r_x(\tau) = r_a(\tau) / r_w(\tau)$ (con $r_w(\tau)$ de Hanning Ec. 8 o Gaussiana, válido para $\tau < T/2$; longitud de ventana $T \ge 3 / F_{0,\min}$, ej. $60\text{ ms}$ para $F_{0,\min} = 50\text{ Hz}$ en voz *creaky*).
  - Candidato sordo (Ec. 23): $R_{\text{unv}} = V_{\text{th}} + \max\!\left(0,\, 2 - \frac{\text{local\_peak}/\text{global\_peak}}{S_{\text{th}}(1 + V_{\text{th}})}\right)$ ($V_{\text{th}} = 0.45$, $S_{\text{th}} = 0.03\text{–}0.05$).
  - Candidatos sonoros (Ec. 24): $R_{\text{v}} = r_x(\tau) - \text{OctaveCost}\cdot\log_2(F_{0,\min}\cdot\tau)$ ($\text{OctaveCost} = 0.01$).
  - **Viterbi DP (Ec. 26–27):** minimiza $\sum \text{transitionCost}(F_{n-1}, F_n) - \sum R_n$ con `VoicedUnvoicedCost = 0.14–0.20` y `OctaveJumpCost = 0.20–0.35`, rastreando voz *creaky* hasta $16\text{–}50\text{ Hz}$ sin saltos espúreos.
- **Burst de oclusivas y sibilantes en Bark (Forrest et al. 1988):**
  - Oclusivas sordas `/p, t, k/`: paso-alto $70\text{ Hz}$ + primera diferencia + 4 ventanas Hamming de $20\text{ ms}$ (paso $10\text{ ms}$) sobre los primeros $40\text{ ms}$ en escala **lineal** usando **M1, M3 y M4** (**92–94% de clasificación cross-gender**).
  - Sibilantes: escala **Bark ponderada** $(b_k - b_{k-1})P(k)$ eleva la clasificación `/s/` vs `/ʃ/` a **98.3% H / 95.0% M** (principal rasgo: $M_3$ en Bark).
- **Normalización cross-lingüística (Morrison & Nearey 2006) y Benchmark (Hillenbrand et al. 1995):**
  - Valida exactamente $\hat{F}_{kv,s} = F_{kv,A}\exp(\bar{G}_{s,B} - \bar{G}_B)$ exigiendo **igual peso por categoría vocálica** en $\bar{G}_s$ y **coherencia de sexo** entre referencia L1 y L2.
  - Hillenbrand (1995, Tabla V, 45H/48M/46N): $VTL_{\text{LS}}$ = **17.50 cm (H) / 15.03 cm (M) / 14.21 cm (N)**; $\alpha_{W/M} \approx 1.16$, $\alpha_{C/M} \approx 1.25$.
- **Síntesis de referencia personalizada en C11 (Klatt 1980 + Fant LF 1997 + Pierrehumbert 1997):**
  - Resonador de 2º orden: $r = e^{-\pi\,BW\cdot T}$, $C = -r^2$, $B = 2r\cos(2\pi F T)$, $A = 1 - B - C$, $y[n] = A x[n] + B y[n-1] + C y[n-2]$.
  - Antiresonador: $A' = 1/A$, $B' = -B/A$, $C' = -C/A$.
  - Rama en cascada (`R5..R1`) para vocales/tonos (con acumulador de fase fraccionario para contornos Chao suaves + `RGP`/`RGZ` + primera diferencia de radiación) y rama paralela con signos alternos (`R2'..R6'` + bypass `AB`) para fricativas.
- **Escala tonal continua de Chao (Chao 1930):** Divide el rango ordinario de habla $[F_{0,\min}, F_{0,\max}]$ (en práctica percentiles $P_5$ y $P_{95}$) en 4 intervalos iguales (5 niveles $1\text{–}5$):
  $$T(f) = 1 + 4 \cdot \frac{\ln(f / F_{0,\min})}{\ln(F_{0,\max} / F_{0,\min})}, \qquad T \in [1, 5]$$
- **Referencia pedagógica de Chao:** $2\text{ semitonos}$ por paso ($8\text{ semitonos}$ totales $\implies F_{0,\max}/F_{0,\min} = 2^{8/12} \approx 1.587$). Usar $8\text{ st}$ como piso de rango operativo si la calibración L1 en vocales aisladas arroja un rango demasiado plano.
- **Advertencia Mandarín Tono 3 (`214`):** El mínimo (`1`) suele presentar voz *creaky*/glotalizada donde el tracker de $F_0$ salta una octava hacia abajo; aplicar filtro de saltos de octava antes de proyectar a $T(f)$.

### 3.4 Ecuaciones de Locus para punto de articulación de oclusivas (Sussman et al. 1993)

$$F_{2,\text{onset}} = k \cdot F_{2,\text{vowel}} + c$$
donde $F_{2,\text{onset}}$ se mide en el **primer pulso glotal** tras el *burst* y $F_{2,\text{vowel}}$ en el núcleo estable ($60\text{–}120\text{ ms}$ después).

| Punto de articulación | Pendiente $k$ (rango / media 5 lenguas) | Intercepto $c$ Hz (rango / media) | Notas |
|---|---|---|---|
| **Labial `[b]`** | $0.63\text{–}0.87$ (media **0.76**) | $106\text{–}487$ (media **240**) | Alta coarticulación, intercepto bajo |
| **Dental/alveolar `[d]`** | $0.25\text{–}0.50$ (media **0.36**) | $857\text{–}1425$ (media **1152**) | Mínima coarticulación, intercepto alto |
| **Retrofleja `[ɖ]` (urdu)** | **0.44** | **1070** ($\Delta c \approx +213\text{ Hz}$ vs dental) | Misma pendiente que dental, intercepto más alto |
| **Velar `[g]`** | $0.87\text{–}0.99$ (media **0.88**) | $212\text{–}559$ (media **402**) | Separar contexto anterior vs. posterior si hay palatalización |

- **Escala por hablante:** $k$ es adimensional (invariante a VTL); $c$ escala linealmente con $\alpha_{\text{Nearey}}$.
- **Limitación:** En oclusivas sordas aspiradas (VOT largo), gran parte de la transición ocurre durante la aspiración; combinar con momentos espectrales del *burst* (Forrest et al. 1988).

---

## 4. Hoja de Ruta Técnica para el Código C11

Mejoras concretas y priorizadas derivadas directamente de la bibliografía leída:

| Prioridad | Archivo | Cambio concreto | Respaldo bibliográfico |
|---|---|---|---|
| **1 (Alta)** | [`src/dsp.c`](file:///home/shifty/DEV/pronunciacion/src/dsp.c) | **Selector multi-orden LPC Burg ($p \in \{10, 12, 14\}$)** sobre el 60% central ($20\%\text{–}80\%$) eligiendo $p^* = \arg\min_p \sqrt{\sigma_{F_1}^2 + \sigma_{F_2}^2 + \sigma_{F_3}^2}$ + filtro fisiológico de anchos de banda ($B_1,B_2 \in [20, 350]\text{ Hz}$, $B_3 \in [30, 400]\text{ Hz}$) + **mediana** de $F_3$ en tramas $p_v > 0.8$. | Gao et al. (2020); Fant (1960); Eide & Gish (1996); Wakita (1977) |
| **2 (Alta)** | [`src/dsp.c`](file:///home/shifty/DEV/pronunciacion/src/dsp.c) | **Techo formántico adaptativo (`max_formant_hz`)**: $5000\text{ Hz}$ para $\text{VTL} \ge 16\text{ cm}$ (hombres) y $5500\text{ Hz}$ para $\text{VTL} < 16\text{ cm}$ (mujeres/niños). | Fitch (1997); Story (2005); Pätzold & Simpson (1997) |
| **3 (Alta)** | [`src/phonetics.c`](file:///home/shifty/DEV/pronunciacion/src/phonetics.c) | **Actualizar normas alemanas** con Kiel Corpus completo (16 monoptongos + 3 diptongos, $\hat{\sigma} = \text{IQR}/1.349$), respetando $F_2(\text{o:}) < F_2(\text{u:})$, `/ə/` cerrado, peso alto de $F_3$ en `/yː, ʏ, øː, œ/` y peso bajo ($\sim 0.35$) en no redondeadas; añadir **puntuación bimodal calidad + duración ($DR$)** (especialmente `/aː-a/`). | Pätzold & Simpson (1997); Gao et al. (2020); Story (2005); Fant (1960) |
| **4 (Alta)** | [`src/phonetics.c`](file:///home/shifty/DEV/pronunciacion/src/phonetics.c) | **Mejorar estimación de `vtl_cm`**: incorporar $F_4$ y ajustar por mínimos cuadrados $\hat{L}_{\text{LS}} = \frac{c}{4}\frac{\sum(2n-1)^2}{\sum(2n-1)F_n}$ para evitar la cancelación telescópica de $F_2$. Mantener **Nearey-2 (`alpha_nearey`, sin $F_0$)** anclado estrictamente a las 5 vocales L1 (Bradlow 1995), permitiendo múltiples repeticiones por vocal. | Fitch (1997); Barreda & Nearey (2018); Bradlow (1995); Adank et al. (2004) |
| **5 (Media)** | [`src/phonetics.c`](file:///home/shifty/DEV/pronunciacion/src/phonetics.c) | **Feedback articulatorio acoplado en ejes sinérgicos $(\phi_1, \phi_2)$ + regla labial en $F_3$**: proyectar $(z_1, z_2)$ en $u_1 = (z_1-z_2)/\sqrt{2}$, $u_2 = (z_1+z_2)/\sqrt{2}$, y usar $z_3$ alto para indicar específicamente "protruir/redondear labios". Verificar `sd_f*_bark` contra el piso $\sigma_{\text{rep}}(F) = 0.423 F^{0.662}$. | Story (2005); Schroeder (1967); Fant (1960); Barreda & Nearey (2018) |
| **6 (Media)** | [`src/dsp.c`](file:///home/shifty/DEV/pronunciacion/src/dsp.c) & [`src/phonetics.c`](file:///home/shifty/DEV/pronunciacion/src/phonetics.c) | **Contorno tonal dinámico de Chao** ($F_0(t) \to T(\tau) \in [1,5]$ con filtro de octava y piso de 8 st) y **métricas extra de consonantes**: $F_{2,\text{onset}}$ (ecuaciones de locus), pico frontal y razón energía $<4\text{ kHz}$ vs $>4\text{ kHz}$ en fricativas, y muestreo $\pm 20\text{ ms}$ en diptongos. | Chao (1930); Sussman et al. (1993); Fant (1960); Pätzold & Simpson (1997) |
