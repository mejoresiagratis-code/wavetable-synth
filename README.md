# Wavetable Synth

Sintetizador wavetable gratuito (VST3, Windows, FL Studio 23+) hecho con C++ y JUCE.

**Estado: paso 3 (versión 0.3.1)**, efectos y presets. La interfaz es provisional: una barra de presets y la lista de mandos.

- 2 osciladores wavetable con morphing, unison de hasta 16 voces, detune, anchura, panorama y afinación
- Sub oscilador (4 formas) y ruido con color
- Filtro: paso bajo y paso alto de 12 y 24 dB, paso banda y notch, con resonancia, drive y seguimiento de teclado
- 2 envolventes (volumen y modulación) y 2 LFOs con 6 formas, sincronizables al tempo
- Matriz de modulación de 8 filas, con 9 fuentes y 17 destinos
- 16 notas a la vez, modos Mono y Legato, glide, pedal de sustain, rueda de modulación y aftertouch
- 6 efectos en cadena: distorsión (4 tipos, sin aliasing), EQ, compresor, chorus, delay (sincronizable, ping-pong) y reverb
- 30 presets de fábrica, y presets propios en las mismas categorías: cada carpeta de `Documentos/Wavetable Synth/Presets` es una categoría

Todo el código y las wavetables son originales. No se usa código, nombres, logo ni wavetables de ningún otro sintetizador comercial.

## Compilar
La compilación es automática con GitHub Actions: en la pestaña **Actions**, abre la última ejecución y descarga el artefacto `WavetableSynth-0.3.1-Windows`. Instrucciones de instalación en [INSTALAR.md](INSTALAR.md).

Local (Windows, con CMake y Visual Studio): `cmake -B build -A x64` y `cmake --build build --config Release`.

## Pruebas
`ctest --test-dir build -C Release` prueba el motor (afinación, aliasing, filtro, modulación, voces), los efectos y el plugin (guardar, abrir proyectos de la 0.1, y que cada preset suene, no sature y se apague). GitHub Actions además carga el VST3 con pluginval.

## Licencia
JUCE se distribuye con licencia AGPLv3/comercial; si publicas el plugin, revisa sus condiciones.
