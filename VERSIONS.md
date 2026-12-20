# Which build do I have?

[Install 34-fork.4](README.md#download-and-install) · [Español](#en-español) · [Version history](HISTORY.md)

The published Windows DLLs in **34-fork.3**, **34-fork.4-rc1** and **34-fork.4** all show **34-fork.2** in the Product version field. Their file versions are also shared. A [resource correction](https://github.com/ArialSenki/bg3se/commit/a88f7c7116fa7ae9342e8dacf7a778107caf1301) on `unofficial-fork` updates the two labels in source. The published ZIPs keep their original bytes.

To identify your build, open PowerShell in the folder containing the two DLLs that the game loads. For a virtual installation, check the copy supplied by your enabled mod. Run the command below and compare **both** results with the same release. The command only reads the files.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\DWrite.dll, .\BG3ScriptExtender.dll | Format-List Path, Hash
```

## En español

Las dos DLL de las tres publicaciones de GitHub indican `34-fork.2` en **Versión del producto**. Ya corregí los dos textos en el código de la rama del fork. Los ZIP publicados conservan sus archivos originales.

Abre PowerShell en la carpeta de las DLL activas y ejecuta el comando anterior. Compara los dos resultados con una misma versión. Una mezcla de archivos, otra distribución o una compilación propia puede dar valores distintos. Si necesitas reinstalar, haz una copia de tus ajustes y usa las dos DLL del mismo ZIP.

## GitHub archives / Archivos de GitHub

### [34-fork.4](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4)

```text
45FAA3CFC6627FD439C6AFD5E1581C9AE3E0915491BF97CC7EB30BFCCEAAEE32  DWrite.dll
5195505A7B1BF307CD930FA676EA6F1CDD44D70EC4269FEDB8D5CF089A9B0620  BG3ScriptExtender.dll
```

### [34-fork.4-rc1](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4-rc1)

```text
8DB781779D6DE3C854F97622726261B5AD4637004F0CD3697C64618F76055D8A  DWrite.dll
AD064E5236615741FA38CD248F21FD7BD43E0A1FE4196B4427946B0AC0DB1BD2  BG3ScriptExtender.dll
```

### [34-fork.3](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.3)

```text
542B1A8BB83930CB3E267DDBCFF1A00604477D3610DADDF68936DD92FD9A4624  DWrite.dll
7B0E7D30D63633FC4FDC24BDA24936C44AB2BF2CD055FFA70835CDDEF6E8C270  BG3ScriptExtender.dll
```
