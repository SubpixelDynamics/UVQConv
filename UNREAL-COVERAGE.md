# Unreal Gold and Unreal 226f texture coverage

UVQConv 3.0 converted **4,860 of 5,112 textures (95.1%)** in Unreal Gold
with the 227 patch and **3,481 of 3,593 (96.9%)** in Unreal 226f. All
packages loaded. The converter reported no texture failures.

If you used 2.9 for Gold, [run the converter again](README.md#convert-textures)
to include 1,081 additional textures in the tested installation. Most came
from `UnrealShare.u`. The 226f installation produced identical files with
2.9 and 3.0, so there's no need to repeat that conversion.

## Conversion results

The Windows x64 tests on 20 December 2026 used copies of 189 packages from
Unreal Gold and 145 from Unreal 226f. The packages came from `System`,
`Textures`, `Maps` and `Music`. Your totals depend on the game version,
patches and add-ons you have installed.

| Game | UVQConv | Textures found | Converted | Skipped | Packages that failed to load |
| --- | --- | ---: | ---: | ---: | ---: |
| Unreal Gold (227) | 2.8 | 2,963 | 2,864 | 99 | 36 |
| Unreal Gold (227) | 2.9 | 4,008 | 3,779 | 229 | 2 |
| Unreal Gold (227) | 3.0 | 5,112 | 4,860 | 252 | 0 |
| Unreal 226f | 2.8 | 3,593 | 3,136 | 457 | 1 |
| Unreal 226f | 2.9 | 3,593 | 3,481 | 112 | 1 |
| Unreal 226f | 3.0 | 3,593 | 3,481 | 112 | 0 |

Version 3.0 preserved every 2.9 file byte for byte. If you last converted
with 2.8, running 3.0 also corrects transparency in 99 Gold textures and
437 Unreal 226f textures in these installations.

## Coverage by package

Each entry shows **converted / found** for selected packages in UVQConv 3.0.
The two installations contain different versions of some packages.

| Package | Unreal Gold (227) | Unreal 226f |
| --- | ---: | ---: |
| `Engine.u` | 41 / 43 | 28 / 28 |
| `UnrealI.u` | 154 / 155 | 114 / 115 |
| `UnrealShare.u` | 1,060 / 1,104 | 572 / 597 |
| `UPak.u` | 133 / 134 | Absent |
| `UMenu.u` | 42 / 137 | Absent |
| `UWindow.u` | 20 / 41 | 17 / 38 |
| `UWindowFonts.utx` | 23 / 34 | 84 / 85 |
| `Detail.utx` | 36 / 36 | 36 / 36 |
| `GenFluid.utx` | 103 / 103 | 103 / 103 |
| `GenFX.utx` | 87 / 140 | 87 / 140 |
| `Mine.utx` | 230 / 230 | 230 / 230 |
| `PlayrShp.utx` | 177 / 177 | 177 / 177 |

A separate scan covered 43 maps in the Gold installation's
`Maps\UPak` folder. All 43 loaded, but none contained stored
textures for UVQConv to convert. The 133 textures above came from `System\UPak.u`.

## Skipped textures

| Reason in UVQConv 3.0 | Unreal Gold (227) | Unreal 226f |
| --- | ---: | ---: |
| Too small or no memory savings from compression | 228 | 112 |
| Width or height above 1,024 pixels | 17 | 0 |
| Blended transparency | 7 | 0 |

CIFDrv checks the requested texture dimensions against the levels in
the file. Shrinking an oversized font page would leave the requested
size unavailable. VQT also supports only fully visible or transparent
pixels, so it cannot preserve the partial transparency in seven HD images.

Version 3.0 read `Dark.unr` in both installations. The map contained
no stored textures to convert. All 12 stored textures in Gold's `DmRiot.unr`
converted, including the two with indexed footstep sounds.

## Image quality and memory use

| Check | Unreal Gold (227) | Unreal 226f |
| --- | ---: | ---: |
| Files verified in both simulated CIFDrv upload modes | 4,860 | 3,481 |
| Masked textures checked | 661 | 569 |
| Pixels with incorrect transparency | 0 of 12,658,688 | 0 of 8,767,488 |
| Mean absolute colour error per channel (0–255) | 4.58 | 5.72 |
| RGB1555 base levels | 313.48 MiB | 177.32 MiB |
| VQ base levels including codebooks | 48.68 MiB | 28.96 MiB |

The image checks compared the largest mip level of every converted texture
with the source colours after decoding and RGB565 conversion.
The transparency check compared each masked pixel with the source palette's
transparent index.

The memory figures sum all converted textures in each installation.
The tests ran without launching either game, so they do not measure video
memory use during play or verify rendering on Rage Pro hardware.
