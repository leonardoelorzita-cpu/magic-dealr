# Magic Dealr — by w Dealr

**Multiefectos creativo** que transforma cualquier sonido: voces, melodías, instrumentos, samples y más. Añade color, textura, ambiente o movimiento, desde un toque sutil hasta convertir el sonido en algo nuevo.
Plugin **VST3 Effect** (+ app **Standalone** para pruebas) hecho en **C++ / JUCE / CMake**, pensado para **FL Studio**.

> Estado: los **10 efectos procesan audio de verdad** (motor completo). Faltan pulido y más presets.

---

## Los 10 efectos

| Grupo | Efecto | Cómo está hecho |
|---|---|---|
| Movement | **Bounces** | Graba sin parar (12 s). En cada paso de la rejilla tira los dados (amount = probabilidad) y atrapa el trozo que acaba de sonar: **bounce** (repeticiones que se aceleran y caen en volumen, tono y brillo), **stutter**, **loop**, **burst** (ráfaga de golpes mínimos con octavas y quintas) o **drop** (tape stop o reversa). Ventanas de 2 ms, ducking del original, historial para no repetir combinaciones y **candado de semilla**: con lock, los mismos rebotes en la misma posición musical en cada reproducción y exportación |
| Movement | **Breaker** | Tres carriles a tempo (1 tiempo a 4 compases): volumen (pump, corcheas, offbeat, trance gate, tresillos, stutter final, chop), paneo (negras, corcheas, círculo, barrido, ping aleatorio) y tiempo (half-time, reversa, tape stop, repeat) con swing y suavizado |
| Movement | **Pitch** | Transposición espectral de alta calidad (**Signalsmith Stretch**, MIT) con preservación de formantes, timbre, cents, glide y modos shift / octaver / double. Su latencia se reporta a FL Studio |
| Color | **Saturation** | **Oversampling 8x de fase lineal** (FIR equiripple) + **anti-aliasing por antiderivada (ADAA)** en cada curva: el aliasing audible queda ~87 dB bajo los armónicos. **Válvula** = etapa de triodo con conducción de rejilla y **bias que se desplaza con la dinámica** (respira con la música); cinta, diodo, pliegue y bits; pre-énfasis/de-énfasis, bias para armónicos pares, tono, low cut previo y auto gain por RMS |
| Color | **Tape+Noise** | **Histéresis magnética Jiles-Atherton** (Runge-Kutta 4, oversampling 4x) con pre/de-énfasis de grabación, wow (con deriva analógica) y flutter, head bump y roll-off según la velocidad (7.5/15/30 ips), tape stop, y ruido en vivo o **texturas de la biblioteca** (cinta 15 ips, casete, vinilo, vinilo polvoso, vinilo gastado, shellac 78 rpm, zumbido 50 Hz, radio AM) que se apartan cuando suena la señal |
| Color | **Enhancer** | Cuerpo (shelf + armónicos de graves), claridad (corte dinámico del barro 250–500 Hz), presencia dinámica y aire (excitador armónico + shelf); los dos generadores de armónicos con ADAA |
| Space | **Sparkless** | Motor granular real: buffer de 4 s con feedback y freeze, hasta **64 granos** con ventana Hann, posición, spray, pitch, octavas/quintas aleatorias, reversa, paneo y rejilla a tempo opcional; lectura con **mipmaps** (copias filtradas) para que los granos transpuestos hacia arriba no generen aliasing |
| Space | **Delay** | Líneas estéreo con interpolación cúbica y glide, a tempo o en ms; modos limpio, cinta (**histéresis** en el lazo + wow), ping-pong, lo-fi, **analógico BBD** (compander 2:1, sample & hold al reloj del chip con su aliasing, filtros que siguen al reloj: los ecos largos se oscurecen, clipping suave, silbido de reloj) y **difuso** (difusores allpass en el lazo); filtros en el feedback, modulación, ducking, ancho y freeze |
| Space | **Reverb** | Dos motores. **Convolución** con la biblioteca de **100 espacios** (convolución particionada no uniforme, latencia cero, carga en segundo plano; tamaño reescala la cola, damping, freeze que captura la cola). **Algorítmico**: FDN de **16 líneas** con matriz Householder, reflexiones tempranas por modo, decaimiento RT60 exacto por línea, damping, 4 difusores por lado, líneas moduladas. Comunes: pre-delay, low cut, ducking, ancho |
| Output | **Wider** | Crossover Linkwitz-Riley con graves en mono, mid/side, micro-shift o Haas, siempre sumado al lado S para que la suma mono no cambie |

Además: **low cut / high cut master**, latencia fija para Saturation y Tape+Noise (8.6 ms a 48 kHz, encendidos o no) y la de Pitch solo cuando está encendido, limitador de seguridad y 36 presets de fábrica. Con todo apagado el plugin es **transparente**, salvo esa latencia que el host compensa (null test en las pruebas).

## Cómo se usa

La interfaz está en español; los nombres de los 10 efectos y de los presets de fábrica se quedan en inglés. Los identificadores internos de los parámetros no cambian, así que la automatización y los proyectos guardados siguen funcionando.


- **Tarjetas**: cada efecto tiene su color (ver abajo) en un borde brilloso de 1.5 px: casi apagado cuando el efecto no suena, luminoso solo cuando está encendido (más intenso cuanto más trabaja). El punto enciende o apaga el efecto; la mini perilla es su cantidad. Clic en la tarjeta para abrirla en el panel central. **Mantén presionada y arrastra** para cambiar el orden de la cadena (el audio se cruza sin clics). Clic derecho: encender, **lock from dice**, reset. Cada tarjeta muestra su **número de posición** (01–10) y, al pasar el mouse, una agarradera ⋮⋮. Un efecto **encendido** brilla con su color. Un efecto **abierto** en el panel se ve hundido, con anillo de foco y una pestaña debajo.
- **CADENA** (abajo, entre las macros y la entrada): el flujo de señal de entrada a salida, con un punto por efecto en su color (relleno si suena, aro tenue si está apagado). Pasa el mouse para ver el nombre, clic para abrirlo y **arrastra un punto** para moverlo en la cadena. El botón **orden** ofrece órdenes por grupos (p. ej. Movimiento → Color → Espacio, con wider siempre al final) y el orden de fábrica.
- Los menús desplegables (rejilla, modo, presets, ≡) se abren como ventanas propias, por encima de la cámara y sin que los recorte el borde del plugin.
- **Macros** (`color`, `espacio`, `movimiento`, `caos`): cada una suma a la cantidad de varios efectos a la vez (mapa en `Resources/data/macros.json`). El anillo de acento alrededor de una perilla muestra cuánto recibe realmente el efecto.
- **dice**: una variación nueva de los efectos encendidos y sin candado, dentro de rangos musicales.
- **A / B** para comparar, **undo / redo** por gesto, presets por carpeta y **save** para los tuyos (`Documentos/w Dealr/Magic Dealr/Presets`, `.mdpreset`).
- **input / mix / output** y **limit**: limitador de seguridad a −0.3 dBFS para que el feedback o el azar nunca saturen.
- **≡ w Dealr**: skins (Graphite Violet, Midnight, Ultraviolet Ember, Harbor Blue) y color de acento.

### Colores de los efectos

Un tono por efecto, repartidos en el círculo cromático para que ninguno se parezca a otro. **glow** es el tono luminoso (skins oscuros y la Cámara de Materia), **ink** el mismo matiz profundo para el skin claro. En un skin donde un tono no llega a 3:1 de contraste sobre la tarjeta, se aclara (u oscurece) solo lo necesario. `python3 tools/palette_check.py` verifica contraste y distancia perceptual contra los cuatro skins.

| Efecto | Glow | Ink | Por qué |
|---|---|---|---|
| bounces | `#DAFF41` lima | `#505400` | energía elástica, el tono que el ojo detecta más rápido, como un transitorio |
| breaker | `#FF4D4F` rojo señal | `#A11600` | corte, gate, parada brusca |
| pitch | `#FF54BB` magenta | `#A1004D` | el color que no está en el espectro: luz "transpuesta" |
| saturation | `#FF9835` naranja incandescente | `#8A3800` | filamento de válvula, calor, armónicos |
| tape+noise | `#FFD743` oro envejecido | `#704900` | óxido de cinta, calidez gastada |
| enhancer | `#4FFF9B` menta | `#005C30` | claridad y presencia que corta la mezcla |
| sparkless | `#86FFFD` aqua hielo | `#005958` | cristales, brillo, agudos finísimos |
| delay | `#4DB8FF` azur | `#00538A` | distancia, ecos que viajan por el aire |
| reverb | `#6073FF` índigo | `#001EFF` | la profundidad de un espacio grande y oscuro |
| wider | `#BF6BFF` violeta | `#7400CC` | el borde del espectro visible: lo más abierto |

Lo que da calor vive en tonos cálidos, lo que da espacio en tonos fríos (más lejos = más azul), y **movement** usa los tres más vibrantes. Para cambiar un color: `Source/ui/FxColours.cpp`.

### La Cámara de Materia

Un solo visualizador en 3D: una sustancia de **obsidiana líquida / vidrio dicroico / ferrofluido** dentro de una cámara de contención negra. Es un **fragment shader GLSL** (OpenGL solo en ese componente) que hace raymarching de un campo de distancia con hasta 16 metaballs unidas con *smooth minimum*, más cristales, fantasmas y niebla volumétrica.

- **La masa es un cúmulo amorfo** de 7 núcleos de tamaño parecido. Un campo *curl noise* 3D los arrastra sin parar y, además, deforma el espacio. No hay una esfera fija: el cúmulo se arremolina, se estira y cambia de forma todo el tiempo.
- **Espectro → material y peso**: con el sub, la masa es **obsidiana/grafito** densa, lenta y viscosa, y se hunde al fondo. Con el contenido brillante es **blanco fantasma** translúcido y muy brilloso, con halo; es ligera y nerviosa y flota hacia arriba.
- **Volumen vivo**: en silencio se contrae hasta ser muy pequeña y casi disolverse. Con nivel crece, y cada golpe o transitorio la infla con un rebote elástico. **Fragmentación** (bounces, la macro caos, sparkless): los núcleos se sueltan y la masa se parte en gotas separadas.
- **Graves**: tamaño de los núcleos y viscosidad de la unión. **Medios**: fuerza del flujo y ondas orgánicas. **Agudos**: vibración fina y micro-gotas.
- **Color**: cada efecto encendido vierte su color en el vidrio según `amount × mix`. En cada punto manda la veta más fuerte, así que varios colores no se mezclan en un centro lodoso. Conviven como **vetas líquidas** que fluyen con la masa, en **capas según el orden de la cadena** (los primeros en el núcleo, los últimos en la piel) y con un **borde dicroico** que toma el color de las capas exteriores.
- **Wider**: **mitosis**. La masa se divide en dos cuerpos L/R que orbitan y crecen con su propio canal. Con **mono bass** queda un núcleo central pesado y un **puente líquido tenso** que los une.
- **Saturation**: `tube`/`tape` hierve en **ampollas** que crecen y revientan; `diode`/`fold` saca **púas de ferrofluido** que se disparan con los agudos; `bit` se corta en **facetas** y bloques escalonados.
- **Tape+Noise**: piel **porosa y erosionada** (micro-cráteres de ruido celular y grano), bamboleo lento (wow) y temblor rápido (flutter).
- **Enhancer**: tensión superficial: ondas más quietas, unión más nítida, núcleo denso y brillante, especulares más finos.
- **Bounces**: **gotas satélite** con velocidad propia que **rebotan elásticamente** en las paredes, se **aplastan al impactar** y se estiran al volar; con `fall` bajo regresan a la masa, con `fall` alto se evaporan. `bounce` controla la elasticidad.
- **Breaker**: *gate* (trance, chop, stutter end) y *tape stop* **congelan** la materia al instante (hielo sólido, tiempo detenido); *half-time* la estira en **láminas** que se deslizan; *reverse* **invierte el flujo**: se retuerce, salta hacia arriba y la gravedad se da vuelta.
- **Pitch**: hacia abajo la materia se vuelve **enorme, pesada y lenta**, cae y se extiende en el **suelo**; hacia arriba se vuelve **ligera, flotante y nerviosa**.
- **Sparkless**: desprende **cristales** que levitan hacia los lados del campo estéreo.
- **Delay**: **copias fantasma** de la masa, donde estuvo hace un momento, más al fondo de la cámara (en ping-pong alternan de lado).
- **Reverb**: disuelve los bordes en **neblina volumétrica**; en *freeze* la nube se **cristaliza** en el aire.

Si la GPU se queda atrás, el shader baja su calidad solo (menos pasos, más largos) y la recupera cuando hay margen. Sin OpenGL (herramienta Snapshot o una máquina donde el shader no corre) la misma escena se calcula por CPU (`Source/ui/MatterScene.cpp`).

### Calidad de audio y biblioteca de sonido

El plugin pesa unos **80 MB**: casi todo es su **biblioteca de sonido**, no código, guardada en **FLAC sin pérdida** (en WAV ocupaba 194 MB; el audio es idéntico). No hay grabaciones de otros productos: cada archivo se **sintetiza a partir de un modelo físico** con `tools/SpaceGen.cpp` durante la compilación (unos 30 s) y viaja dentro del bundle (`Magic Dealr.vst3/Contents/Resources/MagicDealrLibrary`; en el Standalone, junto al `.exe`). El catálogo está en `Source/dsp/SpaceLibrary.h`.

- **100 respuestas de impulso** (50 espacios × micrófono cerca/lejos, 24-bit / 48 kHz): cuartos y estudios, cámaras, salas, iglesias y grandes espacios con el **método de fuentes imagen** (reflexiones tempranas por banda de octava, con dispersión) y una cola estadística con RT60 de **Eyring** por banda, absorción del aire y coherencia entre canales que baja con la frecuencia; **placas** de acero por **síntesis modal** de una placa delgada de Kirchhoff (decenas de miles de modos, excitador y pastillas colocados sobre la placa); **resortes** con el modelo paramétrico de cadenas de allpass dispersivos; nubes, compuerta y reversa. El RT60 medido de cada espacio coincide con su objetivo (p. ej. sala de conciertos 2.08 s para 2.10 s a 500 Hz).
- **8 texturas** de 32 s en loop sin costura: cinta, casete (con dropouts), vinilo limpio/polvoso/gastado (clics con resonancia, polvo que vuelve en cada vuelta del disco a 33⅓ rpm, rumble), shellac 78 rpm, zumbido de red con rizado de rectificador y radio AM.
- Si la biblioteca no está, la reverb usa el motor algorítmico y Tape+Noise sus generadores en vivo.

Técnicas aplicadas (de publicaciones abiertas; no se copió código de nadie):

- ADAA: Parker, Zavalishin y Le Bivic (DAFx-16); Bilbao, Esqueda, Parker y Välimäki, *IEEE Signal Processing Letters* (2017).
- Histéresis de cinta: Chowdhury, *Real-time physical modelling for analog tape machines* (DAFx-19), modelo de Jiles-Atherton.
- BBD: Raffel y Smith, *Practical modeling of bucket-brigade device circuits* (DAFx-10); Holters y Parker (DAFx-18).
- Reverb de placa: Bilbao, modelo de placa delgada; síntesis modal. Resortes: Välimäki, Parker y Abel, *Parametric spring reverberation effect* (JAES 2010); Parker (EURASIP 2011).
- Triodo: Pakarinen y Yeh, *A review of digital techniques for modeling vacuum-tube guitar amplifiers* (CMJ 2009).
- Transparencia: la crítica a multiefectos que nunca suenan del todo transparentes llevó a una prueba de cancelación (null test).

Coste: con calidad máxima siempre activa, la cadena completa usa más CPU que antes (en la máquina de pruebas, de ~5 % a ~22 % de un núcleo con los 10 efectos encendidos). Si la GPU o la CPU van justas, la Cámara de Materia baja su calidad sola; el audio nunca.

---

## Descargar el plugin ya compilado (GitHub Actions)

Cada `push` a `main` compila en Windows, corre las pruebas y valida el VST3 con **pluginval** (nivel 5):

1. Pestaña **Actions** → el último run de **Build Magic Dealr**.
2. Descarga el artifact **MagicDealr-Windows-VST3** (y si quieres **MagicDealr-Windows-Standalone**).
3. Copia la carpeta `Magic Dealr.vst3` **completa** (incluye la biblioteca de sonido, ~76 MB) a `C:\Program Files\Common Files\VST3`.
4. En FL Studio: **Options → Manage plugins → Find installed plugins**. Aparece como **Magic Dealr** de **w Dealr** (Effects).

Con un tag `v0.1.0` (o un *release*), los `.zip` se adjuntan al release.

## Compilar localmente

Requisitos: **CMake ≥ 3.22** y un compilador C++17. JUCE 8.0.15 se descarga solo (FetchContent).

```bat
git clone https://github.com/leonardoelorzita-cpu/magic-dealr.git
cd magic-dealr
cmake -S . -B build -A x64
cmake --build build --config Release --target MagicDealr_VST3 MagicDealr_Standalone
```

| Opción de CMake | Por defecto | Para qué |
|---|---|---|
| `MAGIC_DEALR_COPY_PLUGIN` | `OFF` | Copia el `.vst3` a la carpeta del sistema al compilar. |
| `MAGIC_DEALR_BUILD_TESTS` | `ON` | Compila `MagicDealrTests` (se ejecuta con `ctest`). |
| `MAGIC_DEALR_BUILD_TOOLS` | `OFF` | `MagicDealrSnapshot`: renderiza la interfaz a PNG sin ventana (`--skin N --preset N --select N --scale S`, `--set sat_on=1 --set sat_mode=3`, `--chamber` solo la cámara, `--scene f.json` sus uniforms, `--tone sub|bright` o `--quiet` para la señal de prueba). |
| `JUCE_DIR` | — | Usar una copia local de JUCE. |

Las pruebas cubren la transparencia (null test), el aliasing de Saturation, el nivel de la histéresis, los 6 modos de Delay y el nivel del BBD, la reverb por convolución (carga, cola y nivel), que cada ley de la cámara cambie la materia y que el color de un efecto llegue al vidrio, el orden de la cadena, los fundidos de encendido, la mezcla por efecto, el reordenamiento sin clics, el limitador, la separación de bandas, macros, presets, candados, dados, A/B, undo y guardar/cargar el estado.

## Arquitectura

El resumen técnico (módulos DSP, orden de señal, suavizado y ganancia, cómo funciona la Cámara de Materia por dentro) está en [`docs/ARQUITECTURA.md`](docs/ARQUITECTURA.md).

## Estructura

```
Source/
  dsp/         Modules (tabla de efectos y orden), FxModule (interfaz de cada efecto),
               FxChain (cadena reordenable, fundidos, mezcla y compensación de latencia),
               Effects.h + ColorEffects / SpaceEffects / MovementEffects (los 10 motores),
               Nonlinear (ADAA, histéresis), Library + SpaceLibrary (biblioteca y su carga sin bloqueos),
               DspUtil (filtros, líneas de retardo, ruido), Analysis (bandas, limitador)
  ui/          CustomLookAndFeel y Widgets (estética w Dealr), ChainStrip (tarjetas),
               FxColours (color de cada efecto), MatterVisualizer (física de la Cámara de Materia),
               MatterScene (shader GLSL + respaldo CPU),
               Panels (efecto seleccionado, medidores)
  PluginProcessor / PluginEditor / Parameters / PresetManager
Resources/data presets.json, macros.json
Resources/fonts Poppins (SIL Open Font License)
tests/         DspTests.cpp
tools/         Snapshot.cpp, palette_check.py, SpaceGen.cpp (biblioteca de sonido)
```

Para agregar un efecto: implementa `md::FxModule` (todo se reserva en `prepare`, nada en `process`), regístralo con `FxChain::setModule` y añade sus parámetros con el prefijo de su tarjeta (`sat_`, `rbt_`...).

## Identificadores del plugin

| Campo | Valor |
|---|---|
| Product name | Magic Dealr |
| Company | w Dealr |
| Manufacturer code | `Wdlr` |
| Plugin code | `Mgdl` |
| Bundle ID | `com.wdealr.magicdealr` |

> No cambies estos códigos después de usar el plugin en proyectos: FL Studio los usa para reconocerlo.

## Licencias

- **JUCE 8**: AGPLv3 o licencia comercial. Si vas a distribuir o vender Magic Dealr, revisa los términos en [juce.com](https://juce.com/get-juce/).
- **Poppins**: SIL Open Font License 1.1 (`Resources/fonts/OFL-Poppins.txt`).
- **Signalsmith Stretch** y **Signalsmith Linear**: MIT (se descargan al compilar).
