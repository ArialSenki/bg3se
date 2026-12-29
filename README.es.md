# BG3 Script Extender · Versión no oficial

[English](README.md) · [Español](README.es.md)

Mantengo esta variante del [Script Extender de Norbyte](https://github.com/Norbyte/bg3se) para Baldur’s Gate 3. Carga las DLL desde tu equipo, funciona con gestores de mods y guarda los informes de fallos en tu PC.

**[Descargar 34-fork.5-rc7](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc7) · Versión principal probada en el juego.** RC7 corrige la identidad de los temporizadores al recargar, las actualizaciones pendientes para jugadores que se incorporan tarde, las texturas desactualizadas y el inicio de la interfaz con DX11 y Vulkan. [Cambios detallados](CHANGELOG.md)

Probé las DLL del paquete en el menú de BG3 con ambos motores a 3840 × 2160 de salida, calidad Ultra y DLSS Calidad. Cada ejecución superó 19 comprobaciones y 600 ciclos de ImGui. **Siguen en revisión el guardado en campaña, el multijugador real y las capas gráficas de terceros.** Las pruebas de guardado y red usaron servicios simulados. Usa una partida aparte. Para volver a una versión anterior sigue disponible [34-fork.4](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4).

## Cómo probar la RC en Windows x64

Cierra el juego y guarda una copia de tu perfil, tus partidas, tus ajustes JSON, `DWrite.dll` y `BG3ScriptExtender.dll`. Desactiva la instalación anterior del Script Extender. En **Assets**, elige un solo ZIP y usa un único método de instalación.

- **Instalación manual.** Copia ambas DLL desde la carpeta `bin` del ZIP normal a `Baldurs Gate 3\bin`.
- **MO2 Revamped.** Instala el archivo MO2 Revamped de Nexus o el ZIP de GitHub terminado en `-MO2.zip` como mod de tipo Root. Comprueba que ambas DLL aparecen en `Root/bin`.

El cargador funciona sin conexión. Para actualizar, cambia las dos DLL juntas y conserva los JSON. Mezclar versiones puede hacer que desaparezca la interfaz en Vulkan. Compara los dos archivos que usa el juego con las huellas de `SHA256SUMS.txt` del ZIP. Si usas Camera Unleashed, aparta `Mazzle_Camera_Unleasher.dll` de `bin\NativeMods` mientras uses esta variante. Guárdala para volver a la oficial.

Para volver atrás, desactiva la RC en el gestor o retira las dos DLL instaladas a mano y restaura la pareja anterior. Algunas versiones muestran el mismo número en Windows. [Comprueba las dos huellas](VERSIONS.md) para saber cuál tienes.

Si vienes de RC1, desde RC3 las solicitudes de red sin respuesta caducan a los diez minutos, incluso en pausa. Las respuestas tardías se descartan. Desde RC4 se ignora la opción global `MergeVirtualTextures` para conservar las texturas registradas por el juego.

## Ajustes y registros

Coloca `ScriptExtenderSettings.json` junto al ejecutable del juego en `bin`. Si falta, el extensor lo busca en el directorio de trabajo del juego, que puede cambiar al usar un gestor. El cargador sigue el mismo orden para consultar el perfil gráfico.

Por defecto, `%LOCALAPPDATA%\BG3ScriptExtender` contiene `Updater.log` y `Extender.log`. Si activas `LogRuntime`, el registro continúa en un archivo con fecha y hora. Los registros de Osiris y de ejecución se guardan en `LogDirectory` o, si está vacío, en `Script Extender Logs` dentro del perfil activo del juego.

[Historial](HISTORY.md) · [Cambios](CHANGELOG.md) · [Comunicar un problema](https://github.com/ArialSenki/bg3se/issues)
