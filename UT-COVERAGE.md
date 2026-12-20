# Unreal Tournament (1999) texture coverage

UVQConv 3.0 converted **6,675 of 6,895 textures (96.8%)** in a Windows
test of one Unreal Tournament installation. All 276 packages loaded.
The converter intentionally excluded 220 textures and reported no failures.

Version 3.0 adds one texture to the 2.9 results, `Soldierskins.Gard5Ivan`.
If you want that skin or last converted with 2.8,
[run UVQConv again](README.md#convert-textures). Existing `.VQT` files
remain compatible.

## Conversion results

The test used copies of 276 packages from `System`, `Textures`, `Maps` and
`Music`. The counts below come from the Windows builds tested on
20 December 2026. Your totals depend on the installed packages and add-ons.

| Version | Textures found | Converted | Skipped | Packages that failed to load |
| --- | ---: | ---: | ---: | ---: |
| 2.8 (x64) | 5,517 | 5,214 | 303 | 66 |
| 2.9 (x86 or x64) | 6,895 | 6,674 | 221 | 11 |
| 3.0 (x64) | 6,895 | 6,675 | 220 | 0 |

UVQConv counts stored textures in packages it can read. Version 2.9 reads
version 69 packages, including the main menu and Botpack. It produced
1,460 additional files and retained every texture converted by 2.8.
Of the 5,214 existing files, 4,739 stayed byte-for-byte identical and
475 gained the transparency flag for masked textures.

## Coverage by package

These results cover selected packages from the 3.0 test. The masked column
counts converted textures that use transparency.

| Package | Found | Converted | Skipped | Masked |
| --- | ---: | ---: | ---: | ---: |
| `UTMenu.u` | 103 | 97 | 6 | 29 |
| `UMenu.u` | 107 | 35 | 72 | 12 |
| `UWindow.u` | 39 | 18 | 21 | 14 |
| `UWindowFonts.utx` | 34 | 33 | 1 | 33 |
| `LadderFonts.utx` | 18 | 17 | 1 | 17 |
| `Soldierskins.utx` | 100 | 100 | 0 | 0 |
| `Botpack.u` | 772 | 757 | 15 | 60 |
| `CTF-Coret.unr` | 2 | 2 | 0 | 0 |
| `Coret_FX.utx` | 44 | 44 | 0 | 0 |
| `DecayedS.utx` | 336 | 334 | 2 | 10 |
| `FractalFX.utx` | 13 | 13 | 0 | 0 |
| `PlayrShp.utx` | 177 | 177 | 0 | 0 |

## Skipped textures

| Count | Reason |
| ---: | --- |
| 219 | The texture measured less than 8 pixels on either axis, or its compressed mip chain would use at least as much memory as RGB1555. |
| 1 | `CTF-EpicBoy.Screenshot` declared a 256 × 256 image with no pixel data. The separate `CTF-EpicBoy.X.Screenshot` converted successfully. |

UVQConv 3.0 reads native DXT1 pixels in `Soldierskins.Gard5Ivan`.
When a texture includes both original pixels and a DXT1 copy, as in
`FractalFX.utx`, UVQConv uses the original pixels.

The seven ACE and four NPLoaderLL packages that failed in 2.9 loaded
in 3.0. None of their 2,409 exports was a texture.

For other failures, check `System\UVQConv.log` and follow the
[package diagnostics instructions](README.md#troubleshooting).

## Image quality and memory use

| Check | Result |
| --- | --- |
| File comparison | All 6,674 files from 2.9 stayed byte-identical. The 105 files in the 3.0 x86 sample, including the new skin, matched x64. |
| Transparency | All 13,435,904 base-level pixels in 738 masked textures matched the source transparency. |
| Colour | Mean absolute error was 4.87 per channel on a 0–255 scale across 218,701,824 base-level pixels, compared with the source colours after normalization and RGB565 conversion. |
| Simulated uploads | Both CIFDrv storage modes reproduced the codebook and base-level index data for every converted texture. |

The 150 converted textures in `UTMenu.u`, `UMenu.u` and `UWindow.u`
totalled 1.53 MiB in VQ format, including codebooks, compared with
9.90 MiB in RGB1555. Both figures cover the largest mip level only.

The tests ran on Windows without launching the game. These totals do
not measure how much video memory the menu uses at once. Menu rendering
and map loading on Rage Pro hardware remain unverified by these tests.
