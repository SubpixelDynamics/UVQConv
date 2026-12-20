# UVQConv

Convert Unreal Gold and Unreal Tournament textures to ATI Rage Pro vector
quantization sidecars for CIFDrv. Version 2.9 is a development candidate
with support for reading UT package version 69. See [UT coverage](UT-COVERAGE.md)
for parser limits and remaining game tests.

## Convert textures

Download the ZIP from [GitHub Releases](https://github.com/SubpixelDynamics/UVQConv/releases).
Each successful build on a main push gets a separate release tagged with
the workflow run number and short commit ID. Verify the downloads against
`SHA256SUMS.txt`. Pull requests and manual runs do not publish releases.

Use a modern Windows machine. Extract the **UVQConv-Windows** artifact and
keep both executables beside the launcher. Work on a copy of the game tree
or back up existing sidecars before converting.

```bat
UVQCONV-WIN10.BAT -t4 "D:\Games\UnrealGold"
UVQCONV-WIN10.BAT /DIAG "D:\Games\UT\System\Botpack.u"
```

The launcher selects x86 or x64. Omit `-t4` to use the automatic thread count.
Pass the game root containing the System and Textures directories. The converter
writes `.VQT` files and `UVQConv.log` in System for a recognised game installation.
Inspect the log for skips and failures. Copy the generated sidecars to the
matching game's System folder on the target PC. Keep the original packages.

An explicit game folder takes precedence over the launch directory. The
converter also scans external package locations listed under `[Core.System]`
in `System\Unreal.ini` or, if absent, `System\UnrealTournament.ini`. Relative
`Paths=` entries resolve from System. Outside a game tree output goes to
the working directory.

The diagnostic command inspects one package without converting it. It returns
a nonzero status for a missing file or a failed summary, table or name parse.
Use `--help` for the command syntax. Worker counts must be between 1 and 64.

## Build and test

Use Python 3 and Visual Studio 2022 with desktop C++ tools for x86 and x64.
From a normal command prompt at the repository root run

```bat
call ci\test.cmd
```

For a build alone, run `BUILD-WIN10.BAT`. Set VCVARSALL to the full path
of vcvarsall.bat if VS discovery is unavailable. Outputs are UVQConv-x86.exe
and UVQConv-x64.exe.

[GitHub Actions](.github/workflows/ci.yml) builds both executables, tests the
encoder, compares synthetic v61, v68 and v69 package results, and tests
parallel processing and write failures. The Windows artifact contains both
executables and the launcher. The tests need no game data or private repos.

## Format references

The implementation uses the Unreal package format and ATI 3D CIF VQ format.
Source comments document references to ATI SDK 4.1, including its example
textures. No vendor SDK or game content is distributed with the source.
Use game files and generated textures in accordance with their licences.
