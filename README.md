# Wavetable Synth

Sintetizador wavetable gratuito (VST3, Windows, FL Studio 23+) hecho con C++ y JUCE.

**Estado: paso 1** — plugin base con oscilador wavetable, 4 wavetables propias generadas por código, 16 voces, envolvente ADSR y control MIDI (notas, velocidad y pitch bend). La interfaz es la genérica de JUCE por ahora.

Todo el código y las wavetables son originales. No se usa código, nombres, logo ni wavetables de ningún otro sintetizador comercial.

## Compilar
La compilación es automática con GitHub Actions: en la pestaña **Actions**, abre la última ejecución y descarga el artefacto `WavetableSynth-VST3-Windows`. Instrucciones de instalación en [INSTALAR.md](INSTALAR.md).

Local (Windows, con CMake y Visual Studio): `cmake -B build -A x64` y `cmake --build build --config Release`.

## Licencia
JUCE se distribuye con licencia AGPLv3/comercial; si publicas el plugin, revisa sus condiciones.
