## BG3 Script Extender · Unofficial fork for Windows x64

This fork of [Norbyte’s Script Extender](https://github.com/Norbyte/bg3se) loads both DLLs locally. Updates are manual. If you are testing a release candidate, use a separate save.

## Installation and updates

1. Close the game. Back up your profile, saves, JSON settings and both previous DLLs. Disable any other Script Extender installation.
2. Choose one mod ZIP under **Assets**. GitHub’s source archives are for developers.
   - **Manual install** — Copy `bin\DWrite.dll` and `bin\BG3ScriptExtender.dll` from the regular ZIP into `Baldurs Gate 3\bin`.
   - **MO2 Revamped** — Install the ZIP ending in `-MO2.zip` as a root mod. Check that both DLLs appear in `Root/bin`.
3. Keep your JSON settings. Replace both DLLs together and compare the files the game uses with `SHA256SUMS.txt` in the ZIP. Mixing versions can prevent the Vulkan overlay from appearing.
4. If you use Camera Unleashed, move `Mazzle_Camera_Unleasher.dll` out of `bin\NativeMods` while using this fork. Keep it for the official build.

To roll back, disable the mod or remove both manually installed DLLs. Restore both previous DLLs together.

[English guide](https://github.com/ArialSenki/bg3se#download-and-install) · [Guía en español](https://github.com/ArialSenki/bg3se/blob/HEAD/README.es.md) · [Report a problem with the fork](https://github.com/ArialSenki/bg3se/issues)

Include the extender version, game version, mod manager, renderer (DX11 or Vulkan) and steps to reproduce the problem. Remove personal data from logs and keep memory dumps private.
