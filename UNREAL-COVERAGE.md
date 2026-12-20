# Unreal Gold and Unreal 226f texture coverage

UVQConv 2.9 converted **3,779 of 4,008 textures (94.3%)** in an Unreal Gold
installation with the 227 patch and **3,481 of 3,593 (96.9%)** in Unreal 226f.
These percentages cover textures found in packages the converter could read.
The Gold total excludes `UnrealShare.u`, which failed to load in that installation.

If you used UVQConv 2.8, [run the converter again](README.md#convert-textures)
to pick up additional textures and correct transparency in masked textures.
CIFDrv can still read your existing `.VQT` files.

## Conversion results

The Windows x64 tests on 20 December 2026 used copies of 189 packages from
Unreal Gold and 145 from Unreal 226f. The packages came from `System`,
`Textures`, `Maps` and `Music`. Your totals depend on the game version,
patches and add-ons you have installed.

| Game | UVQConv | Textures found | Converted | Skipped | Packages that failed to load |
| --- | --- | ---: | ---: | ---: | ---: |
| Unreal Gold (227) | 2.8 | 2,963 | 2,864 | 99 | 36 |
| Unreal Gold (227) | 2.9 | 4,008 | 3,779 | 229 | 2 |
| Unreal 226f | 2.8 | 3,593 | 3,136 | 457 | 1 |
| Unreal 226f | 2.9 | 3,593 | 3,481 | 112 | 1 |

Version 2.9 produced a file for every texture that 2.8 converted. The only
existing files that changed were those that gained the transparency flag.

| Game | New files | Files with corrected transparency | Byte-identical files |
| --- | ---: | ---: | ---: |
| Unreal Gold (227) | 915 | 99 | 2,765 |
| Unreal 226f | 345 | 437 | 2,699 |

## Coverage by package

Each entry shows **converted / found** for selected packages in UVQConv 2.9.
The two installations contain different versions of some packages.

| Package | Unreal Gold (227) | Unreal 226f |
| --- | ---: | ---: |
| `Engine.u` | 38 / 43 | 28 / 28 |
| `UnrealI.u` | 153 / 155 | 114 / 115 |
| `UnrealShare.u` | Failed to load | 572 / 597 |
| `UPak.u` | 133 / 134 | Absent |
| `UMenu.u` | 41 / 137 | Absent |
| `UWindow.u` | 17 / 41 | 17 / 38 |
| `UWindowFonts.utx` | 23 / 34 | 84 / 85 |
| `Detail.utx` | 36 / 36 | 36 / 36 |
| `GenFluid.utx` | 103 / 103 | 103 / 103 |
| `GenFX.utx` | 87 / 140 | 87 / 140 |
| `Mine.utx` | 230 / 230 | 230 / 230 |
| `PlayrShp.utx` | 177 / 177 | 177 / 177 |

Both converter versions also scanned 43 maps in the Gold installation's
`Maps\UPak` folder separately. All 43 loaded, but none contained stored
textures for UVQConv to convert. The 133 textures above came from `System\UPak.u`.

## Skipped textures and package failures

| Reason in UVQConv 2.9 | Unreal Gold (227) | Unreal 226f |
| --- | ---: | ---: |
| Too small or no memory savings from compression | 185 | 112 |
| Unsupported texture format | 26 | 0 |
| Width or height above 1,024 pixels | 16 | 0 |
| Unrecognized texture properties | 2 | 0 |

The two property errors affected `DmRiot.Base.GrilleAvecSons` and
`DmRiot.Base.TerreAvecSons`. UVQConv could not read their `FootstepSound`
property.

UVQConv 2.9 could not read the name table in `Dark.unr` in either
installation. In Gold, it also could not read the import and export tables
in `UnrealShare.u`. These failures exclude entire packages from the texture
counts. For details about your installation, check `System\UVQConv.log` and
follow the [package diagnostics instructions](README.md#troubleshooting).

## Image quality and memory use

| Check | Unreal Gold (227) | Unreal 226f |
| --- | ---: | ---: |
| Files verified in both simulated CIFDrv upload modes | 3,779 | 3,481 |
| Masked textures checked | 288 | 569 |
| Pixels with incorrect transparency | 0 of 7,880,704 | 0 of 8,767,488 |
| Mean absolute colour error per channel (0–255) | 4.78 | 5.72 |
| RGB1555 base levels | 273.91 MiB | 177.32 MiB |
| VQ base levels including codebooks | 41.62 MiB | 28.96 MiB |

The image checks compared the largest mip level of every converted texture
with the original palette colours after normalization and RGB565 conversion.
The transparency check compared each masked pixel with the source palette's
transparent index.

The memory figures sum all converted textures in each installation.
The tests ran without launching either game, so they do not measure video
memory use during play or verify rendering on Rage Pro hardware.
