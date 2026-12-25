# Textos Adeudados y Lista de Cross-Referencing

Registro vivo de:
1. **Textos planificados en [`bibliografia.md`](file:///home/shifty/DEV/pronunciacion/docs/bibliografia.md) que todavía no tenemos en PDF / no se leyeron.**
2. **Capítulos pendientes de lectura profunda en los 3 libros escaneados que ya están en `refs/biblio/`.**
3. **Textos nuevos descubiertos por *cross-referencing*** dentro de la bibliografía leída que aportarían fórmulas, tablas o datos clave para el juez fonético en C11.

---

## 1. Textos de `bibliografia.md` aún no leídos (faltan los PDFs)

### Prioridad ALTA (impacto directo en normas de Mandarín, fricativas y oclusivas)

- [ ] **Lee, W.-S., & Zee, E. (2003).** *Standard Chinese (Beijing).* Journal of the International Phonetic Association, 33(1), 109–112. DOI: `10.1017/S0025100303001208`.
  - **Por qué urge:** Es nuestra fuente primaria para verificar y completar las normas de **Chino Mandarín** (vocales `/i, y, ɤ, u, a/` y apicales `/ɹ̩, ɻ̩/`, consonantes aspiradas/no aspiradas y sibilantes `/s, ʂ, ɕ/`) en `src/phonetics.c`, equivalente al Kiel Corpus para alemán.
- [ ] **Jongman, A., Wayland, R., & Wong, S. (2000).** *Acoustic characteristics of English fricatives.* JASA, 108(3), 1252–1263. DOI: `10.1121/1.1288413`.
  - **Por qué urge:** Define el protocolo estándar de **momentos espectrales ($M_1\text{–}M_4$)**, amplitud normalizada y transiciones de $F_2$ para clasificar fricativas (base directa de `dsp_spectral_moments` y la evaluación de `/s, ʂ, ɕ, ʃ, ç, x/`).
- [ ] **Forrest, K., Weismer, G., Milenkovic, P., & Dougall, R. N. (1988).** *Statistical analysis of word-initial voiceless obstruents: Preliminary data.* JASA, 84(1), 115–123. DOI: `10.1121/1.396977`.
  - **Por qué urge:** Introduce el uso de los 4 momentos espectrales en el *burst* de oclusivas sordas `/p, t, k/` (complemento necesario cuando el VOT largo degrada la ecuación de locus de Sussman).
- [ ] **Lisker, L., & Abramson, A. S. (1964).** *A cross-language study of voicing in initial stops: Acoustical measurements.* Word, 20(3), 384–422. DOI: `10.1080/00437956.1964.11659830`.
  - **Por qué urge:** Tablas cross-lingüísticas de **VOT** (incluye español, inglés, cantonés y otras lenguas) para calibrar umbrales de `/p, t, k/` (L1 español, VOT corto) vs. `/pʰ, tʰ, kʰ/` (alemán y mandarín, VOT largo).
- [ ] **Shadle, C. H. (1991).** *The effect of geometry on source mechanisms of fricative consonants.* Journal of Phonetics, 19(3–4), 409–424. DOI: `10.1016/S0095-4470(19)30332-8`.
  - **Por qué urge:** Relaciona geometría de constricción y obstáculo dental con picos y pendientes espectrales en fricativas; permite dar feedback articulatorio físico para `/s, ʂ, ɕ, ç, x/`.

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

## 2. Secciones pendientes de libros escaneados que YA están en `refs/biblio/`

Estos tres libros ya fueron catalogados e inspeccionados en sus fórmulas principales, pero al ser escaneos sin OCR completo quedaron capítulos específicos pendientes de lectura profunda:

### 2.1 Stevens, K. N. (1998/2000) — *Acoustic Phonetics* (`refs/biblio/Acoustic Phonetics (1999 2000) -- Kenneth N. Stevens.pdf`)
- [ ] **Prioridad ALTA — Cap. 6 (pp. 257–322, PDF pp. 257–322):** Sec. 6.5.3 ($F_2'$ equivalente, pp. 289–290), redondeamiento vocálico (pp. 290–294) y **contraste tenso/laxo** (pp. 294–299, directo para alemán).
- [ ] **Prioridad ALTA — Cap. 8 (pp. 379–485, PDF pp. 379–485):** Fricativas `/s/` (pp. 398–403), `/ʃ/` (pp. 403–411), africadas (pp. 412–422) y **oclusivas sordas aspiradas / VOT** (pp. 451–465).
- [ ] **Prioridad ALTA — Cap. 3 (pp. 127–202, PDF pp. 130–204):** Anchos de banda (pp. 153–167), resonancias acopladas de dos tubos (pp. 142–148) y efecto de paredes/glotis en $F_1$.
- [ ] **Prioridad MEDIA — Cap. 4 (pp. 225–242, PDF pp. 227–244):** **JNDs de frecuencia formántica y $F_0$** (pp. 225–228) y centro de gravedad espectral (pp. 238–241).
- [ ] **Prioridad MEDIA — Cap. 7 (pp. 323–378) y Cap. 9 (pp. 535–544):** Transiciones de oclusivas no aspiradas y líquida retrofleja `/r/` (referencia para `/ɻ/` mandarín).

### 2.2 Nearey, T. M. (1978) — *Phonetic Feature Systems for Vowels* (`refs/biblio/Nearey1978_compressed.pdf`)
- [ ] **Prioridad ALTA — Sec. 4.3 (pp. 152–163, PDF pp. 164–175):** *Criticism of Constant Ratios* — cuantifica el error residual de `CLIH` (Nearey-2) y `CLIH2` (Nearey-1) ante el escalado no uniforme H/M/niños (directo para decidir si agregar corrección por sexo o factores $k$ de Fant).
- [ ] **Prioridad MEDIA — Sec. 4.2 (pp. 147–151, PDF pp. 159–163) y Sec. 4.4 (pp. 164–170, PDF pp. 176–182):** ANOVA de dos vías sobre $G_1, G_2$ y transformaciones potencia (*Voc-transformations*).

### 2.3 Chiba, T., & Kajiyama, M. (1941/1958) — *The Vowel: Its Nature and Structure* (`refs/biblio/chiba_kajiyama_1941_the_vowel.pdf`)
- [ ] **Prioridad BAJA-MEDIA — Cap. XI Sec. 47–48 (pp. 131–148, PDF pp. 78–87) y Cap. XIII Sec. 57 (pp. 193–216, PDF pp. 110–121):** Derivación de Webster y *Space Pattern Theory* (ya se extrajo lo esencial: Sec. 49 perturbación/umlauts alemanes y Sec. 56 razones $d_m/d_p$ H/M/niños).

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
