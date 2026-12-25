# Pronunciación — Juez Acústico-Matemático de Fonética L2

Herramienta en desarrollo para aprender a pronunciar vocales, consonantes y tonos que no forman parte del inventario fonético nativo (L1) de una persona.

## Concepto central

En lugar de comparar la voz del usuario contra un promedio genérico (que falla por diferencias anatómicas como el largo del tracto vocal, sexo o rango tonal), el sistema funciona en tres etapas:

1. **Calibración en L1 (Muestras nativas):** El usuario graba unas pocas palabras o sonidos de su idioma nativo (por ejemplo, las 5 vocales del español `/i, e, a, o, u/`, la fricativa `/s/`, oclusivas `/p, t, k/` y su rango cómodo de tono $F_0$).
2. **Proyección Matemática (Anatomía $\rightarrow$ Objetivo L2):** A partir de esas muestras se extraen variables fisiológicas y acústicas del hablante (longitud efectiva del tracto vocal $\hat{L}$, dispersión formántica $\Delta F$, escala de normalización de Nearey/Lobanov, centro de gravedad de `/s/` y rango tonal en semitonos) y se proyectan mediante fórmulas matemáticas para **estimar exactamente cómo deberían sonar los fonemas del idioma objetivo (L2) en la boca de ese usuario específico**.
3. **El Juez Acústico:** Cuando el usuario intenta pronunciar el fonema L2, el sistema extrae sus parámetros acústicos (formantes $F_1, F_2, F_3$, momentos espectrales $M_1\text{–}M_4$, VOT, ecuaciones de locus, contorno tonal $T$) y evalúa la distancia matemática respecto a la región objetivo predicha, entregando feedback articulatorio accionable (por ejemplo: *"redondeá más los labios para bajar $F_3$"* o *"llevá la lengua más atrás para bajar el centro de gravedad"*).

## Idiomas iniciales de prueba

- **Chino Mandarín:** Contraste de sibilantes (`/s/` vs `/ʂ/` retrofleja vs `/ɕ/` alveolo-palatal), aspiración por VOT, vocales `/y/` (*ü*) y `/ɤ/`, y los 4 tonos léxicos.
- **Alemán:** Vocales anteriores redondeadas (`/yː, ʏ, øː, œ/` — *ü, ö*), contraste tensa/laja (espectro + duración), *ich-Laut* `[ç]` vs *ach-Laut* `[x]` y consonante uvular `[ʁ]`.

## Documentación

- [Investigación de fonética acústica y modelos matemáticos](docs/investigacion-fonetica-matematica.md): Bibliografía clásica (libros y papers), fórmulas de normalización y predicción L1 $\rightarrow$ L2, métricas para vocales y consonantes, y especificación de los casos de prueba para Mandarín y Alemán.
