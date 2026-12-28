# BG3 Script Extender · Versión no oficial

[English](README.md) · [Español](README.es.md)

Mantengo esta variante del [Script Extender de Norbyte](https://github.com/Norbyte/bg3se) para Baldur’s Gate 3. Carga las DLL desde tu equipo, funciona con gestores de mods y guarda los informes de fallos en tu PC.

**[Descargar 34-fork.5-rc1](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc1) · Versión principal en revisión.** Esta RC corrige problemas con los temporizadores, los datos de mods, los eventos de Lua y la interfaz de Vulkan. Usa una partida aparte. Para tu campaña habitual sigue disponible [34-fork.4](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4). He probado el arranque y los scripts del menú en DX11 y Vulkan. Aún falta probar sesiones completas, guardar y cargar partidas y el multijugador.

## Cómo probar la RC en Windows x64

Cierra el juego y guarda una copia de tu perfil, de `DWrite.dll` y de `BG3ScriptExtender.dll`. Conserva tus ajustes JSON. En **Assets**, elige un solo ZIP.

- **Instalación manual.** Copia ambas DLL desde la carpeta `bin` del ZIP normal a `Baldurs Gate 3\bin`.
- **MO2 Revamped.** Instala el ZIP terminado en `-MO2.zip` como mod de tipo Root.

Para volver atrás, desactiva la RC si la instalaste como mod y recupera las dos DLL anteriores juntas. Algunas versiones muestran el mismo número en Windows. [Comprueba las dos huellas](VERSIONS.md) para saber cuál tienes.

[Historial](HISTORY.md) · [Cambios](CHANGELOG.md) · [Comunicar un problema](https://github.com/ArialSenki/bg3se/issues)
