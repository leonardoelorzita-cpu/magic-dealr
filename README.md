# Magic Dealr — by w Dealr

**Multiefectos creativo** que transforma cualquier sonido: voces, melodías, instrumentos, samples y más. Añade color, textura, ambiente o movimiento, desde un toque sutil hasta convertir el sonido en algo nuevo.
Plugin **VST3 Effect** (+ app **Standalone** para pruebas) hecho en **C++ / JUCE / CMake**, pensado para **FL Studio**.

> Estado: los **10 efectos procesan audio de verdad** (motor completo). Faltan pulido y más presets.

---

## Los 10 efectos

| Grupo | Efecto | Cómo está hecho |
|---|---|---|
| Movement | **Rebotes** | Graba sin parar (12 s). En cada paso de la rejilla tira los dados (amount = probabilidad) y atrapa el trozo que acaba de sonar: **bounce** (repeticiones que se aceleran y caen en volumen, tono y brillo), **stutter**, **loop**, **burst** (ráfaga de golpes mínimos con octavas y quintas) o **drop** (tape stop o reversa). Ventanas de 2 ms, ducking del original, historial para no repetir combinaciones y **candado de semilla**: con lock, los mismos rebotes en la misma posición musical en cada reproducción y exportación |
| Movement | **Breaker** | Tres carriles a tempo (1 tiempo a 4 compases): volumen (pump, corcheas, offbeat, trance gate, tresillos, stutter final, chop), paneo (negras, corcheas, círculo, barrido, ping aleatorio) y tiempo (half-time, reversa, tape stop, repeat) con swing y suavizado |
| Movement | **Pitch** | Transposición espectral de alta calidad (**Signalsmith Stretch**, MIT) con preservación de formantes, timbre, cents, glide y modos shift / octaver / double. Su latencia se reporta a FL Studio |
| Color | **Saturation** | **Oversampling 4x** (IIR polifásico), cinco curvas (tube, tape, diode, fold, bit), bias para armónicos pares, tono, low cut previo y auto gain por RMS |
| Color | **Tape+Noise** | Línea con interpolación cúbica para wow (con deriva analógica) y flutter, saturación de cinta, head bump y roll-off según la velocidad (7.5/15/30 ips), hiss, crujido de vinilo y hum que se apartan cuando suena la señal, y tape stop |
| Color | **Enhancer** | Cuerpo (shelf + armónicos de graves), claridad (corte dinámico del barro 250–500 Hz), presencia dinámica y aire (excitador armónico + shelf) |
| Space | **Sparkless** | Motor granular real: buffer de 4 s con feedback y freeze, hasta **64 granos** con ventana Hann, posición, spray, pitch, octavas/quintas aleatorias, reversa, paneo y rejilla a tempo opcional |
| Space | **Delay** | Líneas estéreo con interpolación cúbica y glide, a tempo o en ms; modos clean, tape (saturación + wow), ping-pong y lo-fi (crush + banda); filtros en el feedback, modulación, ducking, ancho y freeze |
| Space | **Reverb** | **FDN de 8 líneas** con matriz Householder, decaimiento RT60 exacto por línea, damping, 4 difusores por lado, líneas moduladas, pre-delay, low cut, ducking, ancho y freeze. Modos room, plate, hall y cloud |
| Output | **Wider** | Crossover Linkwitz-Riley con graves en mono, mid/side, micro-shift o Haas, siempre sumado al lado S para que la suma mono no cambie |

Además: **low cut / high cut master**, latencia dinámica (solo cuentan los efectos encendidos), limitador de seguridad y 26 presets de fábrica.

## Cómo se usa

- **Tarjetas**: el punto enciende o apaga el efecto; la mini perilla es su cantidad. Clic en la tarjeta para abrirla en el panel central. **Mantén presionada y arrastra** para cambiar el orden de la cadena (el audio se cruza sin clics). Clic derecho: encender, **lock from dice**, reset.
- **Macros** (`color`, `space`, `motion`, `chaos`): cada una suma a la cantidad de varios efectos a la vez (mapa en `Resources/data/macros.json`). El anillo de acento alrededor de una perilla muestra cuánto recibe realmente el efecto.
- **dice**: una variación nueva de los efectos encendidos y sin candado, dentro de rangos musicales.
- **A / B** para comparar, **undo / redo** por gesto, presets por carpeta y **save** para los tuyos (`Documentos/w Dealr/Magic Dealr/Presets`, `.mdpreset`).
- **input / mix / output** y **limit**: limitador de seguridad a −0.3 dBFS para que el feedback o el azar nunca saturen.
- **≡ w Dealr**: skins (Graphite Violet, Midnight, Ultraviolet Ember, Harbor Blue) y color de acento.

### La Cámara de Materia

Un solo visualizador en 3D: una sustancia de **obsidiana líquida / vidrio iridiscente / ferrofluido** dentro de una cámara de contención negra. Es un **fragment shader GLSL** (OpenGL solo en ese componente, el resto de la UI sigue igual) que hace raymarching de un campo de distancia con hasta 10 metaballs unidas con *smooth minimum*: tensión superficial real, puentes líquidos y gotas que se separan y vuelven a unirse. Fresnel, reflejos especulares nítidos, iridiscencia de película delgada, esmerilado, halo volumétrico y chispas en suspensión.

- **Graves**: radio e inercia del núcleo. **Medios**: ondas orgánicas en la superficie. **Agudos**: vibración fina y micro-gotas brillantes.
- **Rebotes** lanza gotas que rebotan contra las paredes y regresan; **Breaker** dobla el tiempo y aplasta o empuja la masa; **Pitch** la hace flotar o hundirse.
- **Saturation** la calienta (incandescencia, iridiscencia, crestas afiladas en fold, cristal en bit); **Tape** la mece y la esmerila con polvo; **Enhancer** sube la iridiscencia.
- **Reverb / Delay / Sparkless** envuelven el núcleo en niebla, reflejos y granos de luz; **Wider** separa dos lóbulos unidos por un puente central.

Sin OpenGL (herramienta Snapshot o una máquina donde el shader no corre) la misma escena se calcula por CPU (`Source/ui/MatterScene.cpp`).

---

## Descargar el plugin ya compilado (GitHub Actions)

Cada `push` a `main` compila en Windows, corre las pruebas y valida el VST3 con **pluginval** (nivel 5):

1. Pestaña **Actions** → el último run de **Build Magic Dealr**.
2. Descarga el artifact **MagicDealr-Windows-VST3** (y si quieres **MagicDealr-Windows-Standalone**).
3. Copia la carpeta `Magic Dealr.vst3` completa a `C:\Program Files\Common Files\VST3`.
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
| `MAGIC_DEALR_BUILD_TOOLS` | `OFF` | `MagicDealrSnapshot`: renderiza la interfaz a PNG sin ventana (`--skin N --preset N --select N --scale S`). |
| `JUCE_DIR` | — | Usar una copia local de JUCE. |

Las pruebas cubren el orden de la cadena, los fundidos de encendido, la mezcla por efecto, el reordenamiento sin clics, el limitador, la separación de bandas, macros, presets, candados, dados, A/B, undo y guardar/cargar el estado.

## Estructura

```
Source/
  dsp/         Modules (tabla de efectos y orden), FxModule (interfaz de cada efecto),
               FxChain (cadena reordenable, fundidos, mezcla y compensación de latencia),
               Effects.h + ColorEffects / SpaceEffects / MovementEffects (los 10 motores),
               DspUtil (filtros, líneas de retardo, ruido), Analysis (bandas, limitador)
  ui/          CustomLookAndFeel y Widgets (estética w Dealr), ChainStrip (tarjetas),
               MatterVisualizer (física de la Cámara de Materia), MatterScene (shader GLSL + respaldo CPU),
               Panels (efecto seleccionado, medidores)
  PluginProcessor / PluginEditor / Parameters / PresetManager
Resources/data presets.json, macros.json
Resources/fonts Poppins (SIL Open Font License)
tests/         DspTests.cpp
tools/         Snapshot.cpp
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
