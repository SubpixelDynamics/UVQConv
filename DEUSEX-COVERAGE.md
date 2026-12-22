# Deus Ex texture coverage

UVQConv 3.1 read **all 209 packages** in a Windows x64 conversion test
using files from the Deus Ex 1.002f retail CD. It converted 4,011 of 4,311
textures and intentionally skipped 300. No packages or textures failed.

## Do I need to convert again?

If you used the original 3.0 release on the same retail files, you can keep
your converted textures. All 4,011 files that both versions produced were
byte-for-byte identical. Version 3.1 skips 40 font pages to preserve text
quality. It leaves existing files in place, so use a CIFDrv build that
ignores converted font pages if you already have them.

For a new installation, [convert the full game folder](README.md#convert-textures).
Version 3.1 scans `.dx` maps and reads package paths from `System\DeusEx.ini`.
All 83 retail maps store their textures in other packages, so scanning
the maps alone won't generate the files you need.

## Conversion results

| Version | Packages read | Converted | Skipped | Failures |
| --- | ---: | ---: | ---: | ---: |
| 3.0 (original release) | 126 | 4,051 | 260 | 0 |
| 3.1 | 209 | 4,011 | 300 | 0 |

Both versions skipped 260 textures that were smaller than eight pixels on
one axis or would save no space with VQ compression. The 40 font pages
came from DeusExUI (23), Engine (7), Extension (6) and DXFonts (4).

## Map textures

Across the 83 maps, 1,846 distinct textures appeared as direct imports.
UVQConv converted 1,829 and skipped 17 under the size and storage rules.
The same texture can appear in more than one map.

| Map | Direct texture imports | Converted | Skipped |
| --- | ---: | ---: | ---: |
| Training | 71 | 68 | 3 |
| Training Combat | 44 | 42 | 2 |
| Training Final | 65 | 63 | 2 |
| Liberty Island (`01_NYC_UNATCOIsland.dx`) | 116 | 114 | 2 |

These checks cover package contents and converter output. They don't
verify rendering in the game or textures loaded dynamically by scripts.
