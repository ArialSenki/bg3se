# BG3 Script Extender · Versión no oficial

**[Descargar 34-fork.4](https://github.com/ArialSenki/bg3se/releases/download/34-fork.4/BG3SE-Unofficial-Fork-34-fork.4.zip)** · [Nexus Mods](https://www.nexusmods.com/baldursgate3/mods/27294?tab=files) · [Historial](HISTORY.md) · [English](README.md)

Mantengo esta versión del [Script Extender de Norbyte](https://github.com/Norbyte/bg3se) para Baldur’s Gate 3. Todo el mérito del extensor original es de Norbyte. El cargador de este fork funciona en local y las actualizaciones se instalan a mano.

La [34-fork.4](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4) sustituye a la RC1. Corrige el bloqueo con Chains Be Gone y mejora los menús, las texturas y los informes de fallos. Si Windows indica `34-fork.2`, [comprueba las dos DLL](VERSIONS.md#en-español) antes de reinstalar.

## Instalación y actualización

1. Cierra el juego. Guarda una copia de tu perfil, las partidas, los ajustes JSON y el cargador que usabas. Desactiva cualquier otra instalación del extensor.
2. Descarga `BG3SE-Unofficial-Fork-34-fork.4.zip` en **Assets**. El ZIP de **Code** contiene el código fuente.
3. Si instalas a mano, copia `DWrite.dll` y `BG3ScriptExtender.dll` de la carpeta `bin` del ZIP a `Baldurs Gate 3\bin`. Con MO2 Revamped instala el paquete como mod de `Root/bin`. Elige un solo método.
4. Al actualizar, sustituye las dos DLL a la vez y conserva tus ajustes. Si usas Camera Unleashed, este fork ya incluye la API de cámara de [Mazzle](https://github.com/Norbyte/bg3se/pull/633). Aparta `Mazzle_Camera_Unleasher.dll` de `bin\NativeMods` mientras uses el fork. Guárdala para volver a la versión oficial.

## Configuración y diagnóstico

`ScriptExtenderSettings.json` va junto al ejecutable del juego. Por ejemplo, `"CreateConsole": true` abre la consola. [Consulta todas las opciones](README.md#configuration). `CustomProfile` no separa todos los archivos ni las partidas de Steam Cloud. Haz una copia antes de cambiar de perfil.

- Si se carga otra versión, revisa qué `DWrite.dll` activa el gestor. [Identifica los archivos por su SHA-256](VERSIONS.md).
- Consulta `%LOCALAPPDATA%\BG3ScriptExtender\Extender.log` y `Updater.log`. Los informes de fallo se guardan en local. Evita publicar volcados de memoria o registros con datos personales.
- Si necesitas ayuda, [abre una incidencia en este fork](https://github.com/ArialSenki/bg3se/issues) con las versiones del juego y del mod, el gestor, DX11 o Vulkan y los pasos para reproducirlo.

## Desinstalación

Desactiva el mod en el gestor o retira las dos DLL que instalaste manualmente. Restaura el cargador anterior si corresponde. Comprueba los requisitos de los mods de tu partida antes de abrirla con otro extensor.

[Versión oficial](https://www.nexusmods.com/baldursgate3/mods/2172) · [Cambios](CHANGELOG.md) · [Compilación](README.md#building) · [Créditos, avisos y licencia](README.md#license)
