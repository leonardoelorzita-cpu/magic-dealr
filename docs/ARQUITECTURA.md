# Magic Dealr: resumen técnico

Documento breve para revisar y afinar el plugin. Describe el estado actual del código (rama `matter-colours-physics`).

## 1. Estructura general

```
PluginProcessor ── entrada (ganancia suavizada) ── copia seca global
      │
      └─ FxChain: 10 módulos en el orden del usuario ── corte graves/agudos maestro (12 dB/oct)
                                                    ── mezcla global ── salida ── limitador ── análisis
PluginEditor ── tarjetas (ChainStrip) + barra CADENA (SignalFlow) + panel del módulo + macros
             └─ MatterVisualizer (física, 60 Hz) ── MatterScene (shader GLSL o render CPU)
```

- **JUCE 8 + CMake**, VST3 y Standalone. Todos los parámetros viven en un `AudioProcessorValueTreeState`. Los módulos leen sus parámetros con punteros atómicos (`getRawParameterValue`), sin locks en el hilo de audio.
- **Biblioteca de audio** (`MagicDealrLibrary/`, dentro del bundle VST3): 50 espacios con 2 micrófonos cada uno (100 respuestas de impulso) y 8 texturas de cinta. La generan `tools/SpaceGen` (salas por fuentes imagen y cola de Eyring, placas modales, muelles con cascadas allpass) y CMake la copia al compilar. `AssetLoader` la carga en un hilo de fondo y entrega el resultado al audio con un intercambio de punteros sin bloqueo.

## 2. Módulos DSP

Todos derivan de `FxModule` (`prepare / reset / process(buffer, n, ctx, amount) / getLatencySamples / getTailSeconds`).

| # | Módulo | Grupo | Núcleo DSP |
|---|---|---|---|
| 0 | bounces | movimiento | Disparador rítmico a tempo (rejilla del host) que reinyecta fragmentos con caída y rebote. |
| 1 | breaker | movimiento | Repetidor/gate por pasos: congelar, media velocidad, reversa, aplastar y paneo por carril. |
| 2 | pitch | movimiento | Transposición granular en tiempo real (semitonos y cents), modos doble/octavador/deslizamiento, formantes opcionales. Añade latencia. |
| 3 | saturation | color | Sobremuestreo 8x con FIR de rizado igual + waveshapers con **ADAA** (triodo con polarización de cátodo, tanh, algebraica, diodo, plegado). Ganancia automática opcional. |
| 4 | tape+noise | color | Histéresis Jiles-Atherton resuelta por RK4 a 4x; wow/flutter; ruido sintético o texturas de la biblioteca. |
| 5 | enhancer | color | Excitador de agudos con ADAA. |
| 6 | sparkless | espacio | Granular sobre búfer con mipmaps (granos agudos y cristalinos). |
| 7 | delay | espacio | 6 modos: limpio, cinta, ping-pong, lo-fi, BBD analógico (expansor ×16 en la envolvente) y difuso. |
| 8 | reverb | espacio | Convolución no uniforme (`dsp::Convolution`) con los IR de la biblioteca, ganancia 0.8, o FDN de 16 líneas de respaldo. |
| 9 | wider | salida | Ensanchador M/S con ancho suavizado y graves en mono por debajo de un corte. |

## 3. Orden de señal

- El orden por defecto es el de la tabla (0→9). El usuario lo cambia arrastrando tarjetas o los puntos de la barra **CADENA**. El botón **orden** ofrece las 6 permutaciones de grupos (Movimiento/Color/Espacio, con wider siempre al final) y el orden de fábrica.
- El orden se guarda empaquetado en un atómico (`pendingOrder`). Al cambiarlo, `FxChain` funde la cadena hacia la señal de entrada en 6 ms, intercambia el orden en silencio y vuelve a subir. No hay clics ni locks.
- **Módulo apagado = coste cero**: cuando su ganancia `on` ha llegado a 0, el módulo ni se procesa. Al encenderlo se hace `reset()` para que arranque limpio.
- **Compensación de latencia**: cada módulo con latencia (pitch, saturation, tape+noise) lleva su propia línea de retardo para la señal seca, alineada con la húmeda. Saturation y Tape+Noise reportan su latencia siempre, encendidos o apagados (414 muestras a 48 kHz): apagados son solo una línea de retardo. Así encenderlos o apagarlos no cambia la latencia y FL Studio no tiene que recalcular la compensación con la reproducción en marcha (no lo hace). Pitch suma sus 5760 muestras solo mientras está encendido; encenderlo o apagarlo mientras suena corta el audio hasta que se detiene y reanuda la reproducción.
- **Mezcla general**: la copia de la señal original se retrasa lo mismo que la cadena, con un fundido de 20 ms cuando cambia la latencia, para que la mezcla por debajo de 100 % no cancele frecuencias.

## 4. Suavizado, mezcla y ganancia

| Etapa | Cómo |
|---|---|
| Encendido/apagado de cada módulo | `SmoothedValue` de 20 ms, crossfade seco↔húmedo |
| `mezcla` por módulo | `SmoothedValue` de 30 ms, `out = dry + (wet − dry) · on · mix` |
| Cambio de orden | Fundido de 6 ms hacia la entrada de la cadena |
| entrada / salida / mezcla global | `SmoothedValue` por muestra (mezcla global: 30 ms) |
| Limitador de seguridad | Pico, ataque instantáneo, liberación 120 ms, techo −0.3 dBFS |

**Macros** (`Resources/data/macros.json`, `MacroMap::apply`): cada macro **suma** `profundidad × valor` a la `cantidad` de sus módulos, y el resultado se limita a 0..1.

| Macro | Destinos (profundidad) |
|---|---|
| color | saturation 0.6, tape 0.45, enhancer 0.35 |
| espacio | reverb 0.6, delay 0.45, sparkless 0.35, wider 0.3 |
| movimiento | breaker 0.55, bounces 0.35, pitch 0.2 |
| caos | bounces 0.6, sparkless 0.4, tape 0.25, breaker 0.2 |

Puntos a tener en cuenta para afinar:
- **La cantidad efectiva se calcula una vez por bloque.** No hay suavizado común por muestra. Algunos módulos sí la suavizan dentro (drive de saturation, ancho de wider, tamaño de reverb), pero otros la usan directamente por bloque (pitch, breaker, bounces). Con bloques grandes y automatizaciones rápidas puede haber escalones. Mejora sugerida: un `SmoothedValue` de unos 20 ms sobre `c.amount` en `FxChain::runModule`.
- **Las macros no compensan ganancia.** Solo saturation tiene ganancia automática: compara la envolvente de entrada con la de salida, limita la corrección a 0.2–2.0 y la suaviza en 150 ms. Delay, reverb, enhancer y tape pueden subir el nivel al empujar una macro, y el limitador final es solo una red de seguridad. Mejoras sugeridas: tablas de compensación por módulo o una compensación de sonoridad (RMS/LUFS corto) en las macros.
- Las macros son lineales y aditivas. Si se quiere una respuesta más musical, cada destino podría llevar su propia curva (exponencial o en S).

## 5. CÁMARA DE MATERIA

### Datos de entrada (hilo de UI, 60 Hz)

- **Audio**: el procesador publica en atómicos 3 bandas (graves/medios/agudos), el nivel y el nivel L/R de la salida, y las mismas bandas y nivel de la **entrada** (después de la ganancia de entrada, antes de la cadena). El visualizador los sigue con envolventes de ataque y liberación separadas.
- **Estado de los efectos**: `PluginEditor::updatePhysics` reúne en `Physics` la cantidad × mezcla de cada módulo encendido, su posición en la cadena y sus parámetros clave. Por ejemplo: semitonos de pitch, congelar/reversa/paneo de breaker, golpes de bounces, calor de saturation, wow/flutter, feedback del delay, niebla de la reverb, polaridad y graves mono de wider, y **fragmentación** = 0.55·bounces + 0.35·caos + 0.3·sparkless.

### Física (`MatterVisualizer::step`)

1. **Brillo espectral** (centroide barato) **de la entrada**: `(0.1·graves + 0.55·medios + 1.0·agudos) / suma`, normalizado a 0..1. En silencio tiende a 0.35. Los efectos no cambian de qué está hecha la materia; solo la desplazan las leyes de brillo (`Physics::brightShift`, cantidad × mezcla de cada uno): pitch `0.5·semitonos/24`, sparkless `0.3·tono/24`, enhancer `0.25·(aire + presencia)/2`, y el corte maestro de agudos oscurece hasta `−0.5` a 4 octavas por debajo de 20 kHz.
2. **Densidad** = pitch + (brillo − 0.45)·1.1. La materia grave pesa: se hunde, es más lenta y está más amortiguada. La brillante es ligera: flota, es nerviosa y tiene más flujo.
3. **Volumen con muelle**: el objetivo es `0.3 + 1.2·nivel^0.6`. El muelle es subamortiguado (k ≈ 70, menor si la materia pesa) y cada transitorio (envolvente rápida por encima de la lenta) le da un golpe hacia fuera. El resultado: la masa se contrae mucho en silencio y se infla y rebota con cada golpe. Su escala varía entre 0.15 y 2.3.
4. **Cúmulo de 7 núcleos** de tamaño parecido. Cada uno:
   - busca su posición en una esfera de Fibonacci que gira despacio; el radio crece con la fragmentación y con el silencio;
   - lo arrastra un **campo curl** analítico de 2 octavas. Al no tener divergencia, hace remolinos sin colapsar la masa. Su fuerza depende de medios + ligereza + fragmentación;
   - se repele de los demás núcleos a corta distancia y tiene amortiguamiento.
   Con wider, los núcleos pares van a la derecha y los impares a la izquierda (mitosis). Cada grupo se hincha con su canal, y con graves mono aparecen un centro y un puente.
5. Los demás sistemas siguen igual: gotas de bounces, esquirlas de sparkless, fantasmas del delay, chispas, congelación de breaker y niebla de la reverb.

### Render (`MatterScene`)

- **GPU**: shader GLSL 1.10 que hace raymarching de un SDF de metaballs unidas con *smooth-min*. Antes de evaluarse, el espacio se deforma con un *warp* tipo curl (`uMatter.y`). La calidad es adaptativa (`uQuality`: pasos y paso de volumen según el tiempo de cuadro).
- **Material** (`uMatter.x` = brillo): va de **obsidiana/grafito** (cuerpo casi negro, reflejos sobrios) a **blanco fantasma** (cuerpo translúcido claro, Fresnel y especular más fuertes, brillo interno y halo luminoso).
- **Color de los efectos**: cada efecto aporta una "vena" (ruido en capas). En cada punto domina la vena más fuerte (softmax `exp(12·vena)`), así los colores no se promedian en un centro marrón. Además hay tinte dicroico (iridiscencia) y un borde Fresnel con el color del efecto más presente.
- **Teñir y reescalar**: los efectos tiñen el cuerpo, pero su luminancia no puede pasar de 1.15 veces la del material sin efectos; si la pasa, el color se escala hacia abajo conservando el tono. Halo, niebla y fantasmas se multiplican por `mix(0.35, 1, brillo)`. Así un grave sigue oscuro con cualquier número de efectos. La prueba exige que, con saturation, delay, reverb y wider, la diferencia grave/agudo conserve al menos el 70 % de la de sin efectos, medida solo sobre los píxeles de materia (`MatterStats`) y promediada en 10 fotogramas.
- **CPU**: `renderCpu` replica el shader línea a línea. Lo usan las pruebas, el snapshot y el respaldo sin OpenGL. La paridad se comprueba renderizando el mismo `Scene` en GPU (Mesa EGL): diferencia media ≈ 1.8/255.

## 6. Verificación

- `tests/DspTests.cpp`: 2754 comprobaciones. Incluyen null test, aliasing (Blackman-Harris, −87 dB en banda audible), niveles de tape/BBD, convolución, cada ley de la cámara, inyección de color, y las nuevas leyes de materia: sub → obsidiana, aire → blanco, se hunde/flota, el silencio contrae, la fragmentación separa.
- `pluginval` con exigencia 5 en local y en CI (Windows).
- `tools/Snapshot`: capturas de la UI y de la cámara con `--tone sub|bright`, `--quiet` y `--set param=valor`. Con `--scene` exporta los uniforms para comparar GPU y CPU.

## 7. Deuda de accesibilidad conocida

**Harbor Blue no cumple WCAG 4.5:1 en texto secundario ni tenue.** Es una decisión consciente (diciembre 2026), no un descuido: se prefirió conservar el azul medio del skin. Sus superficies se oscurecieron solo un 3 %, y el punto de las perillas se aclaró a `#FBF6EE`.

Contraste medido sobre las tarjetas, peor caso entre `face` y `faceLight`:

| Nivel | Color | Contraste | WCAG |
| --- | --- | --- | --- |
| Texto principal | `#F5ECDC` | 4.65:1 | cumple 4.5:1 |
| Texto secundario | `#D8CBB2` | 3.40:1 | no cumple 4.5:1 |
| Texto tenue | `#A9B6C6` | 2.65:1 | no cumple 4.5:1 |
| Punto de perilla (ya no se dibuja) | `#FBF6EE` | 3.33:1 | cumple 3:1 |

Cumplir en los tres niveles exige oscurecer las superficies ~35 %, o dejar un solo color de texto. Los otros tres skins no tienen esta excepción. Para que los diez colores de efecto sigan distinguiéndose en este skin (`tools/palette_check.py`), el tono de wider pasó de `#BF6BFF` a `#C36BFF` en todos los skins. Es un cambio perceptible, aunque pequeño, y aceptado de forma consciente. Con el indicador de las perillas convertido en arco de valor, el punto (`knobDot`) ya no se dibuja; el arco usa el color del efecto o el acento, aclarado u oscurecido hasta 3:1 sobre las tarjetas.
