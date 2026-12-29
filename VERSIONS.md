# Which build do I have?

[Install 34-fork.5-rc7 · Tested in game](README.md#download-and-install) · [Version history](HISTORY.md)

The Windows DLLs from **34-fork.2**, **34-fork.3**, **34-fork.4-rc1** and **34-fork.4** all show **34-fork.2** in the Product version field. Their file versions are also shared. A [resource correction](https://github.com/ArialSenki/bg3se/commit/a88f7c7116fa7ae9342e8dacf7a778107caf1301) on `unofficial-fork` updates the two labels in source. The published ZIPs keep their original bytes.

To identify your build, open PowerShell in the folder containing the two DLLs that the game loads. For a virtual installation, check the copy supplied by your enabled mod. Run the command below and compare **both** results with the same release. The command only reads the files.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\DWrite.dll, .\BG3ScriptExtender.dll | Format-List Path, Hash
```
 
### Reading the results

Use the pair from one ZIP. A mixed installation, a different distribution or a local build can give you a different result. Back up your settings and replace both files together if you need to reinstall. The hashes below are for the DLLs inside the ZIP.

## GitHub archives

### [34-fork.5-rc7](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc7)

Both the manual and MO2 Revamped downloads use this pair. Both DLLs display 34-fork.5-rc7. Use the hashes to distinguish them from local test builds.

```text
6FC885EF182DBB8A4F7806C7FF9B772354F711E9051AAA283CA2622FFDEF2197  DWrite.dll
2D0AF92FDB0114C27D9CED17C4DF08DF56EA4D495FB75C16854935679DF7B65C  BG3ScriptExtender.dll
```

### [34-fork.5-rc6](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc6)

Both archives contain the same DLLs. Check `bin` in the manual ZIP or `Root/bin` in the MO2 Revamped ZIP.

```text
9235CA78CBE47B10CA5A29F1940BF546B5E598203BA258D5B6C237970145DE14  DWrite.dll
11B9654B81F9529A485073C4694582A62F594254ECA10ABC17C13A08138FB41F  BG3ScriptExtender.dll
```

### [34-fork.5-rc1](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc1)

Both archives contain the same DLLs. Check `bin` in the manual ZIP or `Root/bin` in the MO2 Revamped ZIP.

```text
59E41D9749424A39570569730EC154686964E549CF73ABB560E799194E91F0C3  DWrite.dll
E867E81F468C1CDC0725341D02AA3B13E3FA33EB4322CA4EF03057F18C421663  BG3ScriptExtender.dll
```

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

### [34-fork.2](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.2)

```text
13F3BAD203E57FF704A1C39BE8F49629F124FA4380643ACD29F0AC543F127A44  DWrite.dll
145D0D882C3AEBB66CAC176DA14A55159AAD1979E86A8184097665C597A3D66E  BG3ScriptExtender.dll
```

### [34-fork.1](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.1)

```text
3347A93FA029B0AFE24F83AD3B06547DD2F90EF6F355E48180A2AA851BFA8415  DWrite.dll
F6C928A3D8AE455E2EE0F0C35280152B1DFC321626EDD38F7BAEAFF4F57C2BA2  BG3ScriptExtender.dll
```

### [33-fork.3](https://github.com/ArialSenki/bg3se/releases/tag/33-fork.3)

```text
D44592A45F3281250C56C47E187C83811CCFD72E85F91F80A6FDFA4AB5529F4B  DWrite.dll
85834D49F67526C862624563CD073BC5A191618E823EBD955F26FA0ADFDCF239  BG3ScriptExtender.dll
```
