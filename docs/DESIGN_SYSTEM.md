# Magic Dealr — sistema de profundidad (hardware)

Magic Dealr recibe la estética aprobada en Chord Dealr (piloto de la colección w Dealr, `chord-dealr` PR #1, v6):
chasis de policarbonato ahumado con la placa principal visible, placas de módulo esmeriladas, cinco niveles Z,
una sola luz arriba a la izquierda y componentes dibujados como piezas fabricadas.

Solo cambió la capa visual: DSP, parámetros, IDs, APVTS, presets, persistencia y la física de la Cámara no se tocaron.
La disposición (1100 × 680), el orden y el número de controles, las etiquetas y las interacciones son los mismos.

![Antes / después](../design/screens/magic_dealr_before_after.png)

## 1. Qué viene de Chord Dealr (principios compartidos)

| Archivo | Origen |
|---|---|
| `Source/ui/Theme.h` | Igual que en Chord Dealr (luz, 5 niveles Z, grano, keycaps, perillas, LCD, humo) + `card` y `ring` (propios, abajo) |
| `Source/ui/DepthPainter.h/.cpp` | Portado sin cambios + `drawLightRing` (propio). Materiales por edición: Harbor Blue 3 % más oscuro, como el skin de Magic Dealr |
| `Source/ui/ShadowLayer.h/.cpp` | Portado sin cambios (una capa en el editor y otra dentro del panel del efecto) |
| `Source/ui/CircuitBoard.h/.cpp` | Portado sin cambios (las piezas); la **disposición** de la placa es propia (`renderBoard` del editor) |
| `CustomLookAndFeel` | Teclas (keycaps con LED y estado enclavado), selectores (pozo + LCD + teclita), menús en pantalla, tooltips, burbuja de valor, esquina de redimensionado |

Las sombras usan [melatonin_blur](https://github.com/sudara/melatonin_blur) v1.4 por FetchContent, igual que en Chord Dealr.

| Nivel | En Magic Dealr |
|---|---|
| **Z-1** | ventana de la Cámara, pantalla del efecto, LCD del preset, pozos de selectores, ranuras de luz de las perillas, ventana del medidor, la bahía de cartuchos y las ventanas a la placa |
| **Z0** | chasis ahumado transparente con la placa a la vista |
| **Z1** | barra superior, banda central y MACROS (plástico esmerilado, tornillos, serigrafía) |
| **Z2** | perillas, teclas, cartuchos de efecto |
| **Z3** | tecla pulsada o enclavada (dados, A/B, límite, activo), cartucho seleccionado (hundido) |

## 2. Soluciones propias de Magic Dealr

Controles que funcionan distinto a los de Chord Dealr y por eso tienen diseño propio dentro de la misma estética:

- **Anillo de luz** (`DepthPainter::drawLightRing`, `theme::ring`). Las perillas de Magic Dealr muestran su valor como luz,
  no con números impresos: una ranura hundida alrededor de la perilla con un tubo de luz difuso, encendido desde el mínimo
  hasta el valor, de forma continua (sin pasos ni animación: crece con la mano). Separadores finos entre celdas, como LEDs
  detrás del difusor. El **anillo de macro** es un segundo tubo fino por fuera, entre el valor de la perilla y lo que recibe
  el efecto. Color: el del efecto en las tarjetas, el acento en el resto.
- **Cartuchos de efecto** (`ModuleCard`). Cada tarjeta es un cartucho moldeado (Z2) de pie en una **bahía** cortada en el chasis,
  sobre su conector de borde: tubo de luz del color del efecto en el canto izquierdo, LED de encendido (también es el interruptor),
  nombre y grupo serigrafiados, número de ranura, candado de los dados, estrías de agarre para arrastrar y la mini perilla con su
  anillo. **Encendido** = LED y tubo de luz se encienden (más cuanto más trabaja). **Seleccionado** = el cartucho se hunde (Z3)
  y se enciende la pestaña bajo él. **Arrastrando** = se levanta (sombra mayor). Las tarjetas se mueven, por eso proyectan su sombra
  dentro de su propio margen (`theme::card`).
- **CADENA en la placa** (`SignalFlow`). Es una ventana en la placa de MACROS: los diez puntos son LEDs SMD sobre la pista de señal,
  con su resistencia y dos 74HC595 debajo. El componente enciende los LEDs; la placa los lleva. El efecto abierto tiene un aro de luz;
  al arrastrar, su luz viaja sobre la placa y el LED de origen queda apagado. **orden** es una teclita con flecha.
- **Cámara de Materia tras cristal**. La Cámara (OpenGL) es la pantalla principal: el editor dibuja la ventana (pared inclinada + junta),
  y `paintOverlay` dibuja lo que hay sobre el cristal: sombra de la pared superior, el rótulo, marcas de retícula en las esquinas,
  una banda de reflejo diagonal y una estría fina. El shader no cambió.
- **Pantalla del efecto** (`ModulePanel`). Nombre, etiqueta de grupo invertida en el color del efecto, qué hace y cuántos controles
  hay en «más», en un LCD retroiluminado; **activo** y **más** son teclas.
- **Medidor** (`LevelMeter`). Cuatro escaleras de 16 LEDs (entrada L R, salida L R) tras una ventana ahumada; los dos últimos
  segmentos en rojo, el segmento superior se enciende gradualmente; LED **lim** del limitador.
- **Placa** (`renderBoard`): regulador en la ventana de la barra superior; pulsador bajo cada tecla hacia un 74HC165; header bajo el
  LCD del preset; conector de borde y condensador por cada ranura de la bahía, con el bus de ranuras por el hueco entre filas;
  el **flex** de la Cámara baja por un hueco de la bahía; potenciómetros bajo las perillas de MACROS hacia un 74HC4051;
  **DSP, MCU, códec, op-amp y electrolíticos** en la ventana bajo los controles del efecto; buses por los canales del chasis
  entre módulos y por el margen derecho.

## 3. Cómo revisar el render

```bash
cmake -S . -B build -DMAGIC_DEALR_BUILD_TOOLS=ON
cmake --build build --target MagicDealrSnapshot
xvfb-run -a build/MagicDealrSnapshot_artefacts/Release/MagicDealrSnapshot design/screens/magic_dealr_vN.png --skin 0 --preset 3
#   --skin N (0 Graphite Violet, 1 Ultraviolet Ember, 2 Midnight, 3 Harbor Blue)   --select N   --more
```

Iteraciones en `design/screens/` (v0 original, v1, v2 con las cuatro ediciones y la comprobación en escala de grises).
