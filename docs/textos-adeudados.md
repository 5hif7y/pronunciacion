# Textos Adeudados y Lista de Cross-Referencing

Registro vivo de:
1. **Textos planificados en [`bibliografia.md`](file:///home/shifty/DEV/pronunciacion/docs/bibliografia.md) que todavía no tenemos en PDF / no se leyeron.**
2. **Capítulos pendientes de lectura profunda en los 3 libros escaneados que ya están en `refs/biblio/`.**
3. **Textos nuevos descubiertos por *cross-referencing*** dentro de la bibliografía leída que aportarían fórmulas, tablas o datos clave para el juez fonético en C11.

---

## 1. Textos de `bibliografia.md` aún no leídos (faltan los PDFs)

### Prioridad ALTA (únicos huecos cuantitativos aún abiertos en `src/phonetics.c`)

- [x] **Lee, W.-S., & Zee, E. (2003).** *Standard Chinese (Beijing).* JIPA 33(1), 109–112.
- [x] **Zee, E., & Lee, W.-S. (2001).** *An acoustical analysis of the vowels in Beijing Mandarin.* Eurospeech 2001, 643–646. *(Leído completo; tablas exactas $n=50$ de `/i, y, ɤ, u, a, ɹ̩, ɻ̩, əɚ/` integradas en `src/phonetics.c`.)*
- [x] **Svantesson, J.-O. (1983).** *Acoustic analysis of Chinese fricatives and affricates.* Lund Working Papers 25, 195–211 (`felix,+Journal+manager,+1983.25_13.pdf`), **Li & Gu (2015)** (*INTERSPEECH 2015*), **Lee (2008)** (*ISSP 2008*), **Hamann (2002)** y **Halle & Stevens (1997)** (en *Fujimura Festschrift*). *(Leídos completos; rangos de `/s, ʂ, ɕ/` y contraste apical vs. anterodorsal integrados.)*
- [x] **Jongman, A., Wayland, R., & Wong, S. (2000).** *Acoustic characteristics of English fricatives.* JASA 108(3), 1252–1263.
- [x] **Forrest, K., Weismer, G., Milenkovic, P., & Dougall, R. N. (1988).** *Statistical analysis of word-initial voiceless obstruents.* JASA 84(1), 115–123. *(Leído completo; protocolo burst 40 ms + Bark ponderado en sibilantes integrado en `src/dsp.c`.)*
- [x] **Lisker, L., & Abramson, A. S. (1964).** *A cross-language study of voicing in initial stops.* Word 20(3), 384–422.
- [x] **Shadle, C. H. (1991).** *The effect of geometry on source mechanisms of fricative consonants.* J. Phonetics 19, 409–424; y **Badin & Fant (1989)** (*Eurospeech 1989*).
- [x] **Boersma, P. (1993).** *Accurate short-term analysis of F0 and HNR.* IFA Proc. 17, 97–110 (`Proceedings_1993.pdf`). *(Leído completo; $r_a/r_w$ + Viterbi DP integrado en `src/dsp.c`.)*
- [x] **Morrison, G. S., & Nearey, T. M. (2006).** *A cross-language vowel normalisation procedure.* Canadian Acoustics 34(3), 94–95.
- [x] **Klatt, D. H. (1980).** *Software for a cascade/parallel formant synthesizer.* JASA 67(3), 971–995. *(Leído completo; sintetizador cascada/paralelo implementado en `src/synth.c`.)*
- [x] **Hillenbrand, J. et al. (1995).** *Acoustic characteristics of American English vowels.* JASA 97(5), 3099–3111. *(Leído completo; Tabla V usada como benchmark en `tests/test_dsp_phonetics.c`.)*
- [ ] **Corpus cuantitativo de fricativas del alemán (`/ç, x/`)** (ej. Jassem 1968 / Jannedy & Weirich 2017): `Jongman (2000)` cubre solo inglés y `Badin & Fant (1989)` solo francés (`f, s, ʃ`), así que `ref_cog_hz` y `ref_peak_hz` de `/ç, x/` siguen pendientes de validación empírica en corpus alemán.
- [ ] **Martínez Celdrán, E., & Fernández Planas, A. M. (2007/2013), Caps. 2 y 4** *(o corpus español con $F_3$ y $F_4$)*: el PDF `27422_Manual de fonetica espanola.pdf` resultó ser solo una muestra editorial del Cap. 1 (pp. 13–30); siguen pendientes valores empíricos de $F_3/F_4$ del español (Bradlow 1995 solo publica $F_1/F_2$).

### Prioridad MEDIA (complementos de referencia y validación)

- [ ] **Sussman, H. M., McCaffrey, H. A., & Matthews, S. A. (1991).** *An investigation of locus equations as a source of relational invariance for stop place categorization.* JASA, 90(3), 1309–1325. DOI: `10.1121/1.400167`.
  - **Por qué interesa:** Paper fundacional previo a Sussman (1993) con 100% de clasificación de `[b, d, g]` usando $(k, c)$ y metodología detallada de medición de $F_{2,\text{onset}}$.
- [ ] **Watt, D., & Fabricius, A. (2002).** *Evaluation of a technique for improving the mapping of multiple speakers' vowel spaces in the F1~F2 plane.* Leeds Working Papers in Linguistics and Phonetics, 9, 159–173.
  - **Por qué interesa:** Normalización por centroide del triángulo `/i, a, u/` ($S$-centroid), útil como alternativa liviana para calibración de 3 vocales.
- [ ] **Martínez Celdrán, E., & Fernández Planas, A. M. (2007 / 2013).** *Manual de fonética española: Articulaciones y sonidos del español.* Ariel.
  - **Por qué interesa:** Normas más amplias del español L1 (hombres y mujeres, consonantes `/s/` y oclusivas `/p, t, k/` con VOT real en español) para no depender solo de los 4 hombres madrileños de Bradlow (1995).
- [ ] **Ladefoged, P., & Maddieson, I. (1996).** *The Sounds of the World's Languages.* Blackwell.
- [ ] **Kent, R. D., & Read, C. (2002).** *The Acoustic Analysis of Speech* (2nd ed.). Singular / Thomson Learning.
- [ ] **Johnson, K. (2012).** *Acoustic and Auditory Phonetics* (3rd ed.). Wiley-Blackwell.

---

## 2. Secciones de libros escaneados que YA están en `refs/biblio/`

*(Lectura visual completada en todos los capítulos prioritarios de Stevens, Nearey y Chiba & Kajiyama; resultados volcados en [`resumen-bibliografia.md`](file:///home/shifty/DEV/pronunciacion/docs/resumen-bibliografia.md).)*

### 2.1 Stevens, K. N. (1998/2000) — *Acoustic Phonetics* (`refs/biblio/Acoustic Phonetics (1999 2000) -- Kenneth N. Stevens.pdf`)
- [x] **Cap. 6 (pp. 289–302):** Sec. 6.6 redondeamiento vocálico ($\Delta F_3 = 600\text{–}900\text{ Hz}$), Sec. 6.7 contraste tenso/laxo y Sec. 6.8 acoplamiento subglótico ($1400\text{–}1800\text{ Hz}$).
- [x] **Cap. 8 (PDF pp. 398–422 y 451–466):** Fricativas `/s/` y `/ʃ/` (Tablas 8.2–8.3), africada `/tʃ/` (3 fases) y oclusivas sordas aspiradas / VOT + perturbación de $F_0$.
- [x] **Cap. 3 (PDF pp. 153–169):** Anchos de banda (Tabla 3.1), pérdidas por radiación/paredes/glotis y piso físico $F_{1c} \approx 180\text{–}190\text{ Hz}$.
- [x] **Cap. 4 (PDF pp. 227–232 y 238–244):** JNDs de frecuencia formántica, duración y orden temporal ($15\text{–}20\text{ ms}$), integración $3.5\text{ Bark}$ y $F_2'$.
- [ ] **Prioridad BAJA — Cap. 7 (pp. 323–378) y Cap. 9 (pp. 535–544):** Transiciones de oclusivas no aspiradas y líquida retrofleja `/r/` (referencia adicional para `/ɹ̺/` mandarín).

### 2.2 Nearey, T. M. (1978) — *Phonetic Feature Systems for Vowels* (`refs/biblio/Nearey1978_compressed.pdf`)
- [x] **Sec. 4.2, 4.3 y 4.4 (PDF pp. 159–195):** ANOVA de dos vías sobre $G_1, G_2$, crítica a razones constantes sobre 7 corpus y *Voc-transformations* de Box–Cox (demostración matemática de que `log` puro supera en individuos a correcciones no uniformes).

### 2.3 Chiba, T., & Kajiyama, M. (1941/1958) — *The Vowel: Its Nature and Structure* (`refs/biblio/chiba_kajiyama_1941_the_vowel.pdf`)
- [x] **Cap. XI Sec. 47–48 (Libro pp. 132, 143–148) y Cap. XIII Sec. 57 (Libro pp. 192–201):** Ecuación de Webster, serie impar $1:3:5:7$, resonancia laríngea fija ($\sim 3200\text{ Hz}$), *Space Pattern Theory*, factor niño/adulto $\approx 1.7$ y límite $F_0 > 400\text{ Hz}$.

---

## 3. Textos de interés por *Cross-Referencing*

Artículos y libros citados dentro de la bibliografía ya digerida que resultan especialmente valiosos para resolver problemas concretos del proyecto:

### Prioridad ALTA (resuelven limitaciones concretas detectadas en nuestra lectura)

| Referencia | Citado en | Por qué interesa para el proyecto |
|---|---|---|
| **Fant, G. (1966 / 1975).** "A Note on Vocal Tract Size Factors and Non-Uniform F-Pattern Scaling" (*STL-QPSR* 4/1966, 22–30) y "Non-uniform vowel normalization" (*STL-QPSR* 2–3/1975, 1–19). | Lobanov (1971), Wakita (1977), Nearey (1978), Stevens (1998) | Define los factores $k_n$ específicos por vocal/formante que corrigen la asimetría anatómica faringe/boca ($+25\%$ vs $+10\%$) entre hombres y mujeres que Nearey-2 uniforme no captura. |
| **Morrison, G. S., & Nearey, T. M. (2006).** "A cross-language vowel normalisation procedure." *Canadian Acoustics*, 34, 94–95. | Barreda & Nearey (2018) | Trata exactamente nuestro problema central: **normalización vocálica entre lenguas distintas (L1 $\to$ L2)** sin sesgo de base de articulación. |
| **Kathiresan, T., Maurer, D., Suter, H., & Dellwo, V. (2017).** "Enhancing the objectivity of interactive formant estimation: Introducing Euclidean distance measure and numerical conditions for numbers and frequency ranges of formants." *Proc. ESSV 2017*, 130–137. | Gao et al. (2020) | Fuente original del algoritmo multi-orden LPC Burg ($p \in \{10, 12, 14\}$) con tablas de rangos fisiológicos por vocal y sexo; implementable directo en `src/dsp.c`. |
| **Flanagan, J. L. (1955, 1957).** "Difference limen for vowel formant frequency" (*JASA* 27, 613–617) y "Difference limen for formant amplitude" (*JASA* 29, 533–534). | Fant (1960), Stevens (1998) | Establece los umbrales diferenciales perceptuales (JND $\approx 3\%\text{–}5\%$) para calibrar científicamente las tolerancias de Mahalanobis y el umbral de aprobación en `src/phonetics.c`. |
| **Halle, M., & Stevens, K. N. (1991).** "The postalveolar fricatives of Polish." (en *Music, Language, Speech and Brain*, Macmillan, pp. 176–193). | Stevens (1998) | Modelo acústico-articulatorio del contraste sibilante **alveolopalatal `/ɕ/` vs. retrofleja `/ʂ/`**, directamente trasladable al Mandarín (`x` vs. `sh` vs. `s`). |
| **Badin, P. (1989).** "Acoustics of voiceless fricatives: Production theory and data." *STL-QPSR* 3/1989, 33–55; y **Shadle, C. (1985).** *The acoustics of fricative consonants*, MIT RLE Tech. Report 506. | Stevens (1998) | Modelado cuantitativo de espectros y ceros de fricativas sordas `/s, ʃ, ç, x/` para mejorar la clasificación en `src/dsp.c` más allá del CoG único. |
| **House, A. S., & Stevens, K. N. (1958).** "Estimation of formant band widths from measurements of transient response of the vocal tract." *J. Speech Hear. Res.*, 1, 309–315. | Fant (1960) | Datos empíricos precisos de anchos de banda ($B_1, B_2, B_3$) para diseñar filtros de rechazo de polos espurios en LPC Burg (`src/dsp.c`). |
| **Meyer, P., Wilhelms, R., & Strube, H. W. (1989).** "A quasiarticulatory speech synthesizer for German language running in real time." *JASA*, 86, 523–539. | Story (2005) | Modos articulatorios específicos del **alemán** (incluyendo `/yː, ʏ, øː, œ/`), cubriendo el vacío que Story (2005) señala al usar solo inglés americano. |

### Prioridad MEDIA (mejoras de precisión perceptual, dinámica vocálica y robustez)

| Referencia | Citado en | Por qué interesa para el proyecto |
|---|---|---|
| **Peterson, G. E., & Barney, H. L. (1952)** (*JASA* 24, 175–184) y **Hillenbrand, J. et al. (1995)** (*JASA* 97, 3099–3111). | Fitch (1997), Nearey (1978), Barreda & Nearey (2018), Strange et al. (1996) | Datasets benchmark estándar (hombres, mujeres, niños) para tests unitarios de normalización VTL/Nearey en `tests/test_dsp_phonetics.c`. |
| **Strange, W., & Bohn, O.-S. (1998).** "Dynamic specification of coarticulated German vowels: Perceptual and acoustical studies." *JASA*, 104(1), 488–504. | Gao et al. (2020), Mayr & Escudero (2010) | Cambio espectral inherente (VISC) en vocales alemanas tensas vs. laxas; útil si pasamos de medición estática a trayectorias $F_1(t), F_2(t)$. |
| **Strange, W., Bohn, O.-S., Trent, S. A., & Nishi, K. (2004, 2005).** *JASA* 115 (1791–1807) y 118 (1751–1762). | Mayr & Escudero (2010) | Versión completa con tablas acústicas detalladas de los estímulos de alemán del norte del estudio preliminar Strange et al. (1996). |
| **Morrison, G. S. (2008, 2009).** "L1 Spanish speakers' acquisition of the English /i/-/ɪ/ contrast I & II." *Language and Speech*, 51 & 52. | Mayr & Escudero (2010) | Estudia específicamente cómo **hispanohablantes L1** adquieren contrastes tenso-laxo usando duración vs. calidad espectral. |
| **Syrdal, A. K., & Gopal, H. S. (1986).** "A perceptual model of vowel recognition based on the auditory representation of American English vowels." *JASA*, 79, 1086–1100. | Adank et al. (2004), Stevens (1998) | Base de las fronteras perceptuales en Bark ($B_1 - B_0 \le 3$, $B_3 - B_2 \le 3$) como verificación diagnóstica auxiliar. |
| **Carlson, R., Granström, B., & Fant, G. (1970)** (*STL-QPSR* 2–3, 19–35) y **Chistovich, L. A., & Lublinskaya, V. V. (1979)** (*Hearing Research* 1, 185–195). | Stevens (1998) | Definición del segundo formante efectivo **$F_2'$** y el umbral auditivo de integración de **3.5 Bark** entre formantes cercanos (clave en `/i, y, ø/`). |
| **Sondhi, M. M., & Schroeter, J. (1987).** "A hybrid time-frequency domain articulatory speech synthesizer." *IEEE Trans. ASSP*, 35(7), 955–967. | Story (2005) | Formulación completa en matrices ABCD **con pérdidas** (paredes cedentes, viscosidad, conducción térmica y radiación) si implementamos un simulador directo de tracto vocal en C11. |
| **Stevens, K. N., & House, A. S. (1955, 1956).** *JASA* 27 (484–493) y 28 (578–585). | Fant (1960), Schroeder (1967) | Modelo paramétrico de 3 parámetros del tracto vocal ($x_0, r_0, A/l$) y nomogramas para feedback articulatorio cuantitativo. |
| **Disner, S. F. (1980, 1983).** "Evaluation of vowel normalization procedures" (*JASA* 67, 253–261) y *UCLA Working Papers in Phonetics* 58. | Adank et al. (2004), Bradlow (1995), Pätzold & Simpson (1997) | Normalización vocálica cross-lingüística y base de articulación en lenguas germánicas (incluye alemán). |
| **Ryalls, J. H., & Lieberman, P. (1982).** "Fundamental frequency and vowel perception." *JASA*, 72, 1631–1634; y **Diehl, R. L. et al. (1996).** *J. Phonetics* 24, 187–208. | Fitch (1997), Pätzold & Simpson (1997) | Degradación de estimación formántica con $F_0$ alto (importante para voces femeninas y **Tono 1 `[55]` del mandarín**). |
| **Turner, R. E. et al. (2009).** "A statistical, formant-pattern model for segregating vowel type and vocal-tract length in developmental formant data." *JASA*, 125, 2374–2386. | Barreda & Nearey (2018) | Validación estadística del escalado por factor único de VTL pese a variaciones boca/faringe. |
| **Nearey, T. M., & Assmann, P. F. (2007).** "Probabilistic 'sliding-template' models for indirect vowel normalization." En *Experimental Approaches to Phonology*, OUP, 246–269. | Barreda & Nearey (2018) | Permite estimar $\psi_s$ (escala del hablante) incluso desde habla libre sin etiquetas vocálicas previas. |

### Prioridad BAJA (referencias complementarias o históricas)

- [ ] **Fant, G. (1959).** "Acoustic analysis and synthesis of speech with applications to Swedish." *Ericsson Technics*, 1, 3–108. *(Vocales anteriores redondeadas suecas `/y, ø/` y derivación de $k_{rg}$.)*
- [ ] **Hughes, G. W., & Halle, M. (1956)** (*JASA* 28, 303–310) y **Halle, M., Hughes, G. W., & Radley, J. P. (1957)** (*JASA* 29, 107–116). *(Espectros clásicos de fricativas y explosiones oclusivas.)*
- [ ] **Blumstein, S. E., & Stevens, K. N. (1979, 1980).** *JASA* 66 (1001–1017) y 67 (648–662). *(Plantillas espectrales invariantes del burst de oclusivas.)*
- [ ] **Story, B. H. (2005).** "A parametric model of the vocal tract area function for vowel and consonant simulation." *JASA*, 117, 3231–3254. *(Extensión de modos sinérgicos a consonantes.)*
- [ ] **Paige, A., & Zue, V. W. (1970)** (*IEEE Trans. AU-18*, 268–270) y **Wakita, H. (1973)** (*IEEE Trans. AU-21*, 417–427). *(Inversión directa LPC $\to$ función de área.)*
- [ ] **Moore, B. C. J., & Glasberg, B. R. (1983).** *JASA*, 74, 750–753. *(Ancho de banda ERB para resolución de $F_0 < 500\text{ Hz}$ en tonos del mandarín.)*
- [ ] **Escudero, P. (2005).** *Linguistic perception and second language acquisition.* Tesis doctoral, Utrecht University (LOT 113). *(Modelo L2LP completo.)*
- [ ] **Barry, W. J. (1995).** "Schwa vs. schwa + /r/ in German." *Phonetica*, 52, 228–235; y **Fischer-Jørgensen, E. (1990).** *Phonetica*, 47, 99–140. *(Detalles de `/ə/-/ɐ/` y $F_0$ intrínseca en alemán.)*
- [ ] **Ladefoged, P., & Broadbent, D. E. (1957).** *JASA*, 29, 98–104; **Goldstein, U. G. (1980)** (MIT PhD); **Miller, J. D. (1989)** (*JASA* 85, 2114–2134); **Mendez, A. (1982)** (*Lang. & Speech* 25, 191–197).
