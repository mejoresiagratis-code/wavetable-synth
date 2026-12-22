# Cómo instalar y probar Wavetable Synth en FL Studio

1. Copia la carpeta **`Wavetable Synth.vst3`** a:
   `C:\Program Files\Common Files\VST3\`
   (hace falta permiso de administrador; si Windows lo pide, acepta).
2. Abre FL Studio 23 o superior.
3. Menú **Options > Manage plugins** y pulsa **Find installed plugins** (con "Verify plugins" activado).
4. Busca **Wavetable Synth** en la lista, selecciónalo y pulsa el botón de añadir a favoritos (la estrella).
5. En el Channel rack pulsa **+** > **More plugins...** o busca en **Plugin database > Installed > Generators > Wavetable Synth**.
6. Toca con el teclado MIDI o el piano roll. Prueba a mover **Wavetable** y **Position**.

Si no aparece: reinicia FL Studio y repite el paso 3.

**Para actualizar:** cierra FL Studio, sustituye la carpeta `Wavetable Synth.vst3` por la nueva y vuelve a abrirlo.

## Tres sonidos para probar

Parte siempre de un canal nuevo de Wavetable Synth.

**Supersierra ancha:** A Position 0.67, A Unison 7, A Detune 0.4, A Width 1.

**Bajo con filtro:** A Position 0.67, Sub Level 0.6, Filter On, Cutoff 200 Hz, Resonance 0.4, Env 2 Amount 0.5, Voice Mode Mono, Glide 0.05.

**Wobble:** A Wavetable Digital Spectrum, A Position 0.4, Filter On, Cutoff 500 Hz, Resonance 0.5, LFO 1 Tempo Sync activado, LFO 1 Division 1/8, Mod 1 Source LFO 1, Mod 1 Destination Filter Cutoff, Mod 1 Amount 0.4.
