# Cómo instalar y probar Wavetable Synth en FL Studio

1. Cierra FL Studio.
2. Abre **`WavetableSynth-0.4.1-Setup.exe`** y acepta el permiso de administrador. Como el instalador no lleva firma de pago, Windows puede avisar de que no conoce al editor: pulsa **Más información** y **Ejecutar de todas formas**.
3. Abre FL Studio 23 o superior, entra en **Options > Manage plugins** y pulsa **Find installed plugins** (con "Verify plugins" activado).
4. Busca **Wavetable Synth** en la lista y pulsa la estrella para añadirlo a favoritos.
5. En el Channel rack pulsa **+** > **More plugins...**, o búscalo en **Plugin database > Installed > Generators**.

**Para actualizar:** cierra FL Studio y abre el instalador nuevo. Tus proyectos, presets y wavetables se conservan.

**Para quitarlo:** en Windows, **Configuración > Aplicaciones > Wavetable Synth (VST3)**.

**Sin instalador:** copia la carpeta `Wavetable Synth.vst3` a `C:\Program Files\Common Files\VST3\`.

## Las pantallas

- **Sound**: osciladores, filtro, envolventes, LFO, macros y voces. Arrastra un nombre con puntitos (Env 2, LFO 1, M1...) hasta un mando para que lo mueva.
- **Effects**: los seis efectos.
- **Matrix**: todas las modulaciones. Aquí se cambia cuánto mueven y se quitan.
- **Patterns**: enciende el interruptor y mantén una tecla. En **Pattern** se dibujan los pasos; en **Arp** se tocan las notas de tu acorde una a una. Hay 8 patrones, y se guardan con el preset.
- **Wavetables**: dibuja tu propia onda, mueve sus armónicos o abre un WAV. Las de fábrica no cambian: se edita una copia. Las que guardas quedan en `Documentos/Wavetable Synth/Wavetables`.

En cualquier mando: doble clic vuelve al valor inicial, y con Mayúsculas se mueve despacio. La ventana cambia de tamaño desde la esquina de abajo a la derecha.

## Presets

La barra de arriba tiene los sonidos: pulsa el nombre para ver la lista por categorías, o `<` y `>` para ir de uno en uno. La lista se queda abierta mientras pruebas sonidos; pulsa otra vez el nombre para cerrarla.

Tus presets salen dentro de las mismas categorías, con un punto. La categoría es la carpeta en la que está cada archivo, y si creas una carpeta nueva aparece como otra categoría.

- **Save** guarda el sonido actual. La carpeta que elijas es su categoría.
- **Add** añade archivos `.wtpreset` que te hayan pasado. También puedes arrastrarlos desde Windows y soltarlos sobre una categoría de la lista.
- **Folder** abre la carpeta de los presets, para copiar o borrar los tuyos.

Al elegir un preset se pierden los cambios del sonido anterior si no lo has guardado.
