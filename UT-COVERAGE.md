# UVQConv 2.9 source candidate for UT

The package counts below come from static inspection. Synthetic tests cover
version 69 parsing. Full game coverage remains unverified.

## What the install contains

The top-level System/*.u, Textures/*.utx and Maps/*.unr headers included
66 v69 packages. UVQConv 2.8 rejected these at the summary gate. Some
contain no textures. Counts below are serialized Texture exports from
selected packages, before size, palette, format and other eligibility checks.
They are neither conversion results nor a forecast for the reported ~5,500 targets.

| Package | Version | Exports | Relevant records |
| --- | ---: | ---: | --- |
| UTMenu.u | 69 | 103 | 35 bMasked tags |
| UMenu.u | 69 | 107 | 16 bMasked tags |
| UWindow.u | 69 | 39 | 23 bMasked tags |
| Botpack.u | 69 | 772 | 746 three-byte Palette references, including HudElements1 |
| UWindowFonts.utx | 68 | 34 | 33 bMasked tags |
| LadderFonts.utx | 68 | 18 | 17 bMasked tags |
| CTF-Coret.unr | 68 | 2 | Includes Screenshot |
| Coret_FX.utx | 68 | 44 | A_Wal2 has a native P8 chain |
| DecayedS.utx | 68 | 336 | Includes float frame rates |
| FractalFX.utx | 68 | 13 | 12 bHasComp tags |
| PlayrShp.utx | 61 | 177 | Includes float frame rates |

Coret's own package and Coret_FX already pass the version gate. Inspect
external packages separately. Other names in the map include CTF, Detail,
GenFluid, ShaneSky and SkyBox. No causal link to the precaching GPF or
menu VRAM errors has been established.

## Reader changes and limits

References under the UT432 public SDK
include Core/Inc/UnObjVer.h (69), UnLinker.h (GUID and generations from
68), UnNames.h (property types), UnTemplate.h (lazy offsets after 61)
and Engine/Inc/UnTex.h (FMipmap, Mips and CompMips).

* Bound generations by available header bytes. Engine.u has 17. Prefer
  NUL-terminated names through v63 independently of lazy mip offsets.
* Read size-prefixed compact references (55 03 in hexadecimal), skip
  four-byte floats and interpret D3 00 as true with zero payload. This
  also affects older Unreal textures with these tags. The VQT layout and
  RGB565 encoder are unchanged. Older sidecars remain readable. A sidecar
  previously encoded as opaque may need selective regeneration to carry
  the corrected chroma flag. No blanket Unreal reconversion is required.
* For bHasComp with CompFormat=3, use native pixels only. Require matching
  counted chains, lazy offsets, byte sizes, dimensions and exact export end.
  FractalFX.jptrim2A_01 has nine P8 and nine DXT1 levels. The 2x2 and
  1x1 compressed levels each occupy one eight-byte block.
* Native DXT1, RGB8, unknown formats, unsupported or malformed companion
  pairs, missing palettes and unrecognized layouts remain skips. Only
  serialized Texture exports are queued. Procedural subclasses are outside
  that scan. Realtime, parametric, empty, over-1024, under-8 on either axis
  and uneconomical textures stay on the existing fallback path.

## Verification deferred until optimized 86Box

1. Build both architectures in a spare source copy. Run tests/package.py
   from the repository root with both new executables. Compare
   the v68 RGB16 fixture and legacy Unreal v61/v68 outputs against 2.8,
   accounting for intentional mask and eligibility changes.
2. Use scratch copies of the packages above and their palette dependencies.
   Compare per-package counts and skip reasons. Check Botpack.HudElements1,
   masked font pages and the FractalFX pair. Include damaged length, count,
   dimension and offset cases that must produce no sidecar.
3. Inspect generated sidecars with CIFDrv's tests/pixelcheck.py against a scratch
   System folder using an x86 VC6 shell, Python 3, NumPy and Pillow.
   Confirm mask flags, transparent index zero, opaque black and colour.
4. Keep runtime evidence separate. Compare menu and Coret registration,
   fallback and eviction counters at 640x480 with 2 MiB and the reported
   400x300 with 3 MiB. Track the GPF in the renderer investigation.
