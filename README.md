# UVQConv 3.1

UVQConv converts textures from Unreal Gold, Unreal Tournament (1999) and Deus Ex into
vector-quantized textures for the CIFDrv renderer on ATI Rage Pro cards.
These compressed textures use less video memory. UVQConv writes a separate
`.VQT` file for each converted texture and leaves the original game packages
unchanged.

UVQConv skips texture pages owned by Unreal font objects to preserve text
quality. It leaves any previously converted pages on disk. Use a CIFDrv
build that ignores font `.VQT` files if you already converted those pages.

See the conversion results and known limitations for
[Unreal Gold and Unreal 226f](UNREAL-COVERAGE.md),
[Unreal Tournament (1999)](UT-COVERAGE.md) and
[Deus Ex](DEUSEX-COVERAGE.md).

## Download

Download the `UVQConv-Windows-*.zip` file from
[GitHub Releases](https://github.com/SubpixelDynamics/UVQConv/releases).
Extract all three files into one folder on a Windows PC. The launcher
selects the x86 or x64 executable automatically.

You need a copy of the game files to run the converter. To use the textures
in the game, you also need CIFDrv, which is available separately.

## Convert textures

1. Find the game folder that contains both `System` and `Textures`.
   Back up any existing `.VQT` files you want to keep. Running UVQConv
   again replaces files with matching names and overwrites `UVQConv.log`.
2. Open Command Prompt in the folder where you extracted UVQConv.
3. Run the command for your game, replacing the quoted path with your game folder.

   **Unreal Gold**

   ```bat
   UVQCONV-WIN10.BAT "D:\Games\UnrealGold"
   ```

   **Unreal Tournament**

   ```bat
   UVQCONV-WIN10.BAT "D:\Games\Unreal Tournament"
   ```

   **Deus Ex**

   ```bat
   UVQCONV-WIN10.BAT "D:\Games\Deus Ex"
   ```

   Use the full game folder. All 83 maps on the Deus Ex 1.002f retail CD
   reference textures stored in other packages. Scanning the `.dx` maps
   alone won't produce texture files for those levels.

4. Check the conversion summary and open `System\UVQConv.log` for details
   about individual textures and packages.
5. If you play on another PC, copy the generated `.VQT` files into the
   matching game's `System` folder on that PC. If you converted the game
   in place, the files are already there. Keep the original packages installed.

UVQConv chooses the thread count automatically. To limit it to four workers,
run `UVQCONV-WIN10.BAT -t4 "D:\Games\UnrealGold"`. The range is 1 to 64.

## Troubleshooting

**No packages found.** Check the `scanning` path printed at startup.
UVQConv scans `.utx`, `.u`, `.unr`, `.umx` and `.dx` files. For packages outside
the game folder, check the `Paths=` entries under `[Core.System]`. UVQConv
reads the first available file in `System` in this order — `Unreal.ini`,
`UnrealTournament.ini`, then `DeusEx.ini`. Relative paths start from `System`.

**Output files missing.** Check the `output` path printed at startup.
If UVQConv cannot find a game folder containing both `System` and
`Textures`, it writes the files to the current working directory.

**Textures skipped.** Check the `Textures` summary in `UVQConv.log`.
Each skipped texture falls into one of three groups.

| Result | Meaning |
| --- | --- |
| Intentionally excluded | The texture is a font page, is too small, saves no memory, has no stored pixels or needs the game to generate them. |
| Unsupported | The texture exceeds 1,024 pixels on either axis, requires blended alpha or uses an unsupported format. |
| Failed | UVQConv could not read the texture or its palette, allocate memory or write the file. Search the log for the texture name and check the reported reason. |

**Package failed.** To inspect one package without converting it, run
the following command with the path to the affected file.

```bat
UVQCONV-WIN10.BAT /DIAG "D:\Games\Unreal Tournament\System\Botpack.u"
```

## Build from source

Install Visual Studio 2022 with the desktop C++ tools for x86 and x64.
From the repository root, run `BUILD-WIN10.BAT` to build both executables.

To build and run the tests, install Python 3 and run `ci\test.cmd` from
the repository root. The tests use synthetic packages and require no game files.
