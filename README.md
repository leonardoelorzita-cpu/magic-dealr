# Magic Dealr — by w Dealr

**Multiefectos creativo** que transforma cualquier sonido: voces, melodías, instrumentos, samples y más. Añade color, textura, ambiente o movimiento, desde un toque sutil hasta convertir el sonido en algo nuevo.
Plugin **VST3 Effect** (+ app **Standalone** para pruebas) hecho en **C++ / JUCE / CMake**, pensado para **FL Studio**.

> Estado: **fase 1 de 6**. La base está completa (cadena, interfaz, presets, macros, Cámara de Materia); los efectos llegan en las fases 2 a 5 y por ahora pasan el audio sin cambios.

---

## Los 10 efectos

| Grupo | Efecto | Qué hace | Fase |
|---|---|---|---|
| Movement | **Rebotes** | Atrapa trozos del sonido y los hace rebotar a tiempo: tartamudeos, bucles, ráfagas y caídas, con un azar que nunca suena igual (candado de semilla para fijarlo) | 5 |
| Movement | **Breaker** | Carriles rítmicos de tiempo, volumen y paneo sincronizados al tempo | 5 |
| Movement | **Pitch** | Transposición en tiempo real, octavador y glide | 4 |
| Color | **Saturation** | Armónicos y calidez: tube, tape, diode, fold, bit | 2 |
| Color | **Tape+Noise** | Wow, flutter, suavidad de cinta y ruido que sigue a la señal | 2 |
| Color | **Enhancer** | Cuerpo, claridad, presencia y aire | 2 |
| Space | **Sparkless** | Motor granular real: texturas, nubes y ambientes nuevos | 3 |
| Space | **Delay** | Ecos sincronizados con modos de carácter | 3 |
| Space | **Reverb** | Reverb FDN de 8 líneas: room, plate, hall, cloud | 3 |
| Output | **Wider** | Amplitud compatible con mono, graves anclados al centro | 2 |

## Cómo se usa

- **Tarjetas**: el punto enciende o apaga el efecto; la mini perilla es su cantidad. Clic en la tarjeta para abrirla en el panel central. **Mantén presionada y arrastra** para cambiar el orden de la cadena (el audio se cruza sin clics). Clic derecho: encender, **lock from dice**, reset.
- **Macros** (`color`, `space`, `motion`, `chaos`): cada una suma a la cantidad de varios efectos a la vez (mapa en `Resources/data/macros.json`). El anillo de acento alrededor de una perilla muestra cuánto recibe realmente el efecto.
- **dice**: una variación nueva de los efectos encendidos y sin candado, dentro de rangos musicales.
- **A / B** para comparar, **undo / redo** por gesto, presets por carpeta y **save** para los tuyos (`Documentos/w Dealr/Magic Dealr/Presets`, `.mdpreset`).
- **input / mix / output** y **limit**: limitador de seguridad a −0.3 dBFS para que el feedback o el azar nunca saturen.
- **≡ w Dealr**: skins (Graphite Violet, Midnight, Ultraviolet Ember, Harbor Blue) y color de acento.

### La Cámara de Materia

Un solo visualizador: una masa de materia sonora dentro de un recipiente oscuro. Los **graves** le dan viscosidad y peso, los **medios** tensión superficial (pliegues y crestas) y los **agudos** volatilidad (chispas que se subliman hacia arriba). En cada fase, los grupos alteran sus leyes físicas: Movement (gravedad, tiempo y masa), Color (temperatura y textura), Space (evaporación y atmósfera) y Wider (polaridad). Ver `Source/ui/MatterVisualizer.h`.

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
               FxChain (cadena reordenable, fundidos y mezcla), Analysis (bandas, limitador)
  ui/          CustomLookAndFeel y Widgets (estética w Dealr), ChainStrip (tarjetas),
               MatterVisualizer (Cámara de Materia), Panels (efecto seleccionado, medidores)
  PluginProcessor / PluginEditor / Parameters / PresetManager
Resources/data presets.json, macros.json
Resources/fonts Poppins (SIL Open Font License)
tests/         DspTests.cpp
tools/         Snapshot.cpp
```

Para agregar un efecto en su fase: implementa `md::FxModule` (todo se reserva en `prepare`, nada en `process`), regístralo con `FxChain::setModule` y añade sus parámetros con el prefijo de su tarjeta (`sat_`, `rbt_`...).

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
