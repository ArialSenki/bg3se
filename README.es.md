# BG3 Script Extender · Versión no oficial

[English](README.md) · [Español](README.es.md)

Mantengo esta variante del [Script Extender de Norbyte](https://github.com/Norbyte/bg3se) para Baldur’s Gate 3. Carga las DLL desde tu equipo, funciona con gestores de mods y guarda los informes de fallos en tu PC.

**[Descargar 34-fork.5-rc6](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc6) · Versión principal en revisión.** Esta versión mejora la selección de dispositivos Vulkan, la carga de texturas virtuales y los eventos Lua. Permite volver a guardar un valor cuando la entidad ya tiene un GUID. Usa una partida aparte. Para tu campaña habitual sigue disponible [34-fork.4](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4). Aún falta probar sesiones completas, guardar y cargar partidas y el multijugador.

## Cómo probar la RC en Windows x64

Cierra el juego y guarda una copia de tu perfil, de `DWrite.dll` y de `BG3ScriptExtender.dll`. Conserva tus ajustes JSON. En **Assets**, elige un solo ZIP.

- **Instalación manual.** Copia ambas DLL desde la carpeta `bin` del ZIP normal a `Baldurs Gate 3\bin`.
- **MO2 Revamped.** Instala el ZIP terminado en `-MO2.zip` como mod de tipo Root.

Para volver atrás, desactiva la RC si la instalaste como mod y recupera las dos DLL anteriores juntas. Algunas versiones muestran el mismo número en Windows. [Comprueba las dos huellas](VERSIONS.md) para saber cuál tienes.

[Historial](HISTORY.md) · [Cambios](CHANGELOG.md) · [Comunicar un problema](https://github.com/ArialSenki/bg3se/issues)
