/*===============================================================================
        UVQConv.cpp 2.9 - Unreal 1 (226) / UT432 texture -> ATI 3D Rage Pro VQ converter.

        2.6 - THE 565 CODEBOOK FORMAT (Mandrill.vqt proven) on the 2.5 real-v68 layer:
        2.4 could trial its way to the v68 NAME table, but its object
        parsing still assumed the UT-era new-style tags, and its reader 1
        encoded the name length EXCLUDING the NUL - a synthetic-package
        artifact.  Real 226 files: name length INCLUDES the NUL (UnrealI.u
        offset 112: 05 4E 6F 6E 65 00 = len 5, "None\0"), properties are
        the OLD-STYLE [AR name][BYTE kind] tags with OBJECT kind 0x15 and
        the terminator matched by NAME (226 name tables carry ~80
        "None" duplicates), mips are [i32 EndPos][AR Num][data][USize]
        [VSize][UBits][VBits] with EndPos = the absolute file position
        past the texels, and the palette count is compact OR INT (exact
        object end decides).  Validated: UnrealI.u 116/117 textures +
        UMenu.u 48/143 (the skips are the VRAM-saving too-small rule -
        correct behavior), 164 .VQT files, zero parse failures.

        2.2x - THE WINDOWS 10 MULTITHREADED BUILD OF 2.2 (same .VQT output):
        2.2 converts one texture at a time, which is correct on the single-
        CPU Win98 target but leaves a modern machine idle: the 4-hour Win98
        run is k-means codebook training, pure CPU.  2.2x splits the run
        into three phases that keep the OUTPUT IDENTICAL to 2.2:
          Phase 1 (serial): the scan and package parse walk exactly 2.2's
            order; every Engine.Texture export becomes a task in ONE ordered
            queue; package header lines are captured, not printed yet.
          Phase 2 (N workers): each worker claims the next task with one
            atomic fetch-add and converts it.  A texture's output depends
            ONLY on its own package bytes and export index - every
            intermediate is a local, the block sort is a total order over
            DISTINCT blocks (count, then texel words), and all math is
            32-bit integer - so the .VQT bytes are bit-identical to the
            serial build no matter which worker runs what, when.
          Phase 3 (serial drain): replays every captured line in Phase-1
            order, so UVQConv.log is line-for-line the serial log, and
            releases store records exactly where 2.2 released them.
        Correctness fixes that threading forced (both latent in 2.2):
          - the winning compact-index variant is now STORED on the package
            (was a global that the next package's trial could overwrite
            before a store-cached package's object data was parsed);
          - the package store has one recursive lock; a cross-package
            palette source is pinned (RefCount++) under that lock BEFORE
            its data can be read, and Release() refuses RefCount > 0.
        Threads: Win32 CreateThread on Windows (kernel32 only, no runtime
        DLL dependency), pthreads on the POSIX test build.  -tN overrides,
        default = one thread per logical CPU, max 64.

        Converts every native Unreal texture found in the scanned packages
        into an ATI VQ compressed texture file (.VQT) written to the
        game's System folder (auto-detected; falls back to the current
        directory), ready for CIFDrv 2.3.1's VQ texture cache.

        2.2 FIX NOTES - why Unreal's own System packages (UPak.u,
        UnrealI.u, UnrealShare.u, UWindow/UMenu content) and the RTNP maps
        still said "not a parseable Unreal package" under 2.1:
          Those files are PACKAGE VERSION 62+ (the 226/UT era).  The 2.1
          table parser only knew the v61-era layout facts.  Three things
          can differ in v62+ files, and guessing is forbidden - so 2.2
          TRIES each combination and lets the FILE decide, the same
          method that fixed the v61 round:
            1. compact-index packing (variant A/B - existed in 2.1);
            2. FName layout: one compact index (v61 proven) OR a compact
               index followed by a 4-byte INT number;
            3. object data AFTER the tables (UT-era writer) or BEFORE the
               tables (the Unreal 1 writer of the v61 texture files).
          A combination is accepted only when the import table fills its
          region exactly, the export table parses with sane indices, and
          every object lands on the correct side of the tables.  The run
          log prints the winning layout per package.
          Also new in 2.2:
            - parse-failure diagnostics: the run log names the STAGE that
              rejected a package (summary / name table / import table /
              export table / object placement) instead of a bare "not
              parseable".
            - Unreal.ini [Core.System] Paths scan: after the full-tree
              scan, the converter walks EXACTLY the patterns the engine
              itself loads (read from <game root>\System\Unreal.ini), so
              packages living outside the standard folders - menu fonts,
              UPak content - are found wherever the install put them.
          The v61 texture path, naming and .VQT container are unchanged
          (byte-identical to 2.1, which converted all 244 stored textures
          of the shipped Unreal Gold 226 texture packages).

        2.1 FIX NOTES (history) - why the previous build converted 0 files from the
        shipped Unreal Gold 226 texture packages (Male3Skins.utx /
        MenuGr.utx / Mine.utx):
          The copy of UVQConv.cpp inside the previous package was an older
          build whose name-table loader only accepted the v68-era package
          layout (name table adjacent to the next table).  The shipped
          Unreal Gold 226 texture files are PACKAGE VERSION 61 with the
          old layout - header, names, OBJECT DATA, imports, exports - so
          every package failed validation and the run ended at
          "0 texture(s) converted, N package(s) skipped/failed".
          2.1 changes:
            - name table accepts the v61 layout (the region may end at
              the first object's SerialOffset).  Proven against the three
              files above: all 244 stored textures parse and convert,
              byte-exact, zero diagnostics.
            - game-root auto-detection (folder holding Textures\ and
              System\, found by walking up from the current directory and
              from the exe's own folder): running UVQConv with no argument
              from the game's System folder converts the whole game.
            - output + a real UVQConv.log (the previous build wrote none)
              go to the System folder, where CIFDrv.dll looks.
            - cross-package palettes resolve in the package's folder, the
              game root, Textures\ and System\; unreferenced packages are
              released after conversion (full-tree scans stay small in
              RAM: music .umx and maps .unr carry no textures).
            - VC6-safe control flow (no goto across initializers),
              always-terminating path formatting, process-once store.

        Every format decision below is taken from code that runs on the
        target hardware, not from guesses.  Sources:

        ATI 3D CIF SDK v4.1 (ragesdk):
          include/ATI3DCIF.H
            - C3D_ETF_VQ          = 20   (the one VQ texel format)
            - C3D_ECI_TMAP_VQ     = 4    ("256 entry codebook" palette kind)
            - C3D_CODEBOOKENTRY   { ul, ur, ll, lr : C3D_UINT16 }
              one codebook entry = the FOUR TEXELS of a 2x2 texel block,
              each texel a 16-bit word packed in the DISPLAY format
              (this target: RGB1555 - the driver's GFX1 test proved
              RGB1555-packed words sample pixel-exact on the 5:5:5 desktop).
          docs + SDK-C02700 manual ch. 4 "Vector Quantization (VQ) Compression"
            - codebook created with ATI3DCIF_TexturePaletteCreate(
              C3D_ECI_TMAP_VQ, cb[256], &hTXPal)  (Example 1)
            - TMap.eTexFormat = C3D_ETF_VQ; apvLevels[0] = index map;
              u32MaxMapX/YSizeLg2 = LOG2 OF THE TEXEL dims (Example 2:
              "64x64 VQ Texture" -> 6, 6); clrTexChromaKey = black;
              one codebook shared by ALL mipmap levels.
          samples/Rproex4/vqlib.{h,cpp}  (proven on target hardware)
            - VQT file container: "1tqv" (2.6, 565-native codebook) + texel
              dims + mip mask + bit size; "0tqv" = the 2.2-2.5 1555-packed
              containers, converted to 565 by CIFDrv 2.3.12 at load
              + chroma0 flag, then the 2048-byte codebook, then one index
              map per mip:  index bytes = (texelW/2) * (texelH/2)
              ("the index length is going to be 1/2 the width and 1/2 the
              height"; bfBits = 8 "because the index array is a BYTE").
              One byte = the codebook index of ONE 2x2 texel block,
              row-major, rows of texelW/2 bytes.
            - mip loop: texel dims halve every level; the smallest mip a
              real file carries is texel 4x4, and the TMAP the sample
              registers references the chain down to the INDEX-4x4 map
              (texel 8x8) with the tail slots pointing at that smallest
              referenced map.  This converter therefore emits the chain
              down to TEXEL 8x8 only (index maps 4x4 and up).
          samples/Knight/common/vqt.cpp + Ati3dCIFx.cpp (proven on HW)
            - VQT codebook is 256 * VqtCodebookEntry (4 x WORD = 2048 bytes)
            - "CIF needs to know the size in post-palette texels": the TMAP
              size fields are texel dimensions, twice the index map's.
          bmpetc/Mandrill.vqt byte audit (a real SDK file):
            20-byte header + 2048-byte codebook + 4096 index bytes =
            6164 bytes for a 128x128 texel single-map texture: 64x64 index
            bytes, exactly (W/2)*(H/2).
          CIFPROBE (machine-proven on THIS target card, upload/cifprobe.log):
            - TexturePaletteCreate(kind=4 VQ) accepted; a 256x256 VQ
              texture registered with u32Size=88, format=20, Lg2 8/8 and
              a 128x128-byte index map + 2 KB codebook ("16 KB index map +
              2 KB codebook, ~2.3 bpp"); 120 VQ textures accepted.

        Unreal Engine 1 v226 headers (work/u226):
          Core/Inc/UnObjVer.h
            - PACKAGE_FILE_TAG    = 0x9E2A83C1
            - PACKAGE_FILE_VERSION= 68   (what Unreal Gold 226 writes)
            - PACKAGE_MIN_VERSION = 60

        PACKAGE VERSION 61 - what the shipped Unreal Gold 226 texture
        files ACTUALLY are (Male3Skins.utx / MenuGr.utx / Mine.utx are all
        FileVersion 61; the 226 engine loads v60+, UnObjVer.h).  Every
        v61 rule below was proven by machine-auditing those three files
        (all 244 stored textures + 37 palettes parse and validate
        end-to-end; rendered bitmaps match the game):
          - Summary (v<68 branch of FPackageFileSummary<<, UnLinker.h):
            Tag, FileVersion(INT), PackageFlags, NameCount, NameOffset,
            ExportCount, ExportOffset, ImportCount, ImportOffset,
            HeritageCount, HeritageOffset (the FGuid sits at
            HeritageOffset, inline right after the field).
          - FILE LAYOUT: header, name table, OBJECT DATA, import table,
            export table - the tables are at the END of the file, so the
            name table is NOT adjacent to the imports (the name region
            ends exactly where the first object's SerialOffset begins;
            audited equal in all three files).
          - Name table: NUL-terminated name + DWORD flags per entry
            (flag stride proven: 4-byte flags consume exactly NameCount
            sane names and land on the first object in all 3 files).
            "None" sits at ANY name index (Male3Skins 0, Mine 2, MenuGr 3)
            - the property terminator is the "None" STRING.
          - Imports/exports: same field layout as v68 (UnLinker.h
            FObjectExport<</FObjectImport<<: compact ClassIndex,
            compact SuperIndex, INT PackageIndex, compact FName,
            DWORD ObjectFlags, compact SerialSize, compact SerialOffset).
          - Old-style tagged properties (v<64, UnObjBas.cpp is not public
            so the enum was machine-derived from the 244 textures): tag =
            compact Name + BYTE Type + value, terminator = name "None":
              0x01 BYTE   1 byte   (UBits, VBits)
              0x05 OBJECT compact index (Palette, DetailTexture)
              0x22 INT    4 bytes  (USize, VSize, UClamp, VClamp, InternalTime)
              0x2a STRUCT compact StructName + native value
                          ("Color" = R,G,B,A bytes; MipZero, MaxColor)
              0xa2 5 bytes opaque (InternalTime tail; exactly one per
                          texture in all 244 - skipped, not needed)
              0xd3 BOOL   zero length   (bMasked, bParametric, bRealtime)
            Note "bMasked" exists in v61-era UTexture (it is gone from the
            v224 UnTex.h class, but Mine.utx textures carry it) - the
            masked flag comes from bMasked here, PolyFlags&PF_Masked in
            v68 files; both are captured.
          - UPalette::Serialize (v61): tagged props ("None" only) then
            TArray<FColor>: COMPACT count (256) + 256 x R,G,B,A bytes
            (1027-byte palette objects: 1 + 2 + 1024 - audited).
          - UBitmap::Serialize (v61): tagged props then the Mips array;
            there is NO serialized Format field (all v61 bitmaps are P8
            via their Palette property; Format keeps its UnTex.h default
            TEXF_P8 = 0).
          - FMipmap<< (v61): UBitmap::Mips = TArray<FMipmap> = COMPACT
            count, then per mip: TLazyArray<BYTE> in the v<=61 form
            (UnTemplate.h: AR_INDEX(SkipCount) = element count = bytes,
            data follows, NO EndPos - that is the v>61 form), then
            USize(INT), VSize(INT), UBits(BYTE), VBits(BYTE).  The chain
            ends exactly at SerialSize in all 244 audited textures.
          Core/Inc/UnArc.h
            - INT/DWORD/FLOAT serialize as 4 little-endian bytes; BYTE as 1
            - AR_INDEX(x) = FCompactIndex, the 7-bit variable-length index
              (first byte: 6 value bits, 0x40 = more bytes follow,
              0x80 = the value is negative; continuation bytes: 7 value
              bits, 0x80 = more).  The parser validates every table it
              produces against the file's own table regions and falls back
              to an alternate packing only if the primary one fails.
          Core/Inc/UnLinker.h (UT432 header, same family v226 writes)
            - FPackageFileSummary: Tag, FileVersion, PackageFlags,
              NameCount/NameOffset, ExportCount/ExportOffset,
              ImportCount/ImportOffset; v>=68 adds FGuid + Generations,
              v<68 has HeritageCount/HeritageOffset instead.
            - FObjectExport<<: AR_INDEX(ClassIndex), AR_INDEX(SuperIndex),
              INT PackageIndex, FName ObjectName, DWORD ObjectFlags,
              AR_INDEX(SerialSize), AR_INDEX(SerialOffset) if size != 0.
            - FObjectImport<<: FName ClassPackage, FName ClassName,
              INT PackageIndex, FName ObjectName.
            - object index convention: >0 = exports[i-1], <0 = imports[-i-1].
          Core/Inc/UnTemplate.h
            - TLazyArray<< (v>61) writes [INT EndPos][TArray]: the EndPos
              field holds the absolute file position just past the data -
              a per-mipmap self-check we validate.
          Engine/Inc/UnTex.h
            - FColor = BYTE R,G,B,A  (Intel byte order)
            - UPalette = TArray<FColor> Colors
            - ETextureFormat: TEXF_P8=0, TEXF_RGBA7=1, TEXF_RGB16=2,
              TEXF_DXT1=3, TEXF_RGB8=4, TEXF_RGBA8=5
            - FMipmap<<: DataArray (TLazyArray<BYTE>) then USize, VSize,
              UBits, VBits;  UTexture::Serialize = tagged properties then
              the Mips array (TArray<FMipmap>).
            - FTextureInfo.Texture = UTexture* -> the driver can derive the
              "Package.Texture" key from the object's name + outer chain.
          Engine/Inc/UnObj.h
            - PF_Masked = 0x00000002  (the UE1 "index 0 = transparent"
              texture flag; the CIFDrv masked path already maps this onto
              the RGB1555 texel alpha bit with C3D_ETEXOP_ALPHA_MASK)

        Output: one "<Package>.<Group...>.<Texture>.VQT" file per texture,
        written into the game's System folder when a game root is detected
        (else the current directory), in the Rproex4 VQT container, with
        RGB1555 (display-format) codebook texel words.  CIFDrv 2.3.1+
        loads these by name at cache-miss time.  A full UVQConv.log lands
        next to the files.
===============================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <windows.h>
#define UVQ_SLASH "\\"
#else
/* POSIX build of the same code (sandbox test build only). */
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fnmatch.h>
#include <pthread.h>
#include <time.h>
#define UVQ_SLASH "/"
#endif

#include <time.h>

/* 2.2x: thread-local storage.  g_IndexVariant is read while parsing
   object data (UVQ_Index), which now runs on worker threads - each
   worker carries the variant of the package it is parsing. */
/* C++11 thread_local: supported by MinGW-w64/clang-cl/MSVC 2015+ and by
   the POSIX test build.  (MSVC6 has no TLS keyword - 2.2x does not target
   VC6; the Win98 converter stays UVQConv 2.2.) */
#define UVQ_TLS thread_local

typedef unsigned char  u8;
typedef signed   char  i8;
typedef unsigned short u16;
typedef signed   short i16;
typedef unsigned int   u32;
typedef signed   int   i32;

/* VC6-era compatibility (this tool builds with the same VC6 that builds
   CIFDrv; MSVC6 has __int64 and _snprintf but no C99 long long).      */
#if defined(_MSC_VER) && _MSC_VER < 1300
typedef __int64        i64;
#else
typedef long long      i64;
#endif
#if defined(_MSC_VER) && _MSC_VER < 1900
#define UVQ_VSNPRINTF _vsnprintf
#else
#define UVQ_VSNPRINTF vsnprintf
#endif

/*---------------------------------------------------------------------------------------
        Constants - all from the sources quoted in the header comment.
---------------------------------------------------------------------------------------*/

#define UVQ_FILE_TAG        0x9E2A83C1u   /* UnObjVer.h PACKAGE_FILE_TAG   */
#define UVQ_VER_MIN         60            /* UnObjVer.h PACKAGE_MIN_VERSION */
#define UVQ_VER_MAX         69            /* UnObjVer.h PACKAGE_FILE_VERSION */

/* Engine/Inc/UnObj.h PolyFlags (only the bits the converter needs) */
#define UVQ_PF_Masked       0x00000002u

/* Engine/Inc/UnTex.h ETextureFormat */
enum
{
        TEXF_P8    = 0x00,
        TEXF_RGBA7 = 0x01,
        TEXF_RGB16 = 0x02,
        TEXF_DXT1  = 0x03,
        TEXF_RGB8  = 0x04,
        TEXF_RGBA8 = 0x05
};

/* Rproex4/vqlib.h VQT container */
#define UVQ_VQ_BITS         8             /* "the index array is a BYTE"  */

/* Proven VQ chain (Rproex4): index maps referenced down to index 4x4,
   i.e. texel 8x8.  Textures smaller than this stay with CIFDrv's
   proven RGB1555 arena path - they are at most 64 bytes each. */
#define UVQ_MIN_TEXEL       8
#define UVQ_MAX_CHAIN       12            /* safety bound on chain levels */

#define UVQ_MAX_PATH        512
#define UVQ_MAX_NAME        96

/* per-texel distance weight when one side is transparent and the other
   is not: transparent texels must never share a codebook entry with
   opaque ones (the alpha bit is per texel, so mixing would break masks)
   - the actual constant now lives above UVQ_WordDist.                  */

/*---------------------------------------------------------------------------------------
        Small utilities.
---------------------------------------------------------------------------------------*/

static void UVQ_SafeCopy( char* Dst, size_t DstSize, const char* Src )
{
        size_t i;
        for( i=0; i+1<DstSize && Src[i]; i++ )
                Dst[i] = Src[i];
        Dst[i] = 0;
}

static int UVQ_FileExists( const char* Path )
{
        FILE* F = fopen( Path, "rb" );
        if( !F )
                return 0;
        fclose( F );
        return 1;
}

/*---------------------------------------------------------------------------------------
        Formatting + paths.  UVQ_Fmt always NUL-terminates (the VC6-era
        _vsnprintf does not).  The game-root detection lets a bare run
        from the game's System folder convert the whole game tree.
---------------------------------------------------------------------------------------*/

static int UVQ_Fmt( char* Dst, size_t Size, const char* Fmt, ... )
{
        va_list Va;
        int     N;
        if( Size == 0 )
                return -1;
        va_start( Va, Fmt );
        N = UVQ_VSNPRINTF( Dst, Size - 1, Fmt, Va );
        va_end( Va );
        if( N < 0 || (size_t) N >= Size )
        {
                Dst[Size - 1] = 0;
                return -1;
        }
        Dst[N] = 0;
        return N;
}

static int UVQ_IsDir( const char* Path )
{
#ifdef _WIN32
        DWORD A = GetFileAttributesA( Path );
        return ( A != 0xFFFFFFFF && ( A & FILE_ATTRIBUTE_DIRECTORY ) ) ? 1 : 0;
#else
        struct stat ST;
        if( stat( Path, &ST ) != 0 )
                return 0;
        return S_ISDIR( ST.st_mode ) ? 1 : 0;
#endif
}

static int UVQ_GetCwd( char* Out, size_t OutSize )
{
#ifdef _WIN32
        DWORD N = GetCurrentDirectoryA( (DWORD) OutSize, Out );
        if( N == 0 || (size_t) N >= OutSize )
                return 0;
        Out[OutSize - 1] = 0;
        return 1;
#else
        if( !getcwd( Out, OutSize ) )
                return 0;
        return 1;
#endif
}

/* The folder the EXE lives in ("." when it cannot be determined). */
static void UVQ_GetExeDir( char* Out, size_t OutSize )
{
#ifdef _WIN32
        char  Exe[UVQ_MAX_PATH];
        DWORD N = GetModuleFileNameA( NULL, Exe, (DWORD) sizeof(Exe) );
        char* Slash;
        Exe[ sizeof(Exe) - 1 ] = 0;
        if( N == 0 || (size_t) N >= sizeof(Exe) )
        {
                UVQ_SafeCopy( Out, OutSize, "." );
                return;
        }
        Slash = strrchr( Exe, '\\' );
        {
                const char* Slash2 = strrchr( Exe, '/' );
                if( Slash2 > Slash )
                        Slash = (char*) Slash2;
        }
        if( Slash )
                *Slash = 0;
        else
                UVQ_SafeCopy( Exe, sizeof(Exe), "." );
        UVQ_SafeCopy( Out, OutSize, Exe );
#else
        long N = readlink( "/proc/self/exe", Out, (size_t)( OutSize - 1 ) );
        char* Slash;
        if( N <= 0 )
        {
                UVQ_SafeCopy( Out, OutSize, "." );
                return;
        }
        Out[N] = 0;
        Slash = strrchr( Out, '/' );
        if( Slash && Slash != Out )
                *Slash = 0;
        else
                UVQ_SafeCopy( Out, OutSize, "." );
#endif
}

/* Case-insensitive compare with both slash kinds folded - enough for
   comparing two paths produced on this same machine. */
static int UVQ_PathSame( const char* A, const char* B )
{
        size_t LA = strlen( A ), LB = strlen( B ), i;
        if( LA != LB )
                return 0;
        for( i=0; i<LA; i++ )
        {
                char a = (char) tolower( (unsigned char) A[i] );
                char b = (char) tolower( (unsigned char) B[i] );
                if( a == '\\' )
                        a = '/';
                if( b == '\\' )
                        b = '/';
                if( a != b )
                        return 0;
        }
        return 1;
}

/* 1 when Inner equals Outer or sits below it. */
static int UVQ_PathInside( const char* Outer, const char* Inner )
{
        size_t LO = strlen( Outer ), i;
        char   A, B, C;
        if( LO == 0 || strlen( Inner ) < LO )
                return 0;
        for( i=0; i<LO; i++ )
        {
                A = (char) tolower( (unsigned char) Outer[i] );
                B = (char) tolower( (unsigned char) Inner[i] );
                if( A == '\\' )
                        A = '/';
                if( B == '\\' )
                        B = '/';
                if( A != B )
                        return 0;
        }
        if( Inner[LO] == 0 )
                return 1;
        C = Inner[LO];
        if( C == '\\' || C == '/' )
                return 1;
        /* Outer ends in a slash (drive root "C:\"): anything below is
           inside. */
        A = Outer[LO - 1];
        return ( A == '\\' || A == '/' ) ? 1 : 0;
}

/* Directory part of a path ("." when there is none). */
static void UVQ_DirOf( const char* Path, char* Out, size_t OutSize )
{
        const char* S1 = strrchr( Path, '/' );
        const char* S2 = strrchr( Path, '\\' );
        const char* Slash = ( S1 > S2 ) ? S1 : S2;
        size_t N;
        if( Slash && Slash != Path )
        {
                N = (size_t)( Slash - Path );
                if( N >= OutSize )
                        N = OutSize - 1;
                memcpy( Out, Path, N );
                Out[N] = 0;
                return;
        }
        UVQ_SafeCopy( Out, OutSize, "." );
}

/* The auto-detected game root ("" when none).  Cross-package palette
   search falls back to these folders - Unreal's package namespace is
   flat across the game tree. */
static char g_GameRoot[UVQ_MAX_PATH];
static char g_OutputDir[UVQ_MAX_PATH];      /* where .VQT + log are written */
static char g_SearchDirs[8][UVQ_MAX_PATH];
static int  g_NumSearchDirs = 0;

static void UVQ_AddSearchDir( const char* Dir )
{
        int i;
        if( !Dir || !Dir[0] || g_NumSearchDirs >= 8 )
                return;
        for( i=0; i<g_NumSearchDirs; i++ )
                if( strcmp( g_SearchDirs[i], Dir ) == 0 )
                        return;
        UVQ_SafeCopy( g_SearchDirs[ g_NumSearchDirs++ ], UVQ_MAX_PATH, Dir );
}

/* A game root is a folder that holds both Textures and System. */
static int UVQ_IsGameRoot( const char* Dir )
{
        char Buf[UVQ_MAX_PATH];
        UVQ_Fmt( Buf, sizeof(Buf), "%s%sTextures", Dir, UVQ_SLASH );
        if( !UVQ_IsDir( Buf ) )
                return 0;
        UVQ_Fmt( Buf, sizeof(Buf), "%s%sSystem", Dir, UVQ_SLASH );
        return UVQ_IsDir( Buf );
}

/* Strip the last path component ("/a/b/c" -> "/a/b", "C:\X\Y" ->
   "C:\X").  Returns 0 when there is no parent above. */
static int UVQ_ParentDir( char* Dir )
{
        size_t N = strlen( Dir );
        if( N == 0 )
                return 0;
        if( N == 1 && ( Dir[0] == '/' || Dir[0] == '\\' ) )
                return 0;               /* "/" or "\"                     */
        if( N == 2 && Dir[1] == ':' )
                return 0;               /* "C:"                           */
        if( N == 3 && Dir[1] == ':' && ( Dir[2] == '\\' || Dir[2] == '/' ) )
                return 0;               /* "C:\"                          */
        /* strip trailing slashes (keep at least one character)          */
        while( N > 1 && ( Dir[N-1] == '\\' || Dir[N-1] == '/' ) )
        {
                N--;
                Dir[N] = 0;
        }
        /* strip the last component                                      */
        while( N > 0 && Dir[N-1] != '\\' && Dir[N-1] != '/' )
                N--;
        if( N == 0 )
                return 0;
        Dir[N] = 0;
        /* drop the trailing separator unless this is a root itself      */
        while( N > 1 && ( Dir[N-1] == '\\' || Dir[N-1] == '/' )
        && !( N == 3 && Dir[1] == ':' ) )
        {
                N--;
                Dir[N] = 0;
        }
        return 1;
}

/* Walk up from the current directory and from the exe's own folder. */
static int UVQ_DetectGameRoot( char* Out, size_t OutSize )
{
        char Start[2][UVQ_MAX_PATH];
        int  NumStarts = 0;
        int  S, Up;
        if( UVQ_GetCwd( Start[0], sizeof(Start[0]) ) )
                NumStarts = 1;
        UVQ_GetExeDir( Start[NumStarts], sizeof(Start[0]) );
        if( Start[NumStarts][0] )
        {
                if( NumStarts == 0 || !UVQ_PathSame( Start[NumStarts], Start[0] ) )
                        NumStarts++;
        }
        for( S=0; S<NumStarts; S++ )
        {
                char Dir[UVQ_MAX_PATH];
                UVQ_SafeCopy( Dir, sizeof(Dir), Start[S] );
                for( Up=0; Up<8; Up++ )
                {
                        if( UVQ_IsGameRoot( Dir ) )
                        {
                                UVQ_SafeCopy( Out, OutSize, Dir );
                                return 1;
                        }
                        if( !UVQ_ParentDir( Dir ) )
                                break;
                }
        }
        return 0;
}

static u8* UVQ_ReadWholeFile( const char* Path, long* OutSize )
{
        FILE* F = fopen( Path, "rb" );
        long   Size;
        u8*    Data;
        if( !F )
                return NULL;
        fseek( F, 0, SEEK_END );
        Size = ftell( F );
        fseek( F, 0, SEEK_SET );
        if( Size <= 0 || Size > 64 * 1024 * 1024 )
        {
                fclose( F );
                return NULL;
        }
        Data = (u8*) malloc( (size_t) Size );
        if( !Data )
        {
                fclose( F );
                return NULL;
        }
        if( fread( Data, 1, (size_t) Size, F ) != (size_t) Size )
        {
                free( Data );
                fclose( F );
                return NULL;
        }
        fclose( F );
        *OutSize = Size;
        return Data;
}

static int UVQ_WriteWholeFile( const char* Path, const u8* Data, long Size )
{
        FILE* F = fopen( Path, "wb" );
        if( !F )
                return 0;
        if( fwrite( Data, 1, (size_t) Size, F ) != (size_t) Size )
        {
                fclose( F );
                return 0;
        }
        return fclose( F ) == 0;
}

/*---------------------------------------------------------------------------------------
        Binary reader with bounds checking (UnArc.h archive semantics:
        BYTE = 1 byte, INT/DWORD/FLOAT = 4 little-endian bytes).
---------------------------------------------------------------------------------------*/

struct FBin
{
        const u8* Base;
        const u8* P;
        const u8* End;
        int       Err;

        void Bind( const u8* InBase, long Size, long Offset )
        {
                Base = InBase;
                P    = InBase + Offset;
                End  = InBase + Size;
                Err  = 0;
        }
        size_t Pos( void ) const { return (size_t)( P - Base ); }

        u8 U8( void )
        {
                if( P >= End )
                {
                        Err = 1;
                        return 0;
                }
                return *P++;
        }
        u32 U32( void )
        {
                u32 A, B, C, D;
                A = (u32) U8();
                B = (u32) U8();
                C = (u32) U8();
                D = (u32) U8();
                return A | (B << 8) | (C << 16) | (D << 24);
        }
        i32 I32( void ) { return (i32) U32(); }

        void Skip( long N )
        {
                if( Err || N < 0 || N > End - P )
                {
                        Err = 1;
                        return;
                }
                P += N;
        }

        /* FCompactIndex (UnArc.h AR_INDEX).  Variant A = the classic UE1
           packing: first byte 6 value bits, 0x40 continuation, 0x80 sign;
           continuation bytes 7 value bits, 0x80 continuation. */
        i32 IndexA( void )
        {
                i32  Value;
                int  Shift = 6;
                u8   B     = U8();
                int  Neg   = B & 0x80;
                int  More  = B & 0x40;
                Value = (i32)( B & 0x3F );
                while( More && !Err && Shift <= 35 )
                {
                        B    = U8();
                        More = B & 0x80;
                        Value |= (i32)( B & 0x7F ) << Shift;
                        Shift += 7;
                }
                return Neg ? -Value : Value;
        }

        /* Variant B (uniform 7-bit chunks, sign flagged on the first
           byte's 0x40 bit) - only used if A fails the table validation. */
        i32 IndexB( void )
        {
                i32  Value;
                int  Shift = 7;
                u8   B     = U8();
                int  Neg   = B & 0x40;
                int  More  = B & 0x80;
                Value = (i32)( B & 0x3F );
                while( More && !Err && Shift <= 35 )
                {
                        B    = U8();
                        More = B & 0x80;
                        Value |= (i32)( B & 0x7F ) << Shift;
                        Shift += 7;
                }
                return Neg ? -Value : Value;
        }
};

/* The compact-index packing actually used by the current package.  The
   parser tries A first and falls back to B only if A's tables do not
   validate against the file's own layout - the file decides. */
static UVQ_TLS int g_IndexVariant = 0;   /* 0 = unset, 1 = A, 2 = B.
   2.2x: thread-local.  Trials set it (serial Phase 1, main thread);
   each worker task sets it from its package's stored IndexVariant
   before parsing object data. */

/* 2.2: the FName layout under trial for the current package attempt.
   0 = FName is one compact index (v61 proven); 1 = a compact index
   followed by a 4-byte INT number (the 226/UT-era alternative). */
static int  g_NameNum = 0;

/* 2.2: parse diagnostics - the run log names the stage that rejected a
   package instead of a bare "not parseable". */
static char g_ParseStage[96];
static void UVQ_SetStage( const char* Stage )
{
        int i;
        for( i = 0; i + 1 < (int) sizeof(g_ParseStage) && Stage[i]; i++ )
                g_ParseStage[i] = Stage[i];
        g_ParseStage[i] = 0;
}

/* 2.3: PARSER DIAGNOSTICS MIRROR.  2.2x emitted the parser's own
   diagnostics (name-table walks, mip block validation, trial verdicts)
   to stderr ONLY, and UVQConv.log carried none of them - the log a run
   produces was not self-sufficient, so a full-game run that rejected 60
   packages and 342 textures came back with zero usable detail.
   g_LogMirror is the run's UVQConv.log FILE*; UVQ_ERRF writes the line
   to stderr AND the mirror.  The parallel phase-2 workers also emit
   here, so the mirror writes behind g_LogLock (initialized in main). */
static FILE* g_LogMirror = NULL;
static int   g_TrialVerbose = 0;    /* /DIAG: the table trials name every gate they fail */
#ifdef _WIN32
static CRITICAL_SECTION g_LogLock;
#else
static pthread_mutex_t g_LogLock = PTHREAD_MUTEX_INITIALIZER;
#endif
static void UVQ_LogLock( void )
{
#ifdef _WIN32
        EnterCriticalSection( &g_LogLock );
#else
        pthread_mutex_lock( &g_LogLock );
#endif
}
static void UVQ_LogUnlock( void )
{
#ifdef _WIN32
        LeaveCriticalSection( &g_LogLock );
#else
        pthread_mutex_unlock( &g_LogLock );
#endif
}
static void UVQ_ERRF( const char* Fmt, ... )
{
        char    Tmp[2048];
        va_list Va;
        int     N;
        va_start( Va, Fmt );
        N = UVQ_VSNPRINTF( Tmp, sizeof(Tmp) - 1, Fmt, Va );
        va_end( Va );
        if( N < 0 )
                N = 0;
        if( N >= (int) sizeof(Tmp) )
                N = (int) sizeof(Tmp) - 1;
        Tmp[N] = 0;
        UVQ_LogLock();
        fwrite( Tmp, 1, (size_t) N, stderr );
        fflush( stderr );
        if( g_LogMirror )
                fwrite( Tmp, 1, (size_t) N, g_LogMirror );
        UVQ_LogUnlock();
}
static i32  UVQ_Index( FBin& Ar )
{
        if( g_IndexVariant == 2 )
                return Ar.IndexB();
        return Ar.IndexA();
}

/* 2.2: an FName reference under the layout currently on trial - a compact
   name index plus, in the number variant, a 4-byte INT the engine keeps
   in FName::Number (file layout fact decided by the tables). */
static i32  UVQ_TrialName( FBin& Ar )
{
        i32 V = UVQ_Index( Ar );
        if( !Ar.Err && g_NameNum )
                Ar.Skip( 4 );
        return V;
}


/*---------------------------------------------------------------------------------------
        Unreal package model (UnLinker.h).
---------------------------------------------------------------------------------------*/

struct FExportRec
{
        i32 ClassIndex;      /* AR_INDEX - object index of the class      */
        i32 SuperIndex;      /* AR_INDEX                                  */
        i32 PackageIndex;    /* INT (4 bytes) - outer object index        */
        i32 NameIndex;       /* FName -> name table index (AR_INDEX)      */
        u32 ObjectFlags;     /* DWORD                                     */
        i32 SerialSize;      /* AR_INDEX                                  */
        i32 SerialOffset;    /* AR_INDEX (present iff SerialSize != 0)    */
};

struct FImportRec
{
        i32 ClassPackageIdx; /* FName                                     */
        i32 ClassIdx;        /* FName                                     */
        i32 PackageIndex;    /* INT (4 bytes)                             */
        i32 NameIdx;         /* FName                                     */
};

struct FPackage
{
        char        Path[UVQ_MAX_PATH];
        char        BaseName[UVQ_MAX_NAME];   /* file name without extension */
        u8*         Data;
        long        Size;
        int         Ver;
        int         OldVer;                   /* 1 = v<=61 old-style era     */
        int         NameCount, NameOffset;
        int         ExportCount, ExportOffset;
        int         ImportCount, ImportOffset;
        char**      Names;                    /* heap copies when NamesHeap  */
        int         NamesHeap;                /* 2.4: free Names[i] on exit  */
        FExportRec* Exports;
        FImportRec* Imports;
        long        MinSerialOff;             /* first object with data      */
        int         NameFlagBytes;
        int         FNameNum;                 /* 2.2: validated FName layout    */
        int         Placement;                /* 2.2: 1 = objects after tables  */
        int         IndexVariant;             /* 2.2x: winning compact-index
                                                   variant STORED per package
                                                   (2.2 kept it only in a
                                                   global that the next
                                                   package's trial overwrote -
                                                   a store-cached package's
                                                   object data could then be
                                                   parsed under the wrong
                                                   variant). */
        int         NoneIndex;                /* name-table index of "None"  */
        int         Loaded;
        int         Processed;                /* its textures were converted */
        int         Pending;                  /* outstanding texture jobs */
        int         RefCount;                 /* cross-package importers     */
};

/* 2.2: an FName reference with the package's VALIDATED layout (used
   everywhere outside the table trials). */
static i32  UVQ_NameRef( FBin& Ar, const FPackage& Pk )
{
        i32 V = UVQ_Index( Ar );
        if( !Ar.Err && Pk.FNameNum )
                Ar.Skip( 4 );
        return V;
}

/* Find the smallest known table offset strictly greater than From -
   the region a table must exactly fill.  Native UE1 files lay the name,
   import and export tables out back to back with no padding, which is
   what makes this a hard validation rather than an assumption. */
static long UVQ_RegionEnd( const FPackage& Pk, long From )
{
        long Best = Pk.Size;
        if( Pk.NameOffset   > From && Pk.NameOffset   < Best ) Best = Pk.NameOffset;
        if( Pk.ImportOffset > From && Pk.ImportOffset < Best ) Best = Pk.ImportOffset;
        if( Pk.ExportOffset > From && Pk.ExportOffset < Best ) Best = Pk.ExportOffset;
        return Best;
}

/* 2.3: the engine's ONLY name-table rule is NUL termination - a name is
   a byte string of up to 255 bytes (UnName.h / UnLinker.cpp).  2.2x
   additionally required printable 32..126, which is STRICTER than the
   engine and rejected legal packages: one name carrying a high-ASCII
   byte (accented letters occur in real shipped name tables) killed the
   whole package with "name %d insane".  That is the prime suspect for
   the 60 wholesale package rejections of the first full-game run (all
   13 .u packages, Langs.utx, Credits.utx, UGoldCredits.utx, the UPak
   story maps, Dark.unr, Return.umx).  The rule is now the engine's:
   reject control bytes below 32, allow everything else. */
static int UVQ_IsSaneName( const char* S, int MaxLen )
{
        int i;
        for( i=0; i<MaxLen && S[i]; i++ )
        {
                unsigned char C = (unsigned char) S[i];
                if( C < 32 )
                        return 0;
        }
        return S[i] == 0;
}

/*---------------------------------------------------------------------------------------
        Summary + name table.
---------------------------------------------------------------------------------------*/

static int UVQ_ParseSummary( FPackage& Pk )
{
        FBin Ar;
        UVQ_SetStage( "summary" );
        Ar.Bind( Pk.Data, Pk.Size, 0 );
        u32 Tag = Ar.U32();
        if( Tag != UVQ_FILE_TAG )
                return 0;
        Pk.Ver = Ar.I32();                 /* GetFileVersion() = &0xffff */
        if( Ar.Err )
                return 0;
        if( (Pk.Ver & 0xffff) < UVQ_VER_MIN || (Pk.Ver & 0xffff) > UVQ_VER_MAX )
        {
                UVQ_ERRF( "UVQConv: %s: package v%d outside supported range %d..%d\n",
                          Pk.Path, Pk.Ver & 0xffff, UVQ_VER_MIN, UVQ_VER_MAX );
                return 0;
        }
        /* v<=61 = the old-style era (old name table placement, old-style
           property tags, compact mip counts).  Everything downstream
           branches on this. */
        Pk.OldVer = ( (Pk.Ver & 0xffff) <= 61 ) ? 1 : 0;
        UVQ_SetStage( "summary header fields" );
        (void) Ar.U32();                   /* PackageFlags               */
        Pk.NameCount   = Ar.I32();
        Pk.NameOffset  = Ar.I32();
        Pk.ExportCount = Ar.I32();
        Pk.ExportOffset= Ar.I32();
        Pk.ImportCount = Ar.I32();
        Pk.ImportOffset= Ar.I32();
        if( Ar.Err )
                return 0;
        if( (Pk.Ver & 0xffff) >= 68 )
        {
                UVQ_SetStage( "summary guid+generations" );
                /* FGuid (16 bytes) + Generations (UnLinker.h v68 form). */
                Ar.Skip( 16 );
                int G = Ar.I32();
                /* UT Engine.u has 17 generations. Bound by the summary
                   space before the first table, not by release count. */
                long Limit = Pk.Size;
                if( Pk.NameOffset > 0 && Pk.NameOffset < Limit ) Limit = Pk.NameOffset;
                if( Pk.ImportOffset > 0 && Pk.ImportOffset < Limit ) Limit = Pk.ImportOffset;
                if( Pk.ExportOffset > 0 && Pk.ExportOffset < Limit ) Limit = Pk.ExportOffset;
                if( Ar.Err || G < 0 || Limit < (long) Ar.Pos()
                ||  G > ( Limit - (long) Ar.Pos() ) / 8 )
                        return 0;
                Ar.Skip( (long) G * 8 );   /* FGenerationInfo = 2 x INT  */
        }
        else
        {
                UVQ_SetStage( "summary heritage" );
                /* HeritageCount + HeritageOffset (v<68 form).            */
                int HC = Ar.I32();
                int HO = Ar.I32();
                if( Ar.Err || HC < 0 || HC > 4096 )
                        return 0;
                (void) HO;
        }
        if( Ar.Err )
                return 0;
        if( Pk.NameCount < 0 || Pk.ExportCount < 0 || Pk.ImportCount < 0 )
                return 0;
        if( Pk.NameCount > 65536 || Pk.ExportCount > 65536 || Pk.ImportCount > 65536 )
                return 0;
        if( Pk.NameOffset <= 0 || Pk.NameOffset >= Pk.Size )
                return 0;
        if( Pk.ExportOffset < 0 || Pk.ExportOffset >= Pk.Size )
                return 0;
        if( Pk.ImportOffset < 0 || Pk.ImportOffset >= Pk.Size )
                return 0;
        return 1;
}

/* Name table entries.  2.4: the reader is no longer a version guess -
   candidate entry encodings are TRIALED and the FILE decides: a trial is
   accepted only when it walks the name table so that the region lands
   EXACTLY on a hard file boundary (the next table offset, or the first
   object's SerialOffset for v61-layout files) AND the name "None" is
   present.
   Candidate readers (entry = string part, then the flag stride):
     0: NUL-terminated string.
        v61-era layout - PROVEN on shipped Unreal Gold v61 files
        (MenuGr.utx/Mine.utx/Male3Skins.utx: "Drops\0" + 4 flag bytes).
     1: UE1 compact-index length + chars - the length INCLUDES the NUL
        terminator (2.5 fix: the UE1 FString form, PROVEN on the real
        v68 files - UnrealI.u name 0 at offset 112 is 05 4E 6F 6E 65 00
        = len 5, "None\0".  2.4's synthetic v68 test package wrote the
        length EXCLUDING the NUL, so its reader-1 trial passed there
        and failed on every real file with "name 0 unreadable (insane
        or past EOF)").
     2: compact-index length + chars + one trailing NUL (defensive).
     3/4: the same as 1/2 with the FCompactIndex variant-B packing.
   Flag strides {4, 1, 0} are tried under every reader (v61 files carry 4
   flag bytes - file-proven).  Reader order follows the package version
   (0 first for v<=61, 1 first for v>=64) but every other reader is still
   trialed before the file is rejected.  Diagnostic lines dump the raw
   bytes at the failure position so the next log shows the real layout. */

/* Read one name-entry string under a candidate reader.  Returns a
   malloc'd NUL-terminated copy (the caller frees them), or NULL when the
   entry is unreadable or carries a control byte below 32 (the engine's
   own name rule - UnName.h NAME_SIZE=64, no control characters). */
static char* UVQ_ReadNameEntry( FBin& Ar, int Reader, long* LenOut )
{
        long Len = 0;
        const u8* S;
        if( Reader == 0 )
        {
                S = Ar.P;
                while( Ar.P < Ar.End && *Ar.P )
                        Ar.P++;
                if( Ar.Err || Ar.P >= Ar.End )
                        return NULL;
                Len = (long)( Ar.P - S );
                if( Len > 255 )
                        return NULL;
                Ar.P++;                         /* the NUL                    */
        }
        else
        {
                if( Reader == 1 || Reader == 2 )
                        Len = Ar.IndexA();
                else
                        Len = Ar.IndexB();
                if( Ar.Err || Len < 0 || Len > 255 )
                        return NULL;
                S = Ar.P;
                if( Len > 0 && Ar.P + Len > Ar.End )
                        return NULL;
                Ar.P += Len;
                if( Reader == 2 || Reader == 4 )
                {
                        if( Ar.P >= Ar.End )
                                return NULL;
                        Ar.P++;                 /* the trailing NUL           */
                }
        }
        {
                long StrLen = Len;
                long K;
                /* 2.5: under the length-prefixed readers 1/3 the stored
                   length INCLUDES the NUL terminator (UE1 FString form,
                   machine-proven on the real v68 files).  The terminator
                   must be the entry's last byte and the engine name rule
                   applies to the string body only - otherwise reader 1
                   rejects every real v68 name table on the very first
                   name ("None\0": there the NUL is entry data, not a
                   control byte).  Readers 0/2/4 keep their own rules. */
                if( Reader == 1 || Reader == 3 )
                {
                        if( Len < 1 || S[Len - 1] != 0 )
                                return NULL;
                        StrLen = Len - 1;
                }
                for( K = 0; K < StrLen; K++ )
                        if( S[K] < 32 )
                                return NULL;    /* engine name rule           */
                char* Out = (char*) malloc( (size_t) StrLen + 1 );
                if( !Out )
                        return NULL;
                if( StrLen > 0 )
                        memcpy( Out, S, (size_t) StrLen );
                Out[StrLen] = 0;
                *LenOut = StrLen;
                return Out;
        }
}

static void UVQ_DumpNameBytes( const FPackage& Pk, long Start )
{
        long K, N = Pk.Size - Start;
        if( N > 8 )
                N = 8;
        UVQ_ERRF( "UVQConv:     bytes at %ld:", Start );
        for( K = 0; K < N; K++ )
                UVQ_ERRF( " %02X", (int) Pk.Data[Start + K] );
        UVQ_ERRF( "\n" );
}

static int UVQ_ParseNames( FPackage& Pk )
{
        long RegionEnd = UVQ_RegionEnd( Pk, Pk.NameOffset );
        static const int FlagSizes[3] = { 4, 1, 0 };
        int  ReaderOrder[5];
        int  RN = 0;
        /* v62-63 have lazy offsets but still use NUL-terminated names. */
        int  Prefer = (Pk.Ver & 0xffff) < 64 ? 0 : 1;
        int  DetailLeft = 3;            /* hex-dump lines budget per file */
        int  RD, F;
        ReaderOrder[RN++] = Prefer;
        {
                int R;
                for( R = 0; R < 5; R++ )
                        if( R != Prefer )
                                ReaderOrder[RN++] = R;
        }
        for( RD = 0; RD < RN; RD++ )
        {
                int Reader = ReaderOrder[RD];
                for( F = 0; F < 3; F++ )
                {
                        char StageBuf[80];
                        UVQ_Fmt( StageBuf, sizeof(StageBuf), "name table (reader %d, flags %d bytes)", Reader, FlagSizes[F] );
                        UVQ_SetStage( StageBuf );
                        FBin Ar;
                        int  i, OK = 1, bNone = 0;
                        Ar.Bind( Pk.Data, Pk.Size, Pk.NameOffset );
                        char** Tmp = (char**) calloc( (size_t) Pk.NameCount, sizeof(char*) );
                        if( !Tmp )
                                return 0;
                        for( i = 0; i < Pk.NameCount && OK; i++ )
                        {
                                long Len    = 0;
                                long Start  = (long) Ar.Pos();
                                Tmp[i] = UVQ_ReadNameEntry( Ar, Reader, &Len );
                                if( !Tmp[i] || Ar.Err )
                                {
                                        if( DetailLeft > 0 )
                                        {
                                                DetailLeft--;
                                                UVQ_ERRF( "UVQConv:   reader %d stride %d: name %d unreadable at %ld (insane or past EOF)\n",
                                                        Reader, FlagSizes[F], i, Start );
                                                UVQ_DumpNameBytes( Pk, Start );
                                        }
                                        OK = 0;
                                        break;
                                }
                                if( strcmp( Tmp[i], "None" ) == 0 )
                                        bNone = 1;
                                Ar.Skip( FlagSizes[F] );
                                if( Ar.Err )
                                {
                                        OK = 0;
                                        break;
                                }
                        }
                        long End = (long) Ar.Pos();
                        /* The name region must land exactly on a file fact:
                           the next table (v68 adjacency) or the first
                           object with data (v61 layout).  "None" must
                           exist either way. */
                        if( OK && !Ar.Err && bNone
                        &&  ( End == RegionEnd
                           || ( Pk.MinSerialOff > 0 && End == Pk.MinSerialOff ) ) )
                        {
                                Pk.Names         = Tmp;
                                Pk.NamesHeap     = 1;
                                Pk.NameFlagBytes = FlagSizes[F];
                                if( Reader != Prefer || FlagSizes[F] != 4 )
                                        UVQ_ERRF( "UVQConv: %s: name table accepted with reader %d stride %d (unexpected layout - please report the log)\n",
                                                Pk.Path, Reader, FlagSizes[F] );
                                return 1;
                        }
                        UVQ_ERRF( "UVQConv:   reader %d stride %d: end %ld not a table/object boundary"
                                         " (next table %ld, first object %ld, none=%d ok=%d err=%d)\n",
                                 Reader, FlagSizes[F], End, RegionEnd, Pk.MinSerialOff, bNone, OK, Ar.Err );
                        {
                                int K;
                                for( K = 0; K <= i && K < Pk.NameCount; K++ )
                                        free( Tmp[K] );
                        }
                        free( Tmp );
                }
        }
        return 0;
}

/*---------------------------------------------------------------------------------------
        Import / export tables (UnLinker.h operator<< byte layout).
---------------------------------------------------------------------------------------*/

static int UVQ_ParseTablesTrial( FPackage& Pk, int Variant, int PlaceAfter,
                                 long ImportRegionEnd );

static int UVQ_ParseTables( FPackage& Pk )
{
        /* The name and import tables are followed by the next table (in
           native files), so they must fill their region EXACTLY.  The
           export table is followed by object data, so its hard check is:
           every object's SerialOffset must start at/after the export
           table's own end (UE1 layout: header, names, imports, exports,
           objects). */
        long ImportRegionEnd = UVQ_RegionEnd( Pk, Pk.ImportOffset );
        int  Variant;
        int  FNameNumTrial;
        int  PlaceAfter;

        if( Pk.OldVer )
        {
                /* v61-era layout: the one proven layout, index variants
                   only.  FNames are single compact indices; objects sit
                   BEFORE the tables (audited on the shipped files). */
                UVQ_SetStage( "import/export tables (old-style trials)" );
                g_NameNum    = 0;
                Pk.FNameNum  = 0;
                Pk.Placement = 0;
                for( Variant = 1; Variant <= 2; Variant++ )
                {
                        if( UVQ_ParseTablesTrial( Pk, Variant, 0, ImportRegionEnd ) )
                                return 1;
                }
                return 0;
        }

        /* v62+ (the 226/UT era): three independent unknowns - which
           compact-index packing, whether FNames carry a trailing INT
           number, and whether object data sits after the tables (UT-era
           writer) or before them (the Unreal 1 writer).  No guessing:
           every combination is validated against the file's own hard
           layout facts, and the winner is recorded on the package. */
        UVQ_SetStage( "import/export tables (layout search)" );
        for( FNameNumTrial = 0; FNameNumTrial <= 1; FNameNumTrial++ )
        for( PlaceAfter = 1; PlaceAfter >= 0; PlaceAfter-- )
        for( Variant = 1; Variant <= 2; Variant++ )
        {
                g_NameNum = FNameNumTrial;
                if( UVQ_ParseTablesTrial( Pk, Variant, PlaceAfter, ImportRegionEnd ) )
                {
                        Pk.FNameNum  = FNameNumTrial;
                        Pk.Placement = PlaceAfter;
                        return 1;
                }
        }
        g_NameNum = 0;
        return 0;
}

/* One table-layout attempt.  Returns 1 and commits the records when the
   whole layout validates; leaves nothing behind on failure. */
static int UVQ_ParseTablesTrial( FPackage& Pk, int Variant, int PlaceAfter,
                                 long ImportRegionEnd )
{
                FBin Ar;
                int  i, OK = 1;
                long ExportTableEnd = 0;
                g_IndexVariant = Variant;

                FImportRec* Imp = (FImportRec*) calloc( (size_t)(Pk.ImportCount ? Pk.ImportCount : 1), sizeof(FImportRec) );
                FExportRec* Exp = (FExportRec*) calloc( (size_t)(Pk.ExportCount ? Pk.ExportCount : 1), sizeof(FExportRec) );
                if( !Imp || !Exp )
                {
                        free( Imp );
                        free( Exp );
                        return 0;
                }

                /* FObjectImport<<: ClassPackage, ClassName, PackageIndex,
                   ObjectName. */
                Ar.Bind( Pk.Data, Pk.Size, Pk.ImportOffset );
                for( i=0; i<Pk.ImportCount && OK; i++ )
                {
                        Imp[i].ClassPackageIdx = UVQ_Index( Ar );
                        Imp[i].ClassIdx        = UVQ_Index( Ar );
                        Imp[i].PackageIndex    = Ar.I32();
                        Imp[i].NameIdx         = UVQ_TrialName( Ar );
                        if( Ar.Err ) { OK = 0; break; }
                        if( Imp[i].ClassPackageIdx < 0 || Imp[i].ClassPackageIdx >= Pk.NameCount ||
                            Imp[i].ClassIdx        < 0 || Imp[i].ClassIdx        >= Pk.NameCount ||
                            Imp[i].NameIdx         < 0 || Imp[i].NameIdx         >= Pk.NameCount )
                        {
                                if( g_TrialVerbose )
                                        UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): import %d name index out of range\n",
                                                  Variant, PlaceAfter, g_NameNum, i );
                                OK = 0;
                        }
                }
                /* Import region must fill exactly up to the next table
                   (the native layout; skipped if the layout is exotic). */
                if( OK && ImportRegionEnd > Pk.ImportOffset
                &&  (long) Ar.Pos() != ImportRegionEnd )
                {
                        if( g_TrialVerbose )
                                UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): imports end %ld != region end %ld\n",
                                          Variant, PlaceAfter, g_NameNum,
                                          (long) Ar.Pos(), ImportRegionEnd );
                        OK = 0;
                }

                /* FObjectExport<<: ClassIndex, SuperIndex, PackageIndex,
                   ObjectName, ObjectFlags, SerialSize, SerialOffset.     */
                if( OK )
                {
                        Ar.Bind( Pk.Data, Pk.Size, Pk.ExportOffset );
                        for( i=0; i<Pk.ExportCount && OK; i++ )
                        {
                                Exp[i].ClassIndex  = UVQ_Index( Ar );
                                Exp[i].SuperIndex  = UVQ_Index( Ar );
                                Exp[i].PackageIndex= Ar.I32();
                                Exp[i].NameIndex   = UVQ_TrialName( Ar );
                                Exp[i].ObjectFlags = Ar.U32();
                                Exp[i].SerialSize  = UVQ_Index( Ar );
                                if( Exp[i].SerialSize )
                                        Exp[i].SerialOffset = UVQ_Index( Ar );
                                else
                                        Exp[i].SerialOffset = 0;
                                if( Ar.Err ) { OK = 0; break; }
                                if( Exp[i].NameIndex < 0 || Exp[i].NameIndex >= Pk.NameCount )
                                {
                                        if( g_TrialVerbose )
                                                UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): export %d name index %ld out of range\n",
                                                          Variant, PlaceAfter, g_NameNum, i, (long) Exp[i].NameIndex );
                                        OK = 0;
                                }
                                if( Exp[i].SerialSize < 0 )
                                {
                                        if( g_TrialVerbose )
                                                UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): export %d negative serial size\n",
                                                          Variant, PlaceAfter, g_NameNum, i );
                                        OK = 0;
                                }
                                if( Exp[i].SerialSize > 0
                                &&  ( Exp[i].SerialOffset < 0
                                   || Exp[i].SerialOffset > Pk.Size - Exp[i].SerialSize ) )
                                {
                                        if( g_TrialVerbose )
                                                UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): export %d serial %ld+%ld overruns file %ld\n",
                                                          Variant, PlaceAfter, g_NameNum, i,
                                                          (long) Exp[i].SerialOffset, (long) Exp[i].SerialSize, Pk.Size );
                                        OK = 0;
                                }
                        }
                        ExportTableEnd = (long) Ar.Pos();
                        if( OK && !Ar.Err )
                        {
                                /* Object placement is a hard version fact.
                                   v62+ (UT-era layout): objects begin after
                                   the tables.  v61 (the shipped Unreal Gold
                                   226 texture files): names, OBJECT DATA,
                                   imports, exports - object data lives
                                   strictly BELOW the end-of-file tables and
                                   above the name table. */
                                for( i=0; i<Pk.ExportCount && OK; i++ )
                                {
                                        if( Exp[i].SerialSize <= 0 )
                                                continue;
                                        if( PlaceAfter )
                                        {
                                                if( Exp[i].SerialOffset < ExportTableEnd )
                                                {
                                                        if( g_TrialVerbose )
                                                                UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): placement - export %d at %ld is below the export table end %ld\n",
                                                                          Variant, PlaceAfter, g_NameNum, i,
                                                                          (long) Exp[i].SerialOffset, ExportTableEnd );
                                                        OK = 0;
                                                }
                                        }
                                        else
                                        {
                                                long TableFloor = ( Pk.ImportOffset > 0 )
                                                                ? Pk.ImportOffset
                                                                : ( ( Pk.ExportOffset > 0 ) ? Pk.ExportOffset : Pk.Size );
                                                if( Exp[i].SerialOffset < (long) Pk.NameOffset
                                                ||  Exp[i].SerialOffset + (long) Exp[i].SerialSize > TableFloor )
                                                {
                                                        if( g_TrialVerbose )
                                                                UVQ_ERRF( "UVQConv:   trial(v%d place%d namenum%d): placement - export %d data %ld..%ld violates the object-below-tables floor %ld\n",
                                                                          Variant, PlaceAfter, g_NameNum, i,
                                                                          (long) Exp[i].SerialOffset,
                                                                          (long)( Exp[i].SerialOffset + (long) Exp[i].SerialSize ),
                                                                          TableFloor );
                                                        OK = 0;
                                                }
                                        }
                                }
                        }
                }

                if( OK )
                {
                        /* First object with data (the v61 name table ends
                           exactly there - audited on the shipped files). */
                        long MinOff = 0;
                        for( i=0; i<Pk.ExportCount; i++ )
                        {
                                if( Exp[i].SerialSize <= 0 )
                                        continue;
                                if( MinOff == 0 || Exp[i].SerialOffset < MinOff )
                                        MinOff = Exp[i].SerialOffset;
                        }
                        Pk.MinSerialOff = MinOff;
                        Pk.Imports       = Imp;
                        Pk.Exports       = Exp;
                        g_IndexVariant   = Variant;
                        Pk.IndexVariant  = Variant;   /* 2.2x: persist  */
                        return 1;
                }
                free( Imp );
                free( Exp );
        return 0;
}

static int UVQ_LoadPackage( FPackage& Pk, const char* Path, const char* BaseName );


/* 2.3: /DIAG <file> - print one package's complete anatomy: every number
   the parser's gates compare (summary fields, the name-region walk under
   each flag size, every table-trial verdict, the first object offsets).
   2.3's name-table rule accepts a flag size only when the region it
   produces lands EXACTLY on the next table or the first object's data;
   when none of {4,1,0} do, the file's real layout is outside that space
   and the /DIAG dump is the evidence needed to name the missing rule.
   Output goes to stdout - redirect it:  UVQConv /DIAG Engine.u > diag.txt */
static void UVQ_DiagFile( const char* Path )
{
        FPackage Pk;
        char     Base[UVQ_MAX_NAME];
        const char* Slash;
        const char* Dot;
        int      Len;
        int      F;
        static const int FlagSizes[3] = { 4, 1, 0 };

        memset( &Pk, 0, sizeof(Pk) );
        printf( "UVQConv /DIAG: %s\n", Path );
        Slash = strrchr( Path, '/' );
        {
                const char* Bs = strrchr( Path, '\\' );
                if( Bs && ( !Slash || Bs > Slash ) )
                        Slash = Bs;
        }
        if( !Slash )
                Slash = Path - 1;
        Dot = strrchr( Slash + 1, '.' );
        Len = (int)( ( Dot && Dot > Slash + 1 ) ? ( Dot - Slash - 1 ) : (long)strlen( Slash + 1 ) );
        if( Len < 1 || Len >= UVQ_MAX_NAME )
                Len = UVQ_MAX_NAME - 1;
        memcpy( Base, Slash + 1, (size_t) Len );
        Base[Len] = 0;

        UVQ_SetStage( "diag file read" );
        Pk.Data = UVQ_ReadWholeFile( Path, &Pk.Size );
        if( !Pk.Data )
        {
                printf( "  FILE READ FAILED\n" );
                return;
        }
        printf( "  file size   : %ld bytes\n", Pk.Size );

        if( !UVQ_ParseSummary( Pk ) )
        {
                printf( "  SUMMARY parse FAILED at stage: %s\n", g_ParseStage );
                free( Pk.Data );
                return;
        }
        printf( "  summary     : ver=%d licensee=%d oldStyle=%d pkgflags=0x%08X\n",
                Pk.Ver & 0xffff, (int)( (unsigned) Pk.Ver >> 16 ), Pk.OldVer,
                *(u32*)( Pk.Data + 8 ) );
        printf( "                NameCount=%d NameOffset=%d ExportCount=%d ExportOffset=%d ImportCount=%d ImportOffset=%d\n",
                Pk.NameCount, Pk.NameOffset, Pk.ExportCount, Pk.ExportOffset,
                Pk.ImportCount, Pk.ImportOffset );
        printf( "                RegionEnd(name)=%ld = next table after the name table\n",
                UVQ_RegionEnd( Pk, Pk.NameOffset ) );

        /* Raw name-region walk under each candidate flag size.  This is
           independent of the table trials: where does each flag size put
           the end of the name region, and is "None" present? */
        for( F=0; F<3; F++ )
        {
                long  Pos = Pk.NameOffset;
                long  End = Pos;
                int   i, OK = 1, bNone = 0, FailIdx = -1;
                const char* FailWhy = "";
                for( i=0; i<Pk.NameCount && OK; i++ )
                {
                        long Start = Pos;
                        const char* Str;
                        while( Pos < Pk.Size && Pk.Data[Pos] )
                                Pos++;
                        if( Pos >= Pk.Size || Pos - Start > 255 )
                        {
                                OK = 0; FailIdx = i; FailWhy = "no NUL / over 255 bytes"; break;
                        }
                        Str = (const char*)( Pk.Data + Start );
                        if( !UVQ_IsSaneName( Str, 256 ) )
                        {
                                OK = 0; FailIdx = i; FailWhy = "control byte in name"; break;
                        }
                        if( strcmp( Str, "None" ) == 0 )
                                bNone = 1;
                        Pos++;              /* the NUL */
                        Pos += FlagSizes[F];
                }
                End = Pos;
                printf( "  names(+%d)   : end=%ld none=%d ok=%d",
                        FlagSizes[F], End, bNone, OK );
                if( !OK )
                        printf( "  first failure: name %d (%s)", FailIdx, FailWhy );
                printf( "\n" );
                if( OK )
                {
                        long RE = UVQ_RegionEnd( Pk, Pk.NameOffset );
                        printf( "                end==RegionEnd(%ld)? %s   ==MinSerialOff? (filled after tables)\n",
                                RE, ( End == RE ) ? "YES" : "no" );
                }
        }

        /* 2.5: the engine-FString walk - compact length INCLUDING the NUL
           terminator + 4 flag bytes.  This is the layout the real v68
           files use (reader 1 above); the NUL-scan walks are the v61
           form and will always show "control byte in name" on v68
           packages, because there the length byte is entry data. */
        {
                FBin Ar2;
                int  i, OK2 = 1, bNone2 = 0;
                long End2;
                Ar2.Bind( Pk.Data, Pk.Size, Pk.NameOffset );
                for( i = 0; i < Pk.NameCount && OK2; i++ )
                {
                        long Len = Ar2.IndexA();
                        if( Ar2.Err || Len < 1 || Len > 255
                        ||  Ar2.P + Len > Ar2.End || Ar2.P[Len - 1] != 0 )
                        {
                                OK2 = 0;
                                break;
                        }
                        if( Len >= 2 )
                        {
                                long K;
                                for( K = 0; K < Len - 1; K++ )
                                        if( Ar2.P[K] < 32 )
                                        {
                                                OK2 = 0;
                                                break;
                                        }
                                if( !OK2 )
                                        break;
                        }
                        if( Len == 5 && memcmp( Ar2.P, "None", 4 ) == 0 )
                                bNone2 = 1;
                        Ar2.P += Len;
                        Ar2.Skip( 4 );
                }
                End2 = (long) Ar2.Pos();
                printf( "  names(len)  : end=%ld none=%d ok=%d  (engine-FString walk, 4-byte flags)\n",
                        End2, bNone2, OK2 );
        }

        /* The table trials, verbosely. */
        g_TrialVerbose = 1;
        if( UVQ_ParseTables( Pk ) )
        {
                printf( "  TABLES OK   : indexVariant=%d placement=%s FNameNum=%d\n",
                        Pk.IndexVariant,
                        Pk.Placement ? "objects AFTER tables" : "objects BEFORE tables",
                        Pk.FNameNum );
                printf( "                MinSerialOff=%ld = first object with data\n", Pk.MinSerialOff );
                /* Re-test the name-region rule against the now-known fact. */
                for( F=0; F<3; F++ )
                {
                        long Pos = Pk.NameOffset;
                        int  i, OK = 1;
                        for( i=0; i<Pk.NameCount && OK; i++ )
                        {
                                long Start = Pos;
                                while( Pos < Pk.Size && Pk.Data[Pos] )
                                        Pos++;
                                if( Pos >= Pk.Size || Pos - Start > 255 )
                                        { OK = 0; break; }
                                Pos++;              /* the NUL */
                                Pos += FlagSizes[F];
                        }
                        printf( "                name end with %d-byte flags = %ld  %s\n",
                                FlagSizes[F], Pos,
                                ( OK && Pos == Pk.MinSerialOff ) ? "<== EXACTLY the first object (v61 rule)"
                                : ( ( OK && Pos == UVQ_RegionEnd( Pk, Pk.NameOffset ) ) ? "<== EXACTLY the next table"
                                                                                       : "" ) );
                }
        }
        else
                printf( "  TABLES FAILED at stage: %s (see trial lines above)\n", g_ParseStage );
        g_TrialVerbose = 0;

        if( UVQ_ParseNames( Pk ) )
                printf( "  NAMES OK    : flag bytes=%d\n", Pk.NameFlagBytes );
        else
                printf( "  NAMES FAILED at stage: %s - no flag size lands the name region on a file fact; see the walks above\n",
                        g_ParseStage );

        /* First object data records.  Names resolve only when the name
           table parsed (Pk.Names is set by UVQ_ParseNames alone). */
        if( Pk.MinSerialOff > 0 )
        {
                int i, Shown = 0;
                for( i=0; i<Pk.ExportCount && Shown<4; i++ )
                {
                        if( Pk.Exports[i].SerialSize <= 0 )
                                continue;
                        printf( "                export %d: nameIdx=%ld name='%s' size=%ld off=%ld\n",
                                i, (long) Pk.Exports[i].NameIndex,
                                ( Pk.Names && Pk.Exports[i].NameIndex >= 0 && Pk.Exports[i].NameIndex < Pk.NameCount )
                                        ? Pk.Names[ Pk.Exports[i].NameIndex ] : "??",
                                (long) Pk.Exports[i].SerialSize,
                                (long) Pk.Exports[i].SerialOffset );
                        Shown++;
                }
        }

        if( Pk.Data )
        {
                free( Pk.Data );
                Pk.Data = NULL;
        }
        if( Pk.NamesHeap )
                for( int Ni=0; Ni<Pk.NameCount; Ni++ ) free( Pk.Names[Ni] );
        free( Pk.Names );
        free( Pk.Exports );
        free( Pk.Imports );
        printf( "  (the parse gates accept a name region ONLY when it lands exactly on the\n"
                "   next table or on MinSerialOff - a near miss means the file uses a layout\n"
                "   variant outside {flags 4,1,0} x {objects before/after tables}; send this\n"
                "   dump back and the missing rule can be added from the evidence.)\n" );
}

/*---------------------------------------------------------------------------------------
        Package store: loads packages by base name once, keeps them alive
        for cross-package palette resolution.
---------------------------------------------------------------------------------------*/

struct FPackageStore
{
        FPackage** Pk;
        int Num, Capacity;
        FPackageStore() : Pk(NULL), Num(0), Capacity(0) {}
        ~FPackageStore()
        {
                for( int i=0; i<Num; i++ )
                {
                        Destroy( *Pk[i] );
                        free( Pk[i] );
                }
                free( Pk );
        }
        void Destroy( FPackage& P )
        {
                Release( P );
                memset( &P, 0, sizeof(P) );
        }
        void DropIfIdle( FPackage& P )
        {
                if( P.Loaded && !P.Pending && !P.RefCount )
                        Release( P );
        }
        FPackage* Find( const char* BaseName )
        {
                int i;
                for( i=0; i<Num; i++ )
                        if( strcmp( Pk[i]->BaseName, BaseName ) == 0 )
                                return Pk[i];
                return NULL;
        }
        /* Free the heavy data but keep the record: Path, BaseName and
           Processed survive; a later Get() reloads it from disk on
           demand.  Keeps full-game scans small in RAM. */
        void Release( FPackage& P )
        {
                if( P.NamesHeap )
                {
                        int Ni;
                        for( Ni = 0; Ni < P.NameCount; Ni++ )
                                free( P.Names[Ni] );
                        P.NamesHeap = 0;
                }
                free( P.Data );
                free( P.Names );
                free( P.Exports );
                free( P.Imports );
                P.Data    = NULL;
                P.Names   = NULL;
                P.NamesHeap = 0;
                P.Exports = NULL;
                P.Imports = NULL;
                P.Loaded  = 0;
        }
        FPackage* Get( const char* BaseName, const char* SearchDir );
};

static FPackageStore g_Store;

/* Workers reserve their source through Pending. Cross-package palette
   readers pin through RefCount. All changes use the store lock. */
#ifdef _WIN32
static CRITICAL_SECTION g_StoreLock;          /* recursive by definition   */
static void UVQ_StoreLock( void )   { EnterCriticalSection( &g_StoreLock ); }
static void UVQ_StoreUnlock( void ) { LeaveCriticalSection( &g_StoreLock ); }
#else
static pthread_mutex_t g_StoreLock;           /* initialized recursive     */
static void UVQ_StoreLock( void )   { pthread_mutex_lock( &g_StoreLock ); }
static void UVQ_StoreUnlock( void ) { pthread_mutex_unlock( &g_StoreLock ); }
#endif

/* Locate "<BaseName>.<ext>" in SearchDir, then the auto-detected game
   folders (Textures\, System\, root) - Unreal's package namespace is
   flat across the game tree. */
static int UVQ_FindPackageFile( const char* BaseName, const char* SearchDir, char* Out, size_t OutSize )
{
        static const char* Exts[] = { ".utx", ".u", ".unr", ".umx" };
        const char* Dirs[1 + 8];
        int  NumDirs = 0;
        int  D, E;
        if( SearchDir && SearchDir[0] )
                Dirs[ NumDirs++ ] = SearchDir;
        for( D=0; D<g_NumSearchDirs && NumDirs<9; D++ )
                Dirs[ NumDirs++ ] = g_SearchDirs[D];
        for( D=0; D<NumDirs; D++ )
        {
                for( E=0; E<4; E++ )
                {
                        char Path[UVQ_MAX_PATH];
                        UVQ_Fmt( Path, sizeof(Path), "%s%s%s%s", Dirs[D], UVQ_SLASH, BaseName, Exts[E] );
                        if( UVQ_FileExists( Path ) )
                        {
                                UVQ_SafeCopy( Out, OutSize, Path );
                                return 1;
                        }
                }
        }
        return 0;
}

FPackage* FPackageStore::Get( const char* BaseName, const char* SearchDir )
{
        UVQ_SetStage( "locate package file" );
        FPackage* P = Find( BaseName );
        if( P )
        {
                if( P->Loaded )
                        return P;
                /* Released earlier - reload from the recorded path.  The
                   identity strings are copied first: LoadPackage clears
                   the record before refilling it. */
                char Path[UVQ_MAX_PATH];
                char Base[UVQ_MAX_NAME];
                UVQ_SafeCopy( Path, sizeof(Path), P->Path );
                UVQ_SafeCopy( Base, sizeof(Base), P->BaseName );
                int Pending = P->Pending;
                int Processed = P->Processed;
                int OK = UVQ_LoadPackage( *P, Path, Base );
                P->Pending = Pending;
                P->Processed = Processed;
                if( !OK )
                {
                        Release( *P );
                        return NULL;
                }
                return P;
        }
        char Path[UVQ_MAX_PATH];
        if( !UVQ_FindPackageFile( BaseName, SearchDir, Path, sizeof(Path) ) )
                return NULL;
        if( Num == Capacity )
        {
                int Next = Capacity ? Capacity*2 : 512;
                FPackage** More = (FPackage**)realloc( Pk, sizeof(*Pk)*Next );
                if( !More ) return NULL;
                Pk = More;
                Capacity = Next;
        }
        P = (FPackage*) calloc( 1, sizeof(FPackage) );
        if( !P )
                return NULL;
        if( !UVQ_LoadPackage( *P, Path, BaseName ) )
        {
                Destroy( *P );
                free( P );
                return NULL;
        }
        Pk[Num++] = P;
        return P;
}

static int UVQ_LoadPackage( FPackage& Pk, const char* Path, const char* BaseName )
{
        memset( &Pk, 0, sizeof(Pk) );
        UVQ_SafeCopy( Pk.Path, sizeof(Pk.Path), Path );
        UVQ_SafeCopy( Pk.BaseName, sizeof(Pk.BaseName), BaseName );

        UVQ_SetStage( "file read" );
        Pk.Data = UVQ_ReadWholeFile( Path, &Pk.Size );
        if( !Pk.Data )
                return 0;
        if( !UVQ_ParseSummary( Pk ) )
        {
                UVQ_ERRF( "UVQConv:   summary parse failed for %s\n", Path );
                return 0;
        }
        /* Tables before names: the name-table validation needs the first
           object offset (the v61 name region ends exactly there). */
        if( !UVQ_ParseTables( Pk ) )
        {
                UVQ_ERRF( "UVQConv:   import/export table parse failed for %s\n", Path );
                return 0;
        }
        if( !UVQ_ParseNames( Pk ) )
        {
                UVQ_ERRF( "UVQConv:   name table parse failed for %s (v%d, NameCount=%d NameOffset=%ld)\n",
                         Path, Pk.Ver & 0xffff, Pk.NameCount, (long) Pk.NameOffset );
                return 0;
        }

        /* NAME_None lives at name index 0 in native UE1 packages; verify
           and otherwise locate it. */
        Pk.NoneIndex = 0;
        {
                int i;
                for( i=0; i<Pk.NameCount; i++ )
                        if( strcmp( Pk.Names[i], "None" ) == 0 )
                        {
                                Pk.NoneIndex = i;
                                break;
                        }
        }
        Pk.Loaded     = 1;
        return 1;
}

/*---------------------------------------------------------------------------------------
        Object-level parsing.
---------------------------------------------------------------------------------------*/

/* Captured UTexture properties (Engine/Inc/UnTex.h field names). */
struct FTexProps
{
        int Format;             /* ByteProperty "Format"     (default P8)  */
        int PaletteObj;         /* ObjectProperty "Palette"  (0 = none)    */
        u32 PolyFlags;          /* IntProperty "PolyFlags"                 */
        int UClamp, VClamp;     /* IntProperty "UClamp"/"VClamp"           */
        u8  MaxColor[4];        /* StructProperty "MaxColor" R,G,B,A       */
        int bParametric;        /* BoolProperty                            */
        int bRealtime;          /* BoolProperty                            */
        int bMasked;
        int bHasComp;
        int CompFormat;
};

static void UVQ_InitProps( FTexProps& T )
{
        T.Format     = TEXF_P8;              /* UnTex.h default            */
        T.PaletteObj = 0;
        T.PolyFlags  = 0;
        T.UClamp     = 0;
        T.VClamp     = 0;
        T.MaxColor[0]= 255;
        T.MaxColor[1]= 255;
        T.MaxColor[2]= 255;
        T.MaxColor[3]= 255;
        T.bParametric= 0;
        T.bRealtime  = 0;
        T.bMasked    = 0;
        T.bHasComp   = 0;
        T.CompFormat = -1;
}

/* UE1 BoolProperty uses bit 7 for the value. The byte after
   0xd3 is the explicit payload length (zero), not a false value. */
static int UVQ_ReadBool( FBin& Ar, u8 Kind, const char* Name, FTexProps& Out )
{
        if( (Kind & 0x70) == 0x50 && ( Ar.U8() != 0 || Ar.Err ) )
                return 0;
        int V = (Kind & 0x80) != 0;
        if( strcmp( Name, "bParametric" ) == 0 ) Out.bParametric = V;
        if( strcmp( Name, "bRealtime" ) == 0 )   Out.bRealtime = V;
        if( strcmp( Name, "bMasked" ) == 0 )     Out.bMasked = V;
        if( strcmp( Name, "bHasComp" ) == 0 )    Out.bHasComp = V;
        return 1;
}

/* ObjectProperty size code 5 carries a byte count before the compact
   index. Botpack.u uses this for Palette and AnimNext above index 8191. */
static int UVQ_ReadObjectRef( FBin& Ar, u8 Kind, const char* Name, FTexProps& Out )
{
        int Size = Kind == 0x55 ? Ar.U8() : 1 << (Kind >> 4);
        if( Ar.Err || Size < 1 || Size > 5 || Size > Ar.End - Ar.P )
                return 0;
        FBin Ref = Ar;
        Ref.End = Ref.P + Size;
        i32 V = UVQ_Index( Ref );
        if( Ref.Err || Ref.P != Ref.End )
                return 0;
        Ar.P = Ref.P;
        if( strcmp( Name, "Palette" ) == 0 )
                Out.PaletteObj = V;
        return 1;
}

/* Alternate tagged property layout:
   compact Name, compact Type, INT Size, INT ArrayIndex, then type-specific
   tag data.  UnObjBas.cpp is not in the public source, so the two variants
   the file may use for ByteProperty/StructProperty tag data are tried and
   decided by exact end-of-object validation - the file decides.       */
struct FPropTag
{
        int  NameIdx;
        int  TypeIdx;
        i32  Size;
        i32  ArrayIndex;
        i32  BoolVal;
        int  ExtraNameIdx;      /* StructName / EnumName (variant-dependent) */
};

/*---------------------------------------------------------------------------------------
        v61-era (old-style) tagged properties.

        Tag = compact Name + BYTE Type + value, terminator = name "None"
        (at ANY name-table index; MenuGr.utx has it at 3).  UnObjBas.cpp
        is not in the public source, so the type enum was machine-derived
        from every property of all 244 stored textures in the three
        shipped Unreal Gold 226 packages (Male3Skins/MenuGr/Mine):

          0x01  BYTE    1 byte            (UBits, VBits)
          0x05  OBJECT  compact index     (Palette, DetailTexture, SourceTexture)
          0x22  INT     4 bytes           (USize, VSize, UClamp, VClamp,
                                         InternalTime, NumDrops, NumSparks)
          0x2a  STRUCT  compact StructName + native value; "Color" =
                R,G,B,A bytes                     (MipZero, MaxColor)
          0xa2  5 bytes, opaque          (InternalTime tail - exactly one
                per texture in all 244; carries nothing the converter
                needs, so it is skipped)
          0xd3  BOOL    zero length            (bMasked, bParametric, bRealtime,
                                         bRising, bRealtime-changed hints)

        Names the files carry but the converter does not need are skipped
        WITHOUT desyncing; an unseen type byte is a hard failure (the
        texture is skipped and logged, never misparsed).
---------------------------------------------------------------------------------------*/

static int UVQ_ParsePropsOld( FBin& Ar, FPackage& Pk, FTexProps& Out )
{
        for( ;; )
        {
                i32 NameIdx = UVQ_Index( Ar );
                if( Ar.Err )
                        return 0;
                if( NameIdx == Pk.NoneIndex )
                        return 1;
                if( NameIdx < 0 || NameIdx >= Pk.NameCount )
                        return 0;
                const char* Name = Pk.Names[ NameIdx ];
                u8 Type = Ar.U8();
                if( Ar.Err )
                        return 0;

                if( Type == 0x01 )
                {
                        u8 V = Ar.U8();
                        if( Ar.Err ) return 0;
                        if( strcmp( Name, "Format" ) == 0 ) Out.Format = V;
                }
                else if( Type == 0xd3 || Type == 0x53 || Type == 0x23 || Type == 0xa3 )
                {
                        if( !UVQ_ReadBool( Ar, Type, Name, Out ) ) return 0;
                }
                else if( Type == 0x05 || Type == 0x15 || Type == 0x25 || Type == 0x55 )
                {
                        if( !UVQ_ReadObjectRef( Ar, Type, Name, Out ) ) return 0;
                }
                else if( Type == 0x24 )  /* FloatProperty, e.g. MinFrameRate */
                {
                        Ar.Skip( 4 );
                        if( Ar.Err ) return 0;
                }
                else if( Type == 0x22 )                       /* INT         */
                {
                        i32 V = Ar.I32();
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "PolyFlags" ) == 0 ) Out.PolyFlags = (u32) V;
                        if( strcmp( Name, "UClamp"    ) == 0 ) Out.UClamp    = V;
                        if( strcmp( Name, "VClamp"    ) == 0 ) Out.VClamp    = V;
                }
                else if( Type == 0x2a )                       /* STRUCT      */
                {
                        i32 StructIdx = UVQ_Index( Ar );
                        if( Ar.Err || StructIdx < 0 || StructIdx >= Pk.NameCount )
                                return 0;
                        const char* SName = Pk.Names[ StructIdx ];
                        if( strcmp( SName, "Color" ) == 0 )
                        {
                                /* FColor = R, G, B, A bytes (UnTex.h).     */
                                if( strcmp( Name, "MaxColor" ) == 0 )
                                {
                                        Out.MaxColor[0] = Ar.U8();
                                        Out.MaxColor[1] = Ar.U8();
                                        Out.MaxColor[2] = Ar.U8();
                                        Out.MaxColor[3] = Ar.U8();
                                }
                                else
                                        Ar.Skip( 4 );     /* MipZero etc. */
                        }
                        else
                        {
                                /* Unknown native struct: cannot size it.  */
                                UVQ_ERRF( "UVQConv:     v61 prop '%s': unknown struct '%s'\n",
                                         Name, SName );
                                return 0;
                        }
                        if( Ar.Err )
                                return 0;
                }
                else if( Type == 0xa2 )                       /* time tail   */
                {
                        Ar.Skip( 5 );
                        if( Ar.Err )
                                return 0;
                }
                else
                {
                        UVQ_ERRF( "UVQConv:     v61 prop '%s': unknown type 0x%02x\n",
                                 Name, (unsigned) Type );
                        return 0;
                }
        }
}

/* Read one property tag at Ar (positioned at the object data start).
   Returns 1 if a tag was read, 0 at the "None" terminator, -1 on error.
   Mode: bit0 = ByteProperty carries an EnumName FName in the tag,
         bit1 = StructProperty carries a StructName FName in the tag. */
static int UVQ_ReadTag( FBin& Ar, const FPackage& Pk, int Mode, FPropTag& Tag )
{
        Tag.NameIdx = UVQ_NameRef( Ar, Pk );
        if( Ar.Err )
                return -1;
        if( Tag.NameIdx == Pk.NoneIndex )
                return 0;
        if( Tag.NameIdx < 0 || Tag.NameIdx >= Pk.NameCount )
                return -1;
        Tag.TypeIdx = UVQ_NameRef( Ar, Pk );
        Tag.Size    = Ar.I32();
        Tag.ArrayIndex = Ar.I32();
        if( Ar.Err || Tag.TypeIdx < 0 || Tag.TypeIdx >= Pk.NameCount || Tag.Size < 0 )
                return -1;
        const char* Type = Pk.Names[Tag.TypeIdx];
        Tag.BoolVal = 0;
        Tag.ExtraNameIdx = -1;
        if( strcmp( Type, "BoolProperty" ) == 0 )
        {
                if( (Pk.Ver & 0xffff) > 61 )
                {
                        /* UE1 v>61: the bool rides in the tag as an INT. */
                        Tag.BoolVal = Ar.I32();
                }
                /* else: the value is a plain BYTE inside the Size field. */
        }
        else if( strcmp( Type, "StructProperty" ) == 0 && (Mode & 2) )
        {
                Tag.ExtraNameIdx = UVQ_NameRef( Ar, Pk );
                if( Ar.Err || Tag.ExtraNameIdx < 0 || Tag.ExtraNameIdx >= Pk.NameCount )
                        return -1;
        }
        else if( strcmp( Type, "ByteProperty" ) == 0 && (Mode & 1) )
        {
                Tag.ExtraNameIdx = UVQ_NameRef( Ar, Pk );
                if( Ar.Err || Tag.ExtraNameIdx < 0 || Tag.ExtraNameIdx >= Pk.NameCount )
                        return -1;
        }
        return Ar.Err ? -1 : 1;
}

/* Walk the tagged property list of one object, capturing the fields the
   converter needs.  Returns 1 iff the list ended at the terminator and
   every capture was type-sane. */
static int UVQ_ParseProps( FBin& Ar, FPackage& Pk, int Mode, FTexProps& Out )
{
        if( Pk.OldVer )
                return UVQ_ParsePropsOld( Ar, Pk, Out );
        for( ;; )
        {
                FPropTag Tag;
                int R = UVQ_ReadTag( Ar, Pk, Mode, Tag );
                if( R == 0 )
                        return 1;
                if( R < 0 )
                        return 0;
                const char* Name = Pk.Names[Tag.NameIdx];
                const char* Type = Pk.Names[Tag.TypeIdx];

                if( strcmp( Type, "BoolProperty" ) == 0 )
                {
                        int V = ((Pk.Ver & 0xffff) > 61) ? (Tag.BoolVal != 0) : -1;
                        if( V < 0 )
                        {
                                /* v<=61: BYTE value inside the data. */
                                if( Tag.Size < 1 )
                                        return 0;
                                V = Ar.U8();
                                if( Tag.Size > 1 )
                                        Ar.Skip( Tag.Size - 1 );
                        }
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "bParametric" ) == 0 )  Out.bParametric = V;
                        if( strcmp( Name, "bRealtime" ) == 0 )    Out.bRealtime   = V;
                }
                else if( strcmp( Type, "ByteProperty" ) == 0 )
                {
                        if( Tag.Size < 1 )
                                return 0;
                        u8 V = Ar.U8();
                        if( Tag.Size > 1 )
                                Ar.Skip( Tag.Size - 1 );
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "Format" ) == 0 )
                                Out.Format = V;
                }
                else if( strcmp( Type, "IntProperty" ) == 0 )
                {
                        if( Tag.Size < 4 )
                                return 0;
                        i32 V = Ar.I32();
                        if( Tag.Size > 4 )
                                Ar.Skip( Tag.Size - 4 );
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "PolyFlags" ) == 0 )  Out.PolyFlags = (u32) V;
                        if( strcmp( Name, "UClamp" ) == 0 )     Out.UClamp = V;
                        if( strcmp( Name, "VClamp" ) == 0 )     Out.VClamp = V;
                }
                else if( strcmp( Type, "ObjectProperty" ) == 0 )
                {
                        if( Tag.Size < 4 )
                                return 0;
                        i32 V = Ar.I32();
                        if( Tag.Size > 4 )
                                Ar.Skip( Tag.Size - 4 );
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "Palette" ) == 0 )
                                Out.PaletteObj = V;
                }
                else if( strcmp( Type, "StructProperty" ) == 0 )
                {
                        if( Tag.Size < 4 )
                                return 0;
                        if( strcmp( Name, "MaxColor" ) == 0 )
                        {
                                /* FColor serializer: R, G, B, A (UnTex.h). */
                                Out.MaxColor[0] = Ar.U8();
                                Out.MaxColor[1] = Ar.U8();
                                Out.MaxColor[2] = Ar.U8();
                                Out.MaxColor[3] = Ar.U8();
                                if( Tag.Size > 4 )
                                        Ar.Skip( Tag.Size - 4 );
                        }
                        else
                                Ar.Skip( Tag.Size );
                        if( Ar.Err )
                                return 0;
                }
                else
                {
                        Ar.Skip( Tag.Size );
                        if( Ar.Err )
                                return 0;
                }
        }
}

/* One FMipmap (UnTex.h operator<<): DataArray (TLazyArray<BYTE> = the
   [INT EndPos][INT Num][bytes] form, UnTemplate.h v>61) then USize,
   VSize, UBits, VBits. */
struct FTexMip
{
        const u8* Data;
        i32       Num;
        i32       USize, VSize;
        int       UBits, VBits;
};

/*---------------------------------------------------------------------------------------
        2.5 - the REAL Unreal Gold 226 v68 object layer, machine-proven on
        UnrealI.u (3178 exports: 117 Texture + 108 Palette) and UMenu.u
        (2991 exports: 143 Texture + 93 Palette).  Facts, all validated by
        exact byte consumption:

          - property tags are the OLD-STYLE form: [AR name][BYTE kind];
            the terminator is the NAME "None" at ANY index (226 name
            tables carry ~80 "None" duplicates - UnrealI terminators
            land at e.g. 2276, so the index must never be trusted);
          - kinds seen in the wild: 0x01 BYTE(1), 0x15 OBJECT(compact
            index), 0x22 INT(4), 0x2a STRUCT(compact struct name +
            "Color" = R,G,B,A), 0xa2 [BYTE index][INT value] (skipped),
            0x23/0xd3 BOOL; an unseen kind is a HARD failure with its
            name and byte in the log (never a silent guess);
          - mips: [i32 EndPos][AR Num][texels][i32 USize][i32 VSize]
            [u8 UBits][u8 VBits], EndPos = the ABSOLUTE file position
            just past the texels; the count byte before the chain is
            never trusted - the EndPos chain plus the exact object end
            decide, and the chain is tried BOTH without and with a
            1-byte count (the two shapes the real files use);
          - palettes: props end at "None", then TArray<FColor> - the
            count is COMPACT or INT, exact object end decides.
---------------------------------------------------------------------------------------*/

static u32 UVQ_U32At( const FPackage& Pk, long Off )
{
        if( Off < 0 || Off + 4 > Pk.Size )
                return 0;
        return (u32) Pk.Data[Off]
             | ( (u32) Pk.Data[Off + 1] <<  8 )
             | ( (u32) Pk.Data[Off + 2] << 16 )
             | ( (u32) Pk.Data[Off + 3] << 24 );
}

/* One 226 property tag.  Returns 1 when a tag (or the terminator) was
   consumed, 0 on error; *Term = 1 when the "None" terminator was hit. */
static int UVQ_ParseTag226( FBin& Ar, FPackage& Pk, FTexProps& Out, int* Term )
{
        i32 NameIdx;
        u8  Kind;
        i32 V;
        i32 StructIdx;
        const char* Name;
        const char* SName;

        NameIdx = UVQ_Index( Ar );
        if( Ar.Err )
                return 0;
        if( NameIdx >= 0 && NameIdx < Pk.NameCount
        &&  strcmp( Pk.Names[ NameIdx ], "None" ) == 0 )
        {
                /* The terminator is the NAME "None" - at ANY name-table
                   index (226 packages carry many duplicates; UnrealI.u
                   terminators land at 2276, not 0). */
                *Term = 1;
                return 1;
        }
        if( NameIdx < 0 || NameIdx >= Pk.NameCount )
                return 0;
        Name = Pk.Names[ NameIdx ];
        Kind = Ar.U8();
        if( Ar.Err )
                return 0;
        switch( Kind )
        {
                case 0x01:                    /* BYTE */
                        V = Ar.U8();
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "Format" ) == 0 )
                                Out.Format = V;
                        else if( strcmp( Name, "CompFormat" ) == 0 )
                                Out.CompFormat = V;
                        break;
                case 0x05:
                case 0x15:
                case 0x25:
                case 0x55:
                        return UVQ_ReadObjectRef( Ar, Kind, Name, Out );
                case 0x24:                    /* FloatProperty */
                        Ar.Skip( 4 );
                        return !Ar.Err;
                case 0x22:                    /* INT */
                        V = Ar.I32();
                        if( Ar.Err )
                                return 0;
                        if( strcmp( Name, "PolyFlags" ) == 0 )
                                Out.PolyFlags = (u32) V;
                        if( strcmp( Name, "UClamp" ) == 0 )
                                Out.UClamp = V;
                        if( strcmp( Name, "VClamp" ) == 0 )
                                Out.VClamp = V;
                        break;
                case 0x2a:                    /* STRUCT */
                        StructIdx = UVQ_Index( Ar );
                        if( Ar.Err || StructIdx < 0 || StructIdx >= Pk.NameCount )
                                return 0;
                        SName = Pk.Names[ StructIdx ];
                        if( strcmp( SName, "Color" ) == 0 )
                        {
                                if( strcmp( Name, "MaxColor" ) == 0 )
                                {
                                        Out.MaxColor[0] = Ar.U8();
                                        Out.MaxColor[1] = Ar.U8();
                                        Out.MaxColor[2] = Ar.U8();
                                        Out.MaxColor[3] = Ar.U8();
                                }
                                else
                                        Ar.Skip( 4 );   /* MipZero etc. */
                        }
                        else
                        {
                                UVQ_ERRF( "UVQConv:     226 prop '%s': unknown struct '%s'\n",
                                          Name, SName );
                                return 0;
                        }
                        if( Ar.Err )
                                return 0;
                        break;
                case 0xa2:                    /* INT with explicit index */
                        V = Ar.U8();          /* the index byte          */
                        V = Ar.I32();         /* the value               */
                        if( Ar.Err )
                                return 0;
                        break;
                case 0x23:
                case 0xa3:
                case 0x53:
                case 0xd3:
                        return UVQ_ReadBool( Ar, Kind, Name, Out );
                default:
                        UVQ_ERRF( "UVQConv:     226 prop '%s': unknown kind 0x%02x\n",
                                  Name, (unsigned) Kind );
                        return 0;
        }
        return 1;
}

/* Full property list: stops at the "None" terminator (by NAME). */
static int UVQ_ParseProps226( FBin& Ar, FPackage& Pk, FTexProps& Out )
{
        int Term = 0;
        while( !Term )
        {
                if( !UVQ_ParseTag226( Ar, Pk, Out, &Term ) )
                        return 0;
        }
        return 1;
}

/* One TLazyArray-backed mip record: [i32 EndPos][AR Num][texels], the
   tail fields sitting at the absolute EndPos.  Returns 1 and advances
   *Pos past the record when the record validates against its own
   EndPos fact. */
static int UVQ_ParseMipRec226( FPackage& Pk, long* Pos, int BytesPerTexel,
                               long ObjEnd, FTexMip* Mips, int NumMips )
{
        long P     = *Pos;
        long EndPos;
        int  a;
        u8   Seg[4];
        for( a = 1; a <= 4; a++ )
        {
                int  Shift = 6;
                int  Val   = 0;
                int  i;
                int  bOK   = 1;
                if( P > ObjEnd - 4 - a )
                        continue;
                EndPos = (i32) UVQ_U32At( Pk, P );
                if( EndPos <= P + 4 || EndPos > Pk.Size - 10 || EndPos > ObjEnd - 10 )
                        continue;
                for( i = 0; i < a; i++ )
                        Seg[i] = Pk.Data[ P + 4 + i ];
                if( a == 1 )
                {
                        if( Seg[0] & 0xC0 )
                                continue;
                        Val = Seg[0] & 0x3F;
                }
                else
                {
                        if( !( Seg[0] & 0x40 ) || ( Seg[0] & 0x80 ) )
                                continue;
                        Val = Seg[0] & 0x3F;
                        for( i = 1; i < a && bOK; i++ )
                        {
                                if( i < a - 1 && !( Seg[i] & 0x80 ) )
                                        bOK = 0;
                                if( i == a - 1 && ( Seg[i] & 0x80 ) )
                                        bOK = 0;
                                Val |= ( Seg[i] & 0x7F ) << Shift;
                                Shift += 7;
                        }
                        if( !bOK )
                                continue;
                }
                if( EndPos - ( P + 4 + a ) != Val )
                        continue;
                {
                        i32 USize = (i32) UVQ_U32At( Pk, EndPos );
                        i32 VSize = (i32) UVQ_U32At( Pk, EndPos + 4 );
                        u8  UBits = Pk.Data[ EndPos + 8 ];
                        u8  VBits = Pk.Data[ EndPos + 9 ];
                        if( USize < 1 || VSize < 1 || USize > 4096 || VSize > 4096 )
                                continue;
                        if( UBits > 12 || VBits > 12 || USize != ( 1 << UBits ) || VSize != ( 1 << VBits ) )
                                continue;
                        /* Zero denotes the optional DXT1 companion only.
                           Even a 1x1 level occupies one 8-byte block. */
                        int Expected = BytesPerTexel ? USize * VSize * BytesPerTexel
                                     : ((USize + 3) / 4) * ((VSize + 3) / 4) * 8;
                        if( Val != Expected )
                                continue;
                        Mips[ NumMips ].Data  = Pk.Data + P + 4 + a;
                        Mips[ NumMips ].Num   = Val;
                        Mips[ NumMips ].USize = USize;
                        Mips[ NumMips ].VSize = VSize;
                        Mips[ NumMips ].UBits = UBits;
                        Mips[ NumMips ].VBits = VBits;
                        *Pos = EndPos + 10;
                        return 1;
                }
        }
        return 0;
}

/* UT432 UTexture::Mips followed by CompMips. Only the native chain
   feeds VQ. Require counted, matching DXT1 records through exact EOF
   of this export, as in FractalFX.utx. Never decode the DXT1 pixels. */
static int UVQ_ParsePairedMips( FPackage& Pk, long Pos, long ObjEnd,
                                int BytesPerTexel, FTexMip* Mips, int& NumMips )
{
        if( Pos >= ObjEnd ) return 0;
        int Count = Pk.Data[Pos++];
        if( Count < 1 || Count > 12 ) return 0;
        int I;
        for( I = 0; I < Count; I++ )
                if( !UVQ_ParseMipRec226( Pk, &Pos, BytesPerTexel, ObjEnd, Mips, I ) )
                        return 0;
        if( Pos >= ObjEnd || Pk.Data[Pos++] != Count ) return 0;
        for( I = 0; I < Count; I++ )
        {
                FTexMip Comp;
                if( !UVQ_ParseMipRec226( Pk, &Pos, 0, ObjEnd, &Comp, 0 )
                ||  Comp.USize != Mips[I].USize || Comp.VSize != Mips[I].VSize )
                        return 0;
        }
        if( Pos != ObjEnd ) return 0;
        NumMips = Count;
        return 1;
}

/* The v68 mip chain from an explicit start position: tried both without
   a count byte and with a 1-byte count candidate (the two shapes the
   real 226 files use).  The chain must end EXACTLY at ObjEnd. */
static int UVQ_ParseMips226At( FPackage& Pk, const FTexProps& Props, long StartPos,
                               long ObjEnd, FTexMip* Mips, int& NumMips, int& Why )
{
        int  BytesPerTexel;
        long Base[2];
        int  B;
        switch( Props.Format )
        {
                case TEXF_P8:    BytesPerTexel = 1; break;
                case TEXF_RGB16: BytesPerTexel = 2; break;
                case TEXF_RGBA7:
                case TEXF_RGBA8: BytesPerTexel = 4; break;
                default:
                        Why = 1;   /* DXT1/RGB8 - named once by the caller */
                        return 0;
        }
        if( Props.bHasComp )
                return Props.CompFormat == TEXF_DXT1
                    && UVQ_ParsePairedMips( Pk, StartPos, ObjEnd, BytesPerTexel, Mips, NumMips );
        Base[0] = StartPos;
        Base[1] = StartPos + 1;                   /* 1-byte count candidate  */
        for( B = 0; B < 2; B++ )
        {
                long Pos = Base[B];
                int  N   = 0;
                if( Pos > ObjEnd )
                        continue;
                if( B == 1 )
                {
                        u8 C = Pk.Data[ Base[0] ];
                        if( C > 13 )              /* not a plausible count   */
                                continue;
                }
                while( Pos < ObjEnd && N < 12 )
                {
                        if( !UVQ_ParseMipRec226( Pk, &Pos, BytesPerTexel, ObjEnd, Mips, N ) )
                                break;
                        N++;
                }
                if( N > 0 && Pos == ObjEnd )
                {
                        /* Mips are written largest-first; make sure
                           Mips[0] really is the base level. */
                        if( N > 1 && Mips[0].USize < Mips[N-1].USize )
                        {
                                int i;
                                for( i = 0; i < N / 2; i++ )
                                {
                                        FTexMip T = Mips[i];
                                        Mips[i] = Mips[N-1-i];
                                        Mips[N-1-i] = T;
                                }
                        }
                        NumMips = N;
                        return 1;
                }
        }
        return 0;
}

/* The whole v68 UTexture body: property tags and the mip chain interleave
   in the search, because the real 226 files come in BOTH shapes - UMenu.u
   textures end their properties with the "None" terminator, UnrealI.u
   textures run straight into the mip chain with no terminator.  After
   every tag (and at the object start) the EndPos-chain test is tried;
   the exact object end decides.  Nothing is consumed on a failed guess. */
static int UVQ_ParseTexture226( FPackage& Pk, long ObjStart, long ObjEnd,
                                FTexProps& Props, FTexMip* Mips, int& NumMips,
                                int& Why )
{
        FBin Ar;
        int  Term = 0;
        Ar.Bind( Pk.Data, ObjEnd, ObjStart );
        UVQ_InitProps( Props );
        Why = 0;
        for( ;; )
        {
                if( UVQ_ParseMips226At( Pk, Props, (long) Ar.Pos(), ObjEnd, Mips, NumMips, Why ) )
                        return 1;
                if( Why == 1 )
                {
                        UVQ_ERRF( "UVQConv:     mip block: unsupported native texture format %d\n",
                                  (int) Props.Format );
                        return 0;
                }
                if( (long) Ar.Pos() >= ObjEnd )
                        return 0;
                if( !UVQ_ParseTag226( Ar, Pk, Props, &Term ) )
                        return 0;
                if( Term )
                {
                        /* Empty native TArray, no companion or trailing bytes. */
                        if( !Props.bHasComp && (long) Ar.Pos() == ObjEnd - 1 && *Ar.P == 0 )
                        {
                                NumMips = 0;
                                return 1;
                        }
                        if( UVQ_ParseMips226At( Pk, Props, (long) Ar.Pos(), ObjEnd, Mips, NumMips, Why ) )
                                return 1;
                        return 0;
                }
        }
}

static int UVQ_ParseMips( FBin& Ar, FPackage& Pk, const FTexProps& Props,
                          long ObjEnd, FTexMip* Mips, int& NumMips, int& Why )
{
        /* UBitmap::Mips = TArray<FMipmap>: the count is COMPACT in v61-era
           files and a plain INT in v62+. */
        i32 Count;
        if( Pk.OldVer )
        {
                Count = UVQ_Index( Ar );
                if( Ar.Err || Count < 0 || Count > 12 )
                        return 0;
        }
        else
        {
                Count = Ar.I32();
                if( Ar.Err || Count < 0 || Count > 12 )
                        return 0;
        }
        NumMips = 0;
        int BytesPerTexel;
        switch( Props.Format )
        {
                case TEXF_P8:    BytesPerTexel = 1; break;
                case TEXF_RGB16: BytesPerTexel = 2; break;
                case TEXF_RGBA7:
                case TEXF_RGBA8: BytesPerTexel = 4; break;
                default:
                        /* 2.3: TEXF_DXT1 (0x03) and TEXF_RGB8 (0x04) are
                           real UE1 texture formats (UnTex.h ETextureFormat)
                           but they are not convertible to VQ here.  Name
                           the situation instead of hiding it behind the
                           generic "object parse failed" - the driver's
                           RGB1555 path keeps serving the live engine bits
                           for these textures. */
                        UVQ_ERRF( "UVQConv:     mip block: unsupported native texture format %d\n",
                                  (int) Props.Format );
                        Why = 1;
                        return 0;
        }
        int i;
        for( i=0; i<Count; i++ )
        {
                i32 EndPos = 0;
                i32 Num;
                if( Pk.OldVer )
                {
                        /* TLazyArray<< v<=61 (UnTemplate.h): AR_INDEX
                           element count, then the bytes.  No EndPos. */
                        Num = UVQ_Index( Ar );
                }
                else
                {
                        /* TLazyArray<< v>61: [INT EndPos][INT Num][bytes]. */
                        EndPos = Ar.I32();
                        Num    = Ar.I32();
                }
                if( Ar.Err || Num < 0 || Num > 4 * 1024 * 1024 )
                        { UVQ_ERRF( "UVQConv:     mip %d: bad Num %ld\n", i, (long) Num ); return 0; }
                if( Ar.P + Num > Ar.End )
                        { UVQ_ERRF( "UVQConv:     mip %d: Num overrun\n", i ); return 0; }
                Mips[NumMips].Data  = Ar.P;
                Mips[NumMips].Num   = Num;
                Ar.Skip( Num );
                if( Pk.OldVer )
                {
                        /* v61: the texel bytes end where the mip tail
                           fields begin - the tail validates them (below). */
                }
                else
                {
                        /* TLazyArray self-check: EndPos = absolute file
                           position just past the texel data (UnTemplate.h
                           writer: EndPos = Ar.Tell() after the data, then
                           rewritten into the placeholder field).  Validated
                           HERE, before the mip tail fields. */
                        if( EndPos != (i32) Ar.Pos() )
                                { UVQ_ERRF( "UVQConv:     mip %d: EndPos %ld != pos %ld\n", i, (long) EndPos, (long) Ar.Pos() ); return 0; }
                }
                Mips[NumMips].USize = Ar.I32();
                Mips[NumMips].VSize = Ar.I32();
                Mips[NumMips].UBits = Ar.U8();
                Mips[NumMips].VBits = Ar.U8();
                if( Ar.Err )
                        { UVQ_ERRF( "UVQConv:     mip %d: tail read failed\n", i ); return 0; }
                if( Mips[NumMips].USize < 1 || Mips[NumMips].VSize < 1
                ||  Mips[NumMips].USize > 4096 || Mips[NumMips].VSize > 4096 )
                        { UVQ_ERRF( "UVQConv:     mip %d: insane dims\n", i ); return 0; }
                if( Mips[NumMips].UBits > 12 || Mips[NumMips].VBits > 12
                ||  Mips[NumMips].USize != (1 << Mips[NumMips].UBits)
                ||  Mips[NumMips].VSize != (1 << Mips[NumMips].VBits) )
                        { UVQ_ERRF( "UVQConv:     mip %d: bits mismatch\n", i ); return 0; }
                if( Num != Mips[NumMips].USize * Mips[NumMips].VSize * BytesPerTexel )
                        { UVQ_ERRF( "UVQConv:     mip %d: size mismatch (Num %ld, want %ld)\n", i, (long) Num, (long)( Mips[NumMips].USize * Mips[NumMips].VSize * BytesPerTexel ) ); return 0; }
                NumMips++;
        }
        /* UTexture::Serialize = properties + Mips; the object must be
           consumed EXACTLY (SerialSize from the export table). */
        if( (long) Ar.Pos() != ObjEnd )
                UVQ_ERRF( "UVQConv:     mips done at %ld, obj end %ld\n", (long) Ar.Pos(), ObjEnd );
        return (long) Ar.Pos() == ObjEnd;
}

/* Parse a UTexture export.  Returns 1 on success.  v61-era files use one
   fixed old-style layout (proven on all 244 shipped textures).  v68-era
   files (Unreal Gold 226) take the 226 tag + EndPos-chain path first
   (2.5, proven on UnrealI.u/UMenu.u); the new-style property-tag
   variants remain as the fallback - the file decides. */
static int UVQ_ParseTexture( FPackage& Pk, int ExportIndex,
                             FTexProps& Props, FTexMip* Mips, int& NumMips, int& Why )
{
        const FExportRec& E = Pk.Exports[ExportIndex];
        long ObjStart = E.SerialOffset;
        long ObjEnd   = E.SerialOffset + E.SerialSize;
        if( Pk.OldVer )
        {
                FBin Ar;
                Ar.Bind( Pk.Data, ObjEnd, ObjStart );
                UVQ_InitProps( Props );
                if( UVQ_ParseProps( Ar, Pk, 0, Props ) && !Ar.Err )
                {
                        if( UVQ_ParseMips( Ar, Pk, Props, ObjEnd, Mips, NumMips, Why ) && !Ar.Err )
                        {
                                return 1;
                        }
                }
                return 0;
        }
        /* 2.5: the REAL Unreal Gold 226 v68 layout, machine-proven on
           UnrealI.u and UMenu.u: old-style [AR name][BYTE kind] property
           tags (OBJECT kind = 0x15 here; terminator = the NAME "None" at
           ANY index) followed by the EndPos-chain mips.  Tried FIRST;
           the new-style tag trials below remain as the fallback for
           UT-era writers. */
        if( UVQ_ParseTexture226( Pk, ObjStart, ObjEnd, Props, Mips, NumMips, Why ) )
        {
                return 1;
        }
        if( Why == 1 || Props.bHasComp )
                return 0;       /* Never reinterpret a rejected companion as native data. */
        /* Property-tag variants, most likely first: enum+struct names
           (UE1 226 native), enum only, struct only, neither.  The file
           decides - a mode is accepted only when the whole object is
           consumed EXACTLY and the mips validate. */
        static const int ModeOrder[4] = { 3, 1, 2, 0 };
        int  M;
        for( M=0; M<4; M++ )
        {
                int Mode = ModeOrder[M];
                FBin Ar;
                Ar.Bind( Pk.Data, ObjEnd, ObjStart );
                UVQ_InitProps( Props );
                if( !UVQ_ParseProps( Ar, Pk, Mode, Props ) || Ar.Err )
                        continue;
                if( !UVQ_ParseMips( Ar, Pk, Props, ObjEnd, Mips, NumMips, Why ) || Ar.Err )
                        continue;
                return 1;
        }
        return 0;
}

/* Parse a UPalette export (UnTex.h: Super::Serialize then TArray<FColor>
   Colors; FColor = R,G,B,A bytes). */
static int UVQ_ParsePalette( FPackage& Pk, int ExportIndex, u8 Colors[256][4], int& NumColors )
{
        const FExportRec& E = Pk.Exports[ExportIndex];
        long ObjStart = E.SerialOffset;
        long ObjEnd   = E.SerialOffset + E.SerialSize;
        if( !Pk.OldVer )
        {
                /* 2.5: v68 palettes - 226 property tags (UPalette carries
                   none, so this is the "None" terminator read by NAME),
                   then the FColor array.  The count is COMPACT in v61-era
                   files; for v68 BOTH encodings are tried and the exact
                   object end decides (machine-proven on UnrealI.u's 108
                   and UMenu.u's 93 palette exports). */
                int C;
                for( C = 0; C < 2; C++ )
                {
                        FBin Ar;
                        FTexProps Dummy;
                        i32 N;
                        int i;
                        Ar.Bind( Pk.Data, ObjEnd, ObjStart );
                        UVQ_InitProps( Dummy );
                        if( !UVQ_ParseProps226( Ar, Pk, Dummy ) || Ar.Err )
                                return 0;
                        if( C == 0 )
                                N = UVQ_Index( Ar );
                        else
                                N = Ar.I32();
                        if( Ar.Err || N < 0 || N > 256 )
                                continue;
                        for( i = 0; i < N; i++ )
                        {
                                Colors[i][0] = Ar.U8();   /* R */
                                Colors[i][1] = Ar.U8();   /* G */
                                Colors[i][2] = Ar.U8();   /* B */
                                Colors[i][3] = Ar.U8();   /* A */
                        }
                        if( Ar.Err )
                                continue;
                        if( (long) Ar.Pos() != ObjEnd )
                                continue;
                        NumColors = N;
                        return 1;
                }
                return 0;
        }
        int  Mode;
        for( Mode = 1; Mode <= 3; Mode++ )
        {
                FBin Ar;
                Ar.Bind( Pk.Data, ObjEnd, ObjStart );
                FTexProps Dummy;
                UVQ_InitProps( Dummy );
                if( !UVQ_ParseProps( Ar, Pk, Mode, Dummy ) || Ar.Err )
                        continue;
                /* UPalette::Colors = TArray<FColor>: COMPACT count in
                   v61-era files (audited: palettes are 1-byte "None" tag
                   + 2-byte compact 256 + 1024 color bytes = 1027), plain
                   INT count in v62+. */
                i32 N;
                if( Pk.OldVer )
                {
                        N = UVQ_Index( Ar );
                }
                else
                {
                        N = Ar.I32();
                }
                if( Ar.Err || N < 0 || N > 256 )
                        continue;
                int i;
                for( i=0; i<N; i++ )
                {
                        Colors[i][0] = Ar.U8();   /* R */
                        Colors[i][1] = Ar.U8();   /* G */
                        Colors[i][2] = Ar.U8();   /* B */
                        Colors[i][3] = Ar.U8();   /* A */
                }
                if( Ar.Err )
                        continue;
                if( (long) Ar.Pos() != ObjEnd )
                        continue;
                NumColors = N;
                return 1;
        }
        return 0;
}

/*---------------------------------------------------------------------------------------
        Object identity helpers (the same "Package.Texture" key the driver
        derives from the UObject name + outer chain at runtime).
---------------------------------------------------------------------------------------*/

/* Class name of an export, resolving one import/export hop.
   An import entry is (ClassPackage, ClassName, Outer, ObjectName) and the
   object it REPRESENTS is named by ObjectName: the texture exports point
   at imports like (Core, Class, -1, Texture), so the export's class is
   the import's ObjectName "Texture" - not ClassName "Class" (that is the
   meta-class of the class object itself). */
static const char* UVQ_ClassOfExport( const FPackage& Pk, int ExportIndex )
{
        i32 CI = Pk.Exports[ExportIndex].ClassIndex;
        if( CI < 0 )
        {
                int Idx = -CI - 1;
                if( Idx >= Pk.ImportCount )
                        return NULL;
                return Pk.Names[ Pk.Imports[Idx].NameIdx ];
        }
        if( CI > 0 )
        {
                int Idx = CI - 1;
                if( Idx >= Pk.ExportCount )
                        return NULL;
                return Pk.Names[ Pk.Exports[Idx].NameIndex ];
        }
        return NULL;
}

/* Full outer path "Package[.Group...].Name" of an export. */
static int UVQ_ObjectPath( const FPackage& Pk, int ExportIndex, char* Out, size_t OutSize )
{
        char Chain[8][UVQ_MAX_NAME];
        int  Depth = 0;
        int  Idx   = ExportIndex;
        while( Idx >= 0 && Depth < 8 )
        {
                const FExportRec& E = Pk.Exports[Idx];
                UVQ_SafeCopy( Chain[Depth], UVQ_MAX_NAME, Pk.Names[ E.NameIndex ] );
                Depth++;
                i32 PI = E.PackageIndex;
                if( PI == 0 )
                {
                        Idx = -1;           /* outer = the package root    */
                        break;
                }
                if( PI < 0 )
                {
                        /* Imported outer: walk the import chain to its
                           root package import (best effort).             */
                        int Imp = -PI - 1;
                        while( Imp >= 0 && Depth < 8 )
                        {
                                if( Imp >= Pk.ImportCount ) return 0;
                                const FImportRec& I = Pk.Imports[Imp];
                                UVQ_SafeCopy( Chain[Depth], UVQ_MAX_NAME, Pk.Names[ I.NameIdx ] );
                                Depth++;
                                if( I.PackageIndex == 0 )
                                        break;
                                if( I.PackageIndex < 0 )
                                        Imp = -I.PackageIndex - 1;
                                else
                                        break;
                        }
                        break;
                }
                Idx = PI - 1;
                if( Idx >= Pk.ExportCount )
                        return 0;
        }
        if( Depth <= 0 || Idx >= 0 )
                return 0;

        /* Chain layout after the walk: Chain[0] = the object itself,
           Chain[1..Depth-1] = its outers, lowest first.  The key is
           "Package.OuterGroup...Object" - the same order the driver's
           GetOuter() walk (root first) produces at runtime.           */
        char Path[UVQ_MAX_PATH];
        UVQ_SafeCopy( Path, sizeof(Path), Pk.BaseName );
        int i;
        for( i=Depth-1; i>=1; i-- )
        {
                strncat( Path, ".", sizeof(Path) - strlen(Path) - 1 );
                strncat( Path, Chain[i], sizeof(Path) - strlen(Path) - 1 );
        }
        strncat( Path, ".", sizeof(Path) - strlen(Path) - 1 );
        strncat( Path, Chain[0], sizeof(Path) - strlen(Path) - 1 );
        UVQ_SafeCopy( Out, OutSize, Path );
        return 1;
}

/* Resolve a Palette reference to 256 RGBA colors.  ObjectIndex > 0:
   export in this package.  ObjectIndex < 0: import -> open the named
   package from the same directory and parse its palette export.     */
static int UVQ_ResolvePalette( FPackage& Pk, i32 ObjectIndex, const char* SearchDir,
                               u8 Colors[256][4], int& NumColors )
{
        if( ObjectIndex > 0 )
        {
                int Idx = ObjectIndex - 1;
                if( Idx >= Pk.ExportCount )
                        return 0;
                const char* Cls = UVQ_ClassOfExport( Pk, Idx );
                if( !Cls || strcmp( Cls, "Palette" ) != 0 )
                        return 0;
                return UVQ_ParsePalette( Pk, Idx, Colors, NumColors );
        }
        if( ObjectIndex < 0 )
        {
                int Idx = -ObjectIndex - 1;
                if( Idx >= Pk.ImportCount )
                        return 0;
                const FImportRec& I = Pk.Imports[Idx];
                /* Walk up the import chain to the package import.       */
                const char* PkgName = NULL;
                i32 PI = I.PackageIndex;
                int Hops = 0;
                while( PI < 0 && Hops++ < Pk.ImportCount )
                {
                        int PIdx = -PI - 1;
                        if( PIdx >= Pk.ImportCount )
                                return 0;
                        PI = Pk.Imports[PIdx].PackageIndex;
                        if( PI == 0 )
                        {
                                PkgName = Pk.Names[ Pk.Imports[PIdx].NameIdx ];
                                break;
                        }
                }
                if( !PkgName )
                        return 0;
                /* 2.2x: Get + pin under the store lock.  RefCount > 0
                   blocks the drain's Release, so Other->Data stays valid
                   while this worker reads it without the lock. */
                UVQ_StoreLock();
                FPackage* Other = g_Store.Get( PkgName, SearchDir );
                if( !Other )
                {
                        UVQ_StoreUnlock();
                        return 0;
                }
                Other->RefCount++;
                UVQ_StoreUnlock();
                int Result = 0;
                g_IndexVariant = Other->IndexVariant;   /* 2.2x TLS */
                int E;
                for( E=0; E<Other->ExportCount; E++ )
                {
                        if( strcmp( Other->Names[ Other->Exports[E].NameIndex ],
                                    Pk.Names[ I.NameIdx ] ) != 0 )
                                continue;
                        const char* Cls = UVQ_ClassOfExport( *Other, E );
                        if( Cls && strcmp( Cls, "Palette" ) == 0 )
                        {
                                Result = UVQ_ParsePalette( *Other, E, Colors, NumColors );
                                break;
                        }
                }
                g_IndexVariant = Pk.IndexVariant;
                UVQ_StoreLock();
                Other->RefCount--;
                g_Store.DropIfIdle( *Other );
                UVQ_StoreUnlock();
                return Result;
        }
        return 0;
}

/*---------------------------------------------------------------------------------------
        Texel decode into RGB565 codebook words (2.6 - the Mandrill.vqt
        format; see UVQ_Pack565 below).  The 2.2-2.5 RGB1555 "display
        format" rule was an inference from the RGB1555 ARENA recipe and
        is WRONG for the codebook: the SDK's own reference file decodes
        pixel-perfect under 565.  The transparent texel word stays
        0x0000 (black) so masked VQ textures satisfy the SDK's chroma-key
        convention (the VQT header's bfChroma0 flag - vqlib.h) through
        CIFDrv's C3D_ETEXOP_CHROMAKEY draw path.
---------------------------------------------------------------------------------------*/

/* Masked textures reserve black for the hardware chroma key.
   Use the nearest nonzero green for otherwise opaque black. */
static inline u16 UVQ_Pack565( int R, int G, int B, int Masked )
{
        u16 W = (u16)( ((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3) );
        return (Masked && !W) ? (u16)0x0020 : W;
}

/* Palette -> 565 word table, with CIFDrv's MaxColor normalization
   (CifScaleChannel: floor(v * 255 / Max.c), clamped) and the UE1
   masked convention (palette index 0 = transparent, PF_Masked).     */
static void UVQ_BuildPalWords( const u8 Colors[256][4], int NumColors,
                               const u8 MaxColor[4], int bMasked, u16 Words[256] )
{
        int i;
        for( i=0; i<256; i++ )
        {
                int bTrans = ( bMasked && i == 0 );
                if( i >= NumColors )
                {
                        /* P8 engine textures index a 256-entry palette;
                           entries the palette object does not carry are
                           built black like the engine's zeroed colors.  */
                        Words[i] = bTrans ? (u16)0x0000 : UVQ_Pack565( 0, 0, 0, bMasked );
                        continue;
                }
                int R = Colors[i][0], G = Colors[i][1], B = Colors[i][2];
                if( !bTrans )
                {
                        /* Normalize by MaxColor (CIFDrv CifScaleChannel). */
                        int C;
                        int Ch[3];
                        Ch[0] = R; Ch[1] = G; Ch[2] = B;
                        for( C=0; C<3; C++ )
                        {
                                int Max = MaxColor[C];
                                if( Max <= 0 )
                                        Max = 255;
                                int Scaled = ( Ch[C] * 255 ) / Max;
                                if( Scaled > 255 ) Scaled = 255;
                                if( Scaled < 0 )   Scaled = 0;
                                Ch[C] = Scaled;
                        }
                        R = Ch[0]; G = Ch[1]; B = Ch[2];
                }
                Words[i] = bTrans ? (u16)0x0000 : UVQ_Pack565( R, G, B, bMasked );
        }
}

/* One mip -> WORD texels, in the source format the driver's
   CifConvertMipDisplay accepts (P8 / RGBA7 / RGB16 / RGBA8).        */
static void UVQ_DecodeMipWords( const FTexMip& M, int Format,
                                const u16 PalWords[256], int bMasked,
                                u16* Dst )
{
        int N = M.USize * M.VSize;
        const u8* Data = M.Data;
        int i;
        if( Format == TEXF_P8 )
        {
                for( i=0; i<N; i++ )
                        Dst[i] = PalWords[ Data[i] ];
        }
        else if( Format == TEXF_RGBA7 )
        {
                /* BGRA7777, 7-bit channels expanded like the driver.     */
                for( i=0; i<N; i++ )
                {
                        const u8* P = Data + i*4;
                        int R = (P[2]<<1) | (P[2]>>6);
                        int G = (P[1]<<1) | (P[1]>>6);
                        int B = (P[0]<<1) | (P[0]>>6);
                        int bTrans = ( bMasked && P[3] == 0 );
                        Dst[i] = bTrans ? (u16)0x0000 : UVQ_Pack565( R, G, B, bMasked );
                }
        }
        else if( Format == TEXF_RGBA8 )
        {
                for( i=0; i<N; i++ )
                {
                        const u8* P = Data + i*4;
                        int bTrans = ( bMasked && P[3] == 0 );
                        Dst[i] = bTrans ? (u16)0x0000 : UVQ_Pack565( P[2], P[1], P[0], bMasked );
                }
        }
        else /* TEXF_RGB16: engine R5G6B5 -> repack into 565. */
        {
                for( i=0; i<N; i++ )
                {
                        u16 P = (u16)( Data[i*2] | (Data[i*2+1] << 8) );
                        int R5 = (P >> 11) & 31, G6 = (P >> 5) & 63, B5 = P & 31;
                        int R = (R5 << 3) | (R5 >> 2);
                        int G = (G6 << 2) | (G6 >> 4);
                        int B = (B5 << 3) | (B5 >> 2);
                        Dst[i] = UVQ_Pack565( R, G, B, bMasked );
                }
        }
}

/* Point-sample level halving, the driver's CifSynthMipDisplay /
   Epic OpenGLDrv StepBits logic: out(x,y) = src(x<<1, y<<1).        */
static void UVQ_SynthMipWords( const u16* Src, int SU, int SV, u16* Dst, int W, int H )
{
        int x, y;
        for( y=0; y<H; y++ )
        {
                const u16* Row = Src + ((y << 1) & (SV - 1)) * SU;
                u16* Out = Dst + y * W;
                for( x=0; x<W; x++ )
                        Out[x] = Row[(x << 1) & (SU - 1)];
        }
}

/*---------------------------------------------------------------------------------------
        VQ encoder.

        Codebook entries are 2x2 texel blocks (C3D_CODEBOOKENTRY:
        ul, ur, ll, lr), one byte index per block, one codebook for the
        whole mip chain (SDK manual ch. 4).  Distinct-block collection
        makes limited-palette textures (most of Unreal's) encode
        LOSSLESSLY; otherwise a deterministic weighted k-means (vector
        quantization proper) builds the 256-entry book.
---------------------------------------------------------------------------------------*/

struct FBlock
{
        u16 W[4];               /* ul, ur, ll, lr                         */
        u32 Count;              /* training weight                        */
        i32 Code;               /* assigned codebook entry                */
        i32 Err;                /* residual after assignment              */
};

/* Weight G6 at unit weight to retain the relative G5 weight of four.
   A mask mismatch costs more than any complete RGB block. */
#define UVQ_ALPHA_PENALTY   1000000
static inline i32 UVQ_WordDist( u16 A, u16 B, int bMasked )
{
        if( A == B )
                return 0;
        if( bMasked && (!A || !B) )
                return UVQ_ALPHA_PENALTY;
        int DR = (A >> 11) - (B >> 11);
        int DG = ((A >> 5) & 63) - ((B >> 5) & 63);
        int DB = ( A        & 31) - ( B        & 31);
        return (i32)( 2*DR*DR + DG*DG + 1*DB*DB );
}

/* Open-addressing hash over the four texel words (shared by the block
   set and the codebook exact-match table). */
static u32 UVQ_BlockHash( const u16 W[4] )
{
        u32 H = (u32)W[0] * 0x9E3779B1u;
        H ^= (u32)W[1] * 0x85EBCA77u;
        H ^= (u32)W[2] * 0xC2B2AE3Du;
        H ^= (u32)W[3] * 0x27D4EB2Fu;
        H ^= H >> 15;
        return H;
}

static inline i32 UVQ_BlockDist( const u16 A[4], const u16 B[4], int bMasked )
{
        return UVQ_WordDist( A[0], B[0], bMasked ) + UVQ_WordDist( A[1], B[1], bMasked )
             + UVQ_WordDist( A[2], B[2], bMasked ) + UVQ_WordDist( A[3], B[3], bMasked );
}

/* Open-addressing hash over the four texel words (insert-only). */
struct FBlockSet
{
        FBlock* Slots;
        u32     Mask;
        u32     Num;

        FBlockSet( void ) : Slots(NULL), Mask(0), Num(0) {}
        ~FBlockSet() { free( Slots ); }

        int Init( u32 MaxBlocks )
        {
                u32 Cap = 1024;
                while( Cap < MaxBlocks * 4 )
                        Cap <<= 1;
                Slots = (FBlock*) calloc( Cap, sizeof(FBlock) );
                if( !Slots )
                        return 0;
                Mask = Cap - 1;
                Num  = 0;
                return 1;
        }
        static u32 HashOf( const u16 W[4] )
        {
                return UVQ_BlockHash( W );
        }
        FBlock* Find( const u16 W[4] )
        {
                u32 H = HashOf( W ) & Mask;
                while( Slots[H].Count )
                {
                        if( Slots[H].W[0]==W[0] && Slots[H].W[1]==W[1]
                        &&  Slots[H].W[2]==W[2] && Slots[H].W[3]==W[3] )
                                return &Slots[H];
                        H = (H + 1) & Mask;
                }
                return NULL;
        }
        FBlock* Add( const u16 W[4] )
        {
                u32 H = HashOf( W ) & Mask;
                while( Slots[H].Count )
                {
                        if( Slots[H].W[0]==W[0] && Slots[H].W[1]==W[1]
                        &&  Slots[H].W[2]==W[2] && Slots[H].W[3]==W[3] )
                        {
                                Slots[H].Count++;
                                return &Slots[H];
                        }
                        H = (H + 1) & Mask;
                }
                Slots[H].W[0]=W[0]; Slots[H].W[1]=W[1];
                Slots[H].W[2]=W[2]; Slots[H].W[3]=W[3];
                Slots[H].Count = 1;
                Slots[H].Code  = -1;
                Slots[H].Err   = 0;
                Num++;
                return &Slots[H];
        }
        /* Compact the live blocks into Dst (array order = hash order,
           then sorted by the caller for determinism). */
        u32 Collect( FBlock* Dst )
        {
                u32 Cap = Mask + 1;
                u32 N = 0;
                u32 H;
                for( H=0; H<Cap; H++ )
                        if( Slots[H].Count )
                                Dst[N++] = Slots[H];
                return N;
        }
};

/* Weighted k-means (vector quantization) over the distinct blocks. */
static int UVQ_BlockCompare( const void* A, const void* B )
{
        const FBlock* X = (const FBlock*) A;
        const FBlock* Y = (const FBlock*) B;
        if( X->Count != Y->Count )
                return ( X->Count > Y->Count ) ? -1 : 1;   /* frequent first */
        if( X->W[0] != Y->W[0] ) return ( X->W[0] < Y->W[0] ) ? -1 : 1;
        if( X->W[1] != Y->W[1] ) return ( X->W[1] < Y->W[1] ) ? -1 : 1;
        if( X->W[2] != Y->W[2] ) return ( X->W[2] < Y->W[2] ) ? -1 : 1;
        if( X->W[3] != Y->W[3] ) return ( X->W[3] < Y->W[3] ) ? -1 : 1;
        return 0;
}

/* Weighted k-means (vector quantization) over the distinct blocks.
   Means round to nearest; the iteration cap is 8 because Lloyd
   refinement from the frequency-ranked seed converges visually within a
   few iterations and integer floor/round means oscillate between
   adjacent 5-bit codewords instead of settling (machine-checked: with
   the cap the runs stay deterministic and fast on the target CPU). */
static void UVQ_TrainCodebook( FBlock* Blocks, u32 NumBlocks, u16 CB[256][4], int bMasked )
{
        /* Per-entry accumulators, declared up front (VC6-safe, no init
           is skipped anywhere in this function). */
        i32 Sum[256][4][3];     /* weighted channel sums per entry      */
        i32 WtAll[256][4];      /* opaque-texel weights per entry       */
        u32 UsedCount[256];
        u32 i, K;
        int  Iter;
        /* Seed: the 256 most frequent distinct blocks (already sorted). */
        K = ( NumBlocks < 256 ) ? NumBlocks : 256;
        for( i=0; i<K; i++ )
        {
                CB[i][0]=Blocks[i].W[0]; CB[i][1]=Blocks[i].W[1];
                CB[i][2]=Blocks[i].W[2]; CB[i][3]=Blocks[i].W[3];
        }
        if( NumBlocks <= 256 )
        {
                /* Exact codebook.  Pad the unused entries too - the
                   codebook words go into the .VQT file verbatim and the
                   file must never carry uninitialized heap bytes. */
                for( i=K; i<256; i++ )
                {
                        CB[i][0]=0x0000; CB[i][1]=0x0000; CB[i][2]=0x0000; CB[i][3]=0x0000;
                }
                return;
        }

        /* Keep one seed per observed transparency pattern, including
           rare silhouettes absent from the most frequent 256 blocks. */
        if( bMasked )
        {
                int Seen[16] = {0};
                u32 Next = 0;
                for( i=0; i<NumBlocks; i++ )
                {
                        const u16* W = Blocks[i].W;
                        int Mask = (!W[0]) | ((!W[1])<<1) | ((!W[2])<<2) | ((!W[3])<<3);
                        if( !Seen[Mask] )
                        {
                                Seen[Mask] = 1;
                                memcpy( CB[Next++], W, sizeof(CB[0]) );
                        }
                }
                for( i=0; Next<256; i++ )
                {
                        u32 J;
                        for( J=0; J<Next; J++ )
                                if( !memcmp(CB[J], Blocks[i].W, sizeof(CB[0])) )
                                        break;
                        if( J == Next )
                                memcpy( CB[Next++], Blocks[i].W, sizeof(CB[0]) );
                }
        }

        for( Iter=0; Iter<8; Iter++ )
        {
                u32 Changed = 0;
                u32 Dead = 0;
                u32 j;
                int  T;
                /* Assignment (exact members break out of the scan).     */
                for( i=0; i<NumBlocks; i++ )
                {
                        i32 Best = -1;
                        u32 BestJ = 0, j2;
                        for( j2=0; j2<256; j2++ )
                        {
                                i32 D = UVQ_BlockDist( Blocks[i].W, CB[j2], bMasked );
                                if( Best < 0 || D < Best )
                                {
                                        Best = D;
                                        BestJ = j2;
                                        if( Best == 0 )
                                                break;   /* exact member */
                                }
                        }
                        Blocks[i].Code = (i32) BestJ;
                        Blocks[i].Err  = Best;
                }
                /* Means: ONE pass over the blocks accumulating per-entry
                   sums (the entry-by-entry rescan made each iteration
                   O(256 * NumBlocks) instead of O(NumBlocks)).  The
                   convergence signal is a codebook entry actually
                   changing below; member residuals never reach zero and
                   would always burn all iterations. */
                memset( Sum,     0, sizeof(Sum) );
                memset( WtAll,   0, sizeof(WtAll) );
                memset( UsedCount, 0, sizeof(UsedCount) );
                for( i=0; i<NumBlocks; i++ )
                {
                        i32 Code = Blocks[i].Code;
                        u32 Cnt  = Blocks[i].Count;
                        UsedCount[Code]++;
                        for( T=0; T<4; T++ )
                        {
                                u16 W = Blocks[i].W[T];
                                if( !bMasked || W )
                                {
                                        Sum[Code][T][0] += (i64)( W        & 31) * Cnt;
                                        Sum[Code][T][1] += (i64)((W >> 5)  & 63) * Cnt;
                                        Sum[Code][T][2] += (i64)(W >> 11) * Cnt;
                                        WtAll[Code][T]  += Cnt;
                                }
                        }
                }
                for( j=0; j<256; j++ )
                {
                        u16 New[4];
                        if( !UsedCount[j] )
                        {
                                Dead++;
                                continue;
                        }
                        for( T=0; T<4; T++ )
                        {
                                if( !WtAll[j][T] )
                                {
                                        /* every member transparent here    */
                                        New[T] = 0x0000;
                                }
                                else
                                {
                                        /* round to nearest, not floor: an
                                           unbiased mean oscillates far less
                                           between adjacent 5-bit words   */
                                        int R5 = (int)( ( 2*Sum[j][T][2] + WtAll[j][T] ) / ( 2*WtAll[j][T] ) );   /* r in bits 11-15 */
                                        int G6 = (int)( ( 2*Sum[j][T][1] + WtAll[j][T] ) / ( 2*WtAll[j][T] ) );
                                        int B5 = (int)( ( 2*Sum[j][T][0] + WtAll[j][T] ) / ( 2*WtAll[j][T] ) );
                                        New[T] = UVQ_Pack565( R5 << 3, G6 << 2, B5 << 3, bMasked );
                                }
                        }
                        if( New[0]!=CB[j][0] || New[1]!=CB[j][1]
                        ||  New[2]!=CB[j][2] || New[3]!=CB[j][3] )
                        {
                                CB[j][0]=New[0]; CB[j][1]=New[1];
                                CB[j][2]=New[2]; CB[j][3]=New[3];
                                Changed++;
                        }
                }
                /* Reseed dead entries from the worst-represented blocks
                   (largest weighted error, in deterministic order).     */
                if( Dead )
                {
                        for( j=0; j<256 && Dead; j++ )
                        {
                                i64 BestErr = 0;
                                u32 BestI = 0xFFFFFFFFu;
                                if( UsedCount[j] )
                                        continue;
                                for( i=0; i<NumBlocks; i++ )
                                {
                                        /* Err <= 4,000,000 and Count <= ~87k,
                                           so the product needs 64 bits - the
                                           only 64-bit op left here, and it
                                           runs only for dead entries.     */
                                        i64 E = (i64) Blocks[i].Err * (i64) Blocks[i].Count;
                                        if( E > BestErr )
                                        {
                                                BestErr = E;
                                                BestI = i;
                                        }
                                }
                                if( BestI == 0xFFFFFFFFu )
                                        break;
                                CB[j][0]=Blocks[BestI].W[0]; CB[j][1]=Blocks[BestI].W[1];
                                CB[j][2]=Blocks[BestI].W[2]; CB[j][3]=Blocks[BestI].W[3];
                                Blocks[BestI].Err = 0;
                                Blocks[BestI].Code = (i32) j;
                                UsedCount[j] = 1;
                                Dead--;
                        }
                }
                if( !Changed )
                        break;
        }
        (void) K;
}

/*---------------------------------------------------------------------------------------
        One texture -> VQT file.
---------------------------------------------------------------------------------------*/

struct FLevel
{
        u16* Words;
        u8*  Idx;               /* codebook index map (IW*IH bytes)       */
        int  W, H;              /* texel dims                              */
        int  IW, IH;            /* index map dims = W/2, H/2               */
        i32  Bytes;             /* IW * IH index bytes                     */
};

static u32 UVQ_NearestCode( const u16 B[4], const u16 CB[256][4], int bMasked )
{
        u32 BestJ = 0, j;
        i32 Best = -1;
        for( j=0; j<256; j++ )
        {
                i32 D = UVQ_BlockDist( B, CB[j], bMasked );
                if( Best < 0 || D < Best )
                {
                        Best = D;
                        BestJ = j;
                        if( Best == 0 )
                                break;          /* exact member        */
                }
        }
        return BestJ;
}

/*---------------------------------------------------------------------------------------
        Outcomes (UVQConv.log records one line per texture).
---------------------------------------------------------------------------------------*/

/*---------------------------------------------------------------------------------------
        2.2x: per-task output capture.

        The serial build wrote every line the moment it happened.  The
        threaded build converts textures in parallel but must still write
        the log in serial order, so every emitter appends to a capture
        buffer and the ordered drain replays them in Phase-1 order:
          SinkOut = lines that went to stdout AND the log (package lines)
          SinkLog = log-only lines (per-texture results)
          SinkErr = stderr lines (diagnostics)
---------------------------------------------------------------------------------------*/

struct FSink
{
        /* Plain C struct - tasks and ranges live in realloc'd arrays and
           are zeroed with memset at creation; UVQ_SinkFlush frees the
           buffers, so no constructor or destructor is wanted here.
           Out = stdout AND log (identical text), Std = stdout only,
           Log = log only, Err = stderr only - 2.2 used different line
           formats on console and in the log, and the drain keeps that. */
        char* OutBuf;  long OutLen,  OutCap;
        char* StdBuf;  long StdLen,  StdCap;
        char* LogBuf;  long LogLen,  LogCap;
        char* ErrBuf;  long ErrLen,  ErrCap;
};

static int UVQ_BufAdd( char** Buf, long* Len, long* Cap, const char* S, long N )
{
        if( *Len + N + 1 > *Cap )
        {
                long  NewCap = ( *Cap > 0 ) ? *Cap : 256;
                char* New;
                while( NewCap < *Len + N + 1 )
                        NewCap *= 2;
                New = (char*) realloc( *Buf, (size_t) NewCap );
                if( !New )
                        return 0;
                *Buf = New;
                *Cap = NewCap;
        }
        memcpy( *Buf + *Len, S, (size_t) N );
        *Len += N;
        (*Buf)[*Len] = 0;
        return 1;
}

static void UVQ_SinkVAdd( char** Buf, long* Len, long* Cap,
                          const char* Fmt, va_list Va )
{
        char Tmp[2048];
        int  N = UVQ_VSNPRINTF( Tmp, sizeof(Tmp) - 1, Fmt, Va );
        if( N < 0 )
                N = 0;
        if( N >= (int) sizeof(Tmp) )
                N = (int) sizeof(Tmp) - 1;
        Tmp[N] = 0;
        UVQ_BufAdd( Buf, Len, Cap, Tmp, (long) N );
}

static void UVQ_SinkOut( FSink* S, const char* Fmt, ... )
{
        va_list Va; va_start( Va, Fmt );
        UVQ_SinkVAdd( &S->OutBuf, &S->OutLen, &S->OutCap, Fmt, Va );
        va_end( Va );
}

static void UVQ_SinkStd( FSink* S, const char* Fmt, ... )   /* stdout only */
{
        va_list Va; va_start( Va, Fmt );
        UVQ_SinkVAdd( &S->StdBuf, &S->StdLen, &S->StdCap, Fmt, Va );
        va_end( Va );
}

static void UVQ_SinkLog( FSink* S, const char* Fmt, ... )
{
        va_list Va; va_start( Va, Fmt );
        UVQ_SinkVAdd( &S->LogBuf, &S->LogLen, &S->LogCap, Fmt, Va );
        va_end( Va );
}

static void UVQ_SinkErr( FSink* S, const char* Fmt, ... )
{
        va_list Va; va_start( Va, Fmt );
        UVQ_SinkVAdd( &S->ErrBuf, &S->ErrLen, &S->ErrCap, Fmt, Va );
        va_end( Va );
}

/* Drain side: write the captured lines to their streams, then free. */
static void UVQ_SinkFlush( FSink* S, FILE* Log )
{
        if( S->OutLen )
        {
                fwrite( S->OutBuf, 1, (size_t) S->OutLen, stdout );
                if( Log )
                        fwrite( S->OutBuf, 1, (size_t) S->OutLen, Log );
        }
        if( S->StdLen )
                fwrite( S->StdBuf, 1, (size_t) S->StdLen, stdout );
        if( S->LogLen && Log )
                fwrite( S->LogBuf, 1, (size_t) S->LogLen, Log );
        if( S->ErrLen )
        {
                /* 2.3: diagnostics land in the log too - a run's log must
                   be self-sufficient for debugging (the 2.2x ErrBuf went
                   to stderr only and was lost on every full-game run). */
                fwrite( S->ErrBuf, 1, (size_t) S->ErrLen, stderr );
                if( Log )
                        fwrite( S->ErrBuf, 1, (size_t) S->ErrLen, Log );
        }
        free( S->OutBuf ); S->OutBuf = NULL; S->OutLen = 0; S->OutCap = 0;
        free( S->StdBuf ); S->StdBuf = NULL; S->StdLen = 0; S->StdCap = 0;
        free( S->LogBuf ); S->LogBuf = NULL; S->LogLen = 0; S->LogCap = 0;
        free( S->ErrBuf ); S->ErrBuf = NULL; S->ErrLen = 0; S->ErrCap = 0;
}

enum
{
        UVQ_R_CONVERTED = 0,        /* a .VQT file was written              */
        UVQ_R_PARSE,                /* object parse failed in every variant */
        UVQ_R_ENGINE,               /* bParametric / bRealtime              */
        UVQ_R_NOMIPS,               /* no mipmaps stored                    */
        UVQ_R_SMALL,                /* VQ would not save VRAM at this size  */
        UVQ_R_PALETTE,              /* P8 palette missing or unresolved     */
        UVQ_R_FORMAT,               /* 2.3: DXT1 / RGB8 - real UE1 formats
                                       (UnTex.h ETextureFormat) but not
                                       convertible to VQ; the driver keeps
                                       serving the live engine bits        */
        UVQ_R_OOM,                  /* out of memory                        */
        UVQ_R_WRITE,
        UVQ_R_LARGE,
        UVQ_R_COMPANION,
        UVQ_NUM_REASONS
};


static const char* UVQ_ReasonText( int R )
{
        switch( R )
        {
                case UVQ_R_CONVERTED: return "converted";
                case UVQ_R_PARSE:     return "object parse failed";
                case UVQ_R_COMPANION: return "unsupported or invalid native/compressed mip pair";
                case UVQ_R_ENGINE:    return "engine-generated (bParametric/bRealtime), driver keeps the live engine bits";
                case UVQ_R_NOMIPS:    return "no mipmaps stored";
                case UVQ_R_SMALL:     return "too small for VQ to save VRAM, driver RGB1555 path stays (negligible cost)";
                case UVQ_R_PALETTE:   return "P8 palette missing or unresolvable, driver RGB1555 path stays";
                case UVQ_R_FORMAT:    return "unsupported native texture format, driver RGB1555 path stays";
                case UVQ_R_OOM:       return "out of memory";
                case UVQ_R_LARGE:     return "above the driver limit of 1024 texels per axis";
                case UVQ_R_WRITE:     return "could not write the .VQT file";
        }
        return "unknown";
}

struct FScanStats
{
        int PackagesOK;
        int PackagesFailed;
        int Converted;
        int Skipped;
        int Reasons[UVQ_NUM_REASONS];

        FScanStats( void )
        {
                int R;
                PackagesOK     = 0;
                PackagesFailed = 0;
                Converted      = 0;
                Skipped        = 0;
                for( R=0; R<UVQ_NUM_REASONS; R++ )
                        Reasons[R] = 0;
        }
};

static int UVQ_ConvertTexture( FPackage& Pk, int ExportIndex, const char* SearchDir,
                               FSink* S, int* Reason )
{
        /* Every local up front: no goto below crosses an initializer
           (VC6 C2362-safe). */
        FTexProps Props;
        FTexMip   EngineMips[12];
        int       NumEngineMips = 0;
        FLevel    Levels[UVQ_MAX_CHAIN];
        int       NumLevels = 0;
        FBlockSet Set;
        FBlock*   Blocks = NULL;
        u32       NumBlocks = 0;
        u16     (*CB)[4] = NULL;
        u8*       OutBuf = NULL;
        long      FileSize = 0;
        u16       PalWords[256];
        u8        Colors[256][4];
        int       NumColors = 0;
        int       bMasked = 0;
        int       W0 = 0, H0 = 0;
        int       L;
        int       bOom = 0;
        int       bExact = 0;
        int       Result = 0;
        char      TexPath[UVQ_MAX_PATH];
        char      FileName[UVQ_MAX_PATH];

        memset( Levels, 0, sizeof(Levels) );
        memset( PalWords, 0, sizeof(PalWords) );
        *Reason = UVQ_R_CONVERTED;
        g_IndexVariant = Pk.IndexVariant;   /* 2.2x: per-package variant */ 

        /* The "<Package>.<Group...>.<Texture>" key - also the log name. */
        if( !UVQ_ObjectPath( Pk, ExportIndex, TexPath, sizeof(TexPath) ) )
        {
                UVQ_SinkErr( S, "UVQConv:   texture export %d: object path failed\n", ExportIndex );
                *Reason = UVQ_R_PARSE;
                goto Done;
        }

        {
                /* 2.3: Why distinguishes "object parse failed in every
                   property variant" (a layout problem) from "the format is
                   DXT1/RGB8 and VQ does not apply" (a named, expected
                   outcome).  2.2x reported both as one opaque reason. */
                int ParseWhy = 0;
                if( !UVQ_ParseTexture( Pk, ExportIndex, Props, EngineMips, NumEngineMips, ParseWhy ) )
                {
                        *Reason = ParseWhy ? UVQ_R_FORMAT
                                : Props.bHasComp ? UVQ_R_COMPANION : UVQ_R_PARSE;
                        UVQ_SinkErr( S, "UVQConv:   texture '%s' export %d: %s (Format=%d CompFormat=%d)\n",
                                     TexPath, ExportIndex, UVQ_ReasonText( *Reason ),
                                     Props.Format, Props.CompFormat );
                        goto Done;
                }
        }
        if( Props.bParametric || Props.bRealtime )
        {
                *Reason = UVQ_R_ENGINE;   /* engine-generated: no stored data  */
                goto Done;
        }
        if( NumEngineMips < 1 )
        {
                *Reason = UVQ_R_NOMIPS;
                goto Done;
        }
        if( EngineMips[0].USize > 1024 || EngineMips[0].VSize > 1024 )
        {
                *Reason = UVQ_R_LARGE;
                goto Done;
        }
        if( EngineMips[0].USize < UVQ_MIN_TEXEL || EngineMips[0].VSize < UVQ_MIN_TEXEL )
        {
                *Reason = UVQ_R_SMALL;    /* stays on the RGB1555 arena path   */
                goto Done;
        }

        /* VQ only when it actually SAVES texture memory: the 2 KB codebook
           dominates below 32x32 texels (a 16x16 RGB1555 chain is 640
           bytes; its VQ form is 2148).  Compare the exact chain costs:
           RGB1555 chain = sum(W_i*H_i*2), VQ = 2068 + sum(index bytes). */
        {
                long Chain1555 = 0;
                long ChainVQ   = 20 + 2048;
                long W = EngineMips[0].USize, H = EngineMips[0].VSize;
                while( W >= UVQ_MIN_TEXEL && H >= UVQ_MIN_TEXEL )
                {
                        Chain1555 += W * H * 2;
                        ChainVQ   += (W / 2) * (H / 2);
                        W >>= 1;
                        H >>= 1;
                }
                if( ChainVQ >= Chain1555 )
                {
                        *Reason = UVQ_R_SMALL;    /* RGB1555 is cheaper - skip      */
                        goto Done;
                }
        }

        bMasked = ( ( Props.PolyFlags & UVQ_PF_Masked ) || Props.bMasked ) ? 1 : 0;

        /* P8 needs its palette (possibly from another package).          */
        if( Props.Format == TEXF_P8 )
        {
                if( !Props.PaletteObj )
                {
                        UVQ_SinkErr( S, "UVQConv:   texture '%s': P8 without palette\n", TexPath );
                        *Reason = UVQ_R_PALETTE;
                        goto Done;
                }
                if( !UVQ_ResolvePalette( Pk, Props.PaletteObj, SearchDir, Colors, NumColors ) )
                {
                        UVQ_SinkErr( S, "UVQConv:   texture '%s': palette (obj %d) unresolved\n",
                                     TexPath, Props.PaletteObj );
                        *Reason = UVQ_R_PALETTE;
                        goto Done;
                }
                UVQ_BuildPalWords( Colors, NumColors, Props.MaxColor, bMasked, PalWords );
        }

        W0 = EngineMips[0].USize;
        H0 = EngineMips[0].VSize;
        for( L=0; L<UVQ_MAX_CHAIN && !bOom; L++ )
        {
                int W = W0 >> L;
                int H = H0 >> L;
                if( W < UVQ_MIN_TEXEL || H < UVQ_MIN_TEXEL )
                        break;
                Levels[L].W = W;
                Levels[L].H = H;
                Levels[L].IW = W / 2;
                Levels[L].IH = H / 2;
                Levels[L].Bytes = Levels[L].IW * Levels[L].IH;
                Levels[L].Words = (u16*) malloc( (size_t) W * H * sizeof(u16) );
                Levels[L].Idx   = (u8*) malloc( (size_t) Levels[L].Bytes );
                if( !Levels[L].Words || !Levels[L].Idx )
                {
                        bOom = 1;
                        break;
                }
                if( L == 0 )
                {
                        UVQ_DecodeMipWords( EngineMips[0], Props.Format, PalWords, bMasked, Levels[0].Words );
                }
                else if( L < NumEngineMips
                     &&  EngineMips[L].USize == W && EngineMips[L].VSize == H )
                {
                        UVQ_DecodeMipWords( EngineMips[L], Props.Format, PalWords, bMasked, Levels[L].Words );
                }
                else
                {
                        UVQ_SynthMipWords( Levels[L-1].Words, Levels[L-1].W, Levels[L-1].H,
                                           Levels[L].Words, W, H );
                }
                NumLevels = L + 1;
        }
        if( bOom )
        {
                UVQ_SinkErr( S, "UVQConv: out of memory\n" );
                *Reason = UVQ_R_OOM;
                goto Done;
        }
        if( NumLevels < 1 )
        {
                *Reason = UVQ_R_SMALL;
                goto Done;
        }

        /* Collect distinct 2x2 blocks across the whole chain.            */
        {
                u32 MaxBlocks = 0;
                for( L=0; L<NumLevels; L++ )
                        MaxBlocks += (u32)( Levels[L].IW * Levels[L].IH );
                if( !Set.Init( MaxBlocks ? MaxBlocks : 1 ) )
                        bOom = 1;
                else
                {
                        Blocks = (FBlock*) malloc( sizeof(FBlock) * ( MaxBlocks ? MaxBlocks : 1 ) );
                        if( !Blocks )
                                bOom = 1;
                }
        }
        if( !bOom )
        {
                for( L=0; L<NumLevels; L++ )
                {
                        int W = Levels[L].W, H = Levels[L].H;
                        int bx, by;
                        for( by=0; by<H/2; by++ )
                        {
                                for( bx=0; bx<W/2; bx++ )
                                {
                                        u16 B[4];
                                        const u16* Base = Levels[L].Words + (2*by) * W + 2*bx;
                                        B[0] = Base[0];        /* ul       */
                                        B[1] = Base[1];        /* ur       */
                                        B[2] = Base[W];        /* ll       */
                                        B[3] = Base[W+1];      /* lr       */
                                        Set.Add( B );
                                }
                        }
                }
                NumBlocks = Set.Collect( Blocks );
                qsort( Blocks, NumBlocks, sizeof(FBlock), UVQ_BlockCompare );

                /* Codebook. */
                CB = (u16 (*)[4]) malloc( sizeof(u16) * 4 * 256 );
                if( !CB )
                        bOom = 1;
        }
        if( bOom )
        {
                UVQ_SinkErr( S, "UVQConv: out of memory\n" );
                *Reason = UVQ_R_OOM;
                goto Done;
        }

        bExact = ( NumBlocks <= 256 );
        UVQ_TrainCodebook( Blocks, NumBlocks, CB, bMasked );

        /* Exact-match table over the final codebook, then the index-map
           assignment.  Index maps are dominated by blocks that ARE
           codebook entries, so most lookups end in one hash probe
           instead of a 256-entry scan; entries keep the FIRST duplicate
           slot, exactly what the linear scan returns, so results are
           identical. */
        {
                u32 CodeHash[1024];     /* entry index + 1; 0 = empty   */
                u32 C2;
                memset( CodeHash, 0, sizeof(CodeHash) );
                for( C2=0; C2<256; C2++ )
                {
                        u32 H = UVQ_BlockHash( CB[C2] ) & 1023u;
                        int bDup = 0;
                        while( CodeHash[H] )
                        {
                                u32 E = CodeHash[H] - 1;
                                if( CB[E][0]==CB[C2][0] && CB[E][1]==CB[C2][1]
                                &&  CB[E][2]==CB[C2][2] && CB[E][3]==CB[C2][3] )
                                {
                                        bDup = 1;   /* keep the earlier one */
                                        break;
                                }
                                H = ( H + 1 ) & 1023u;
                        }
                        if( !bDup )
                                CodeHash[H] = C2 + 1;
                }

                /* Assign every block of every level its nearest codebook
                   entry: index map rows of texelW/2 bytes (Rproex4:
                   dwIndexSize = (W/2)*(H/2), read row-major).           */
                for( L=0; L<NumLevels; L++ )
                {
                        int W = Levels[L].W, H = Levels[L].H;
                        int bx, by;
                        for( by=0; by<H/2; by++ )
                        {
                                for( bx=0; bx<W/2; bx++ )
                                {
                                        u16 B[4];
                                        const u16* Base = Levels[L].Words + (2*by) * W + 2*bx;
                                        u32 Code = 0;
                                        B[0] = Base[0]; B[1] = Base[1];
                                        B[2] = Base[W]; B[3] = Base[W+1];
                                        /* exact-match probe first      */
                                        {
                                                u32 Hh = UVQ_BlockHash( B ) & 1023u;
                                                while( CodeHash[Hh] )
                                                {
                                                        u32 E = CodeHash[Hh] - 1;
                                                        if( CB[E][0]==B[0] && CB[E][1]==B[1]
                                                        &&  CB[E][2]==B[2] && CB[E][3]==B[3] )
                                                        {
                                                                Code = CodeHash[Hh];
                                                                break;
                                                        }
                                                        Hh = ( Hh + 1 ) & 1023u;
                                                }
                                        }
                                        if( !Code )
                                                Code = UVQ_NearestCode( B, CB, bMasked ) + 1;
                                        Levels[L].Idx[ by * Levels[L].IW + bx ] = (u8)( Code - 1 );
                                }
                        }
                }
        }

        /* Assemble the VQT file (Rproex4 vqlib.h container).            */
        FileSize = 20 + 2048;
        for( L=0; L<NumLevels; L++ )
                FileSize += Levels[L].Bytes;
        OutBuf = (u8*) malloc( (size_t) FileSize );
        if( OutBuf )
        {
                u8* P = OutBuf;
                u32 Hgt = (u32) H0, Wdt = (u32) W0;
                u32 MipMask = 0;
                u32 Packed;
                int C, T;
                /* 2.6: tag "1tqv" = codebook words are 565-native.      */
                *P++ = '1'; *P++ = 't'; *P++ = 'q'; *P++ = 'v';
                memcpy( P, &Hgt, 4 ); P += 4;
                memcpy( P, &Wdt, 4 ); P += 4;
                for( L=0; L<NumLevels; L++ )
                        MipMask |= (1u << L);
                Packed = ( MipMask & 0xFFF )
                       | ( UVQ_VQ_BITS << 12 )
                       | ( bMasked ? (1u << 16) : 0 );    /* bfChroma0 */
                memcpy( P, &Packed, 4 ); P += 4;
                memset( P, 0, 4 ); P += 4;
                /* Codebook: 256 entries of ul, ur, ll, lr (8 bytes).    */
                for( C=0; C<256; C++ )
                {
                        for( T=0; T<4; T++ )
                        {
                                u16 Wd = CB[C][T];
                                *P++ = (u8)( Wd & 0xFF );
                                *P++ = (u8)( Wd >> 8 );
                        }
                }
                /* Index maps: rows of texelW/2 bytes (Rproex4 layout).  */
                for( L=0; L<NumLevels; L++ )
                {
                        memcpy( P, Levels[L].Idx, (size_t) Levels[L].Bytes );
                        P += Levels[L].Bytes;
                }
        }
        else
                bOom = 1;
        if( bOom )
        {
                UVQ_SinkErr( S, "UVQConv: out of memory\n" );
                *Reason = UVQ_R_OOM;
                goto Done;
        }

        /* Output file: "<key>.VQT" in the output folder - the game System
           folder when a game root was detected (where CIFDrv.dll looks),
           else the current directory.                                  */
        UVQ_Fmt( FileName, sizeof(FileName), "%s%s%s.VQT", g_OutputDir, UVQ_SLASH, TexPath );
        if( !UVQ_WriteWholeFile( FileName, OutBuf, FileSize ) )
        {
                UVQ_SinkErr( S, "UVQConv: cannot write %s\n", FileName );
                *Reason = UVQ_R_WRITE;
                goto Done;
        }

        {
                long Chain1555 = 0;
                for( L=0; L<NumLevels; L++ )
                        Chain1555 += (long) Levels[L].W * Levels[L].H * 2;
                UVQ_SinkLog( S, "  %s: %dx%d mips=%d %s codebook, %ld bytes "
                                  "(RGB1555 chain would be %ld)\n",
                             FileName, W0, H0, NumLevels,
                             bExact ? "exact" : "k-means",
                             FileSize, Chain1555 );
        }
        Result = 1;

Done:
        if( !Result && *Reason != UVQ_R_CONVERTED )
                UVQ_SinkLog( S, "  skipped %s: %s\n", TexPath, UVQ_ReasonText( *Reason ) );
        for( L=0; L<UVQ_MAX_CHAIN; L++ )
        {
                free( Levels[L].Words );
                free( Levels[L].Idx );
                Levels[L].Words = NULL;
                Levels[L].Idx   = NULL;
        }
        free( Blocks );
        free( CB );
        free( OutBuf );
        Blocks = NULL;
        CB     = NULL;
        OutBuf = NULL;
        return Result;
}

/*---------------------------------------------------------------------------------------
        2.2x conversion engine: serial parse/queue, parallel convert,
        ordered drain.  See the 2.2x note at the top of this file.
---------------------------------------------------------------------------------------*/

struct FConvTask
{
        char  BaseName[UVQ_MAX_NAME];
        char  SearchDir[UVQ_MAX_PATH];
        int   ExportIndex;
        int   Reason;
        volatile long Done;          /* worker -> drain handshake        */
        FSink Sink;
};

struct FDrainRange
{
        int   Kind;                  /* 0 = raw text, 1 = package        */
        int   Failed;                /* package failed to load           */
        char  BaseName[UVQ_MAX_NAME];
        int   FirstTask;
        int   NumTasks;
        FSink Sink;                  /* header / summary lines           */
};

static FConvTask*    g_Tasks     = NULL;
static int           g_NumTasks  = 0;
static int           g_TaskCap   = 0;
static FDrainRange*  g_Ranges    = NULL;
static int           g_NumRanges = 0;
static int           g_RangeCap  = 0;
static volatile long g_NextTask  = 0;   /* worker task claim counter    */

static int UVQ_FetchAdd( void )
{
#ifdef _WIN32
        return (int) InterlockedExchangeAdd( (volatile LONG*) &g_NextTask, 1 );
#else
        return (int) __sync_fetch_and_add( &g_NextTask, 1 );
#endif
}

static void UVQ_StoreDone( FConvTask* T )
{
#ifdef _WIN32
        InterlockedExchange( (volatile LONG*) &T->Done, 1 );
#else
        __sync_synchronize();
        T->Done = 1;
#endif
}

/* Phase 1: queue one texture conversion (called by ProcessPackage). */
static int UVQ_AddTask( const char* BaseName, const char* SearchDir, int ExportIndex )
{
        FConvTask* T;
        if( g_NumTasks >= g_TaskCap )
        {
                int        NewCap = ( g_TaskCap > 0 ) ? g_TaskCap * 2 : 1024;
                FConvTask* New = (FConvTask*) realloc( g_Tasks,
                                        sizeof(FConvTask) * (size_t) NewCap );
                if( !New )
                        return 0;
                g_Tasks   = New;
                g_TaskCap = NewCap;
        }
        T = &g_Tasks[ g_NumTasks++ ];
        memset( T, 0, sizeof(*T) );
        UVQ_SafeCopy( T->BaseName, sizeof(T->BaseName), BaseName );
        UVQ_SafeCopy( T->SearchDir, sizeof(T->SearchDir), SearchDir );
        T->ExportIndex = ExportIndex;
        T->Reason = UVQ_R_CONVERTED;
        return 1;
}

/* Phase 1: open a drain range (raw text block or package). */
static FDrainRange* UVQ_AddRange( int Kind )
{
        FDrainRange* R;
        if( g_NumRanges >= g_RangeCap )
        {
                int          NewCap = ( g_RangeCap > 0 ) ? g_RangeCap * 2 : 256;
                FDrainRange* New = (FDrainRange*) realloc( g_Ranges,
                                        sizeof(FDrainRange) * (size_t) NewCap );
                if( !New )
                        return NULL;
                g_Ranges   = New;
                g_RangeCap = NewCap;
        }
        R = &g_Ranges[ g_NumRanges++ ];
        memset( R, 0, sizeof(*R) );
        R->Kind = Kind;
        return R;
}

/* Phase 2: run one task. */
static void UVQ_TaskRun( FConvTask* T )
{
        FPackage* Pk;
        UVQ_StoreLock();
        Pk = g_Store.Get( T->BaseName, T->SearchDir );
        if( !Pk )
        {
                FPackage* Missing = g_Store.Find( T->BaseName );
                if( Missing && Missing->Pending ) Missing->Pending--;
        }
        UVQ_StoreUnlock();
        if( !Pk )
        {
                T->Reason = UVQ_R_PARSE;
                UVQ_SinkErr( &T->Sink, "UVQConv:   texture in %s: package unavailable\n",
                             T->BaseName );
                UVQ_StoreDone( T );
                return;
        }
        g_IndexVariant = Pk->IndexVariant;    /* per-package variant        */
        UVQ_ConvertTexture( *Pk, T->ExportIndex, T->SearchDir, &T->Sink,
                              &T->Reason );
        UVQ_StoreLock();
        Pk->Pending--;
        g_Store.DropIfIdle( *Pk );
        UVQ_StoreUnlock();
        UVQ_StoreDone( T );
}

#ifdef _WIN32
static DWORD WINAPI UVQ_Worker( LPVOID Arg )
{
        (void) Arg;
        for( ;; )
        {
                int I = UVQ_FetchAdd();
                if( I >= g_NumTasks )
                        break;
                UVQ_TaskRun( &g_Tasks[I] );
        }
        return 0;
}
#else
static void* UVQ_Worker( void* Arg )
{
        (void) Arg;
        for( ;; )
        {
                int I = UVQ_FetchAdd();
                if( I >= g_NumTasks )
                        break;
                UVQ_TaskRun( &g_Tasks[I] );
        }
        return NULL;
}
#endif

static int UVQ_DefaultThreads( void )
{
#ifdef _WIN32
        SYSTEM_INFO SI;
        GetSystemInfo( &SI );
        return ( SI.dwNumberOfProcessors > 0 ) ? (int) SI.dwNumberOfProcessors : 1;
#else
        long N = sysconf( _SC_NPROCESSORS_ONLN );
        return ( N > 0 ) ? (int) N : 1;
#endif
}

/* Phase 2 driver: spawn N workers, show a progress line while they run. */
static void UVQ_ConvertAll( int Threads, int ShowProgress )
{
        int Started = 0;
        int DoneSeen;
#ifdef _WIN32
        HANDLE Handles[64];
#else
        pthread_t Tids[64];
#endif
        if( g_NumTasks == 0 )
                return;
        while( Threads > 64 ) Threads = 64;
        while( Threads < 1 )  Threads = 1;
#ifdef _WIN32
        for( ; Started < Threads; Started++ )
        {
                Handles[Started] = CreateThread( NULL, 0, UVQ_Worker, NULL, 0, NULL );
                if( !Handles[Started] )
                        break;
        }
#else
        for( ; Started < Threads; Started++ )
        {
                if( pthread_create( &Tids[Started], NULL, UVQ_Worker, NULL ) != 0 )
                        break;
        }
#endif
        if( Started == 0 )
        {
                /* No thread could start: run serially, same task order. */
                int I;
                for( I=0; I<g_NumTasks; I++ )
                        UVQ_TaskRun( &g_Tasks[I] );
                return;
        }
        do
        {
                int I;
                DoneSeen = 0;
                for( I=0; I<g_NumTasks; I++ )
                        if( g_Tasks[I].Done )
                                DoneSeen++;
                if( ShowProgress && DoneSeen < g_NumTasks )
                {
                        printf( "\rUVQConv: converting %d / %d texture(s), %d thread(s)   ",
                                DoneSeen, g_NumTasks, Started );
                        fflush( stdout );
                }
                if( DoneSeen < g_NumTasks )
                {
#ifdef _WIN32
                        Sleep( 250 );
#else
                        usleep( 250000 );
#endif
                }
        }
        while( DoneSeen < g_NumTasks );
        if( ShowProgress )
                printf( "\rUVQConv: converted %d / %d texture(s) on %d thread(s)\n",
                        g_NumTasks, g_NumTasks, Started );
#ifdef _WIN32
        WaitForMultipleObjects( (DWORD) Started, Handles, TRUE, INFINITE );
        for( ; Started > 0; Started-- )
                CloseHandle( Handles[Started - 1] );
#else
        for( ; Started > 0; Started-- )
                pthread_join( Tids[Started - 1], NULL );
#endif
}

/* Phase 3: replay everything in Phase-1 order, exactly where the serial
   build printed it, then free the queue. */
static void UVQ_DrainAll( FILE* Log, FScanStats* Stats )
{
        int RI, TI, R;
        for( RI=0; RI<g_NumRanges; RI++ )
        {
                FDrainRange* Rg = &g_Ranges[RI];
                UVQ_SinkFlush( &Rg->Sink, Log );
                if( Rg->Kind != 1 || Rg->Failed )
                        continue;
                {
                        int Converted = 0;
                        int Skipped   = 0;
                        int Reasons[UVQ_NUM_REASONS];
                        for( R=0; R<UVQ_NUM_REASONS; R++ )
                                Reasons[R] = 0;
                        for( TI=0; TI<Rg->NumTasks; TI++ )
                        {
                                FConvTask* T = &g_Tasks[ Rg->FirstTask + TI ];
                                while( !T->Done )
                                {
#ifdef _WIN32
                                        Sleep( 1 );
#else
                                        usleep( 1000 );
#endif
                                }
                                UVQ_SinkFlush( &T->Sink, Log );
                                if( T->Reason < 0 || T->Reason >= UVQ_NUM_REASONS )
                                        T->Reason = UVQ_R_PARSE;
                                if( T->Reason == UVQ_R_CONVERTED )
                                        Converted++;
                                else
                                        Skipped++;
                                Reasons[ T->Reason ]++;
                        }
                        printf( "UVQConv:   %d texture(s) converted from %s\n",
                                Converted, Rg->BaseName );
                        if( Log )
                                fprintf( Log, "package done: %d converted, %d skipped\n",
                                         Converted, Skipped );
                        Stats->PackagesOK++;
                        Stats->Converted += Converted;
                        Stats->Skipped   += Skipped;
                        for( R=0; R<UVQ_NUM_REASONS; R++ )
                                Stats->Reasons[R] += Reasons[R];
                }
                /* Same release point as 2.2: after the package's own
                   textures.  A cross-package importer may have reloaded
                   and pinned it - RefCount keeps it then. */
                {
                        FPackage* Pk;
                        UVQ_StoreLock();
                        Pk = g_Store.Find( Rg->BaseName );
                        if( Pk && Pk->Loaded && Pk->RefCount == 0 )
                                g_Store.Release( *Pk );
                        UVQ_StoreUnlock();
                }
        }
        free( g_Tasks );  g_Tasks = NULL;  g_NumTasks = 0;  g_TaskCap = 0;
        free( g_Ranges ); g_Ranges = NULL; g_NumRanges = 0; g_RangeCap = 0;
        g_NextTask = 0;
}

/*---------------------------------------------------------------------------------------
        Directory scanning.
---------------------------------------------------------------------------------------*/

static int UVQ_ExtIs( const char* Name, const char* Ext )
{
        size_t NL = strlen( Name ), EL = strlen( Ext );
        if( NL < EL )
                return 0;
        size_t i;
        for( i=0; i<EL; i++ )
        {
                char A = (char) tolower( (unsigned char) Name[NL-EL+i] );
                char B = (char) tolower( (unsigned char) Ext[i] );
                if( A != B )
                        return 0;
        }
        return 1;
}

static int UVQ_ProcessPackage( const char* Path, const char* BaseName, FILE* Log, FScanStats* Stats );

/* 2.2: engine-parity scan - walk EXACTLY the [Core.System] Paths patterns
   of the game's own Unreal.ini.  The full-tree scan covers the standard
   folders; the ini is where the ENGINE looks, so it also covers installs
   that keep packages anywhere else.  Every pattern is resolved relative
   to the System folder (the ini's home), exactly like the engine does. */
static void UVQ_ScanIniPaths( FILE* Log, FScanStats* Stats, const char* Root )
{
        char SysDir[UVQ_MAX_PATH];
        char IniPath[UVQ_MAX_PATH];
        char* Data;
        long Size = 0;
        char* Line;
        int   InCore = 0;
        int   PatNum = 0;

        if( !Root || !Root[0] )
                return;
        UVQ_Fmt( SysDir, sizeof(SysDir), "%s%sSystem", Root, UVQ_SLASH );
        if( !UVQ_IsDir( SysDir ) )
                return;
        UVQ_Fmt( IniPath, sizeof(IniPath), "%s%sUnreal.ini", SysDir, UVQ_SLASH );
        Data = (char*) UVQ_ReadWholeFile( IniPath, &Size );
        if( !Data )
        {
                FDrainRange* Rg = UVQ_AddRange( 0 );
                if( Rg )
                        UVQ_SinkLog( &Rg->Sink,
                                "ini paths   : %s not found - tree scan only\n", IniPath );
                else if( Log )
                        fprintf( Log, "ini paths   : %s not found - tree scan only\n", IniPath );
                return;
        }

        Line = Data;
        while( Line && *Line )
        {
                char* Eol = strchr( Line, '\n' );
                char  Buf[UVQ_MAX_PATH];
                char* P;
                int   Len;
                if( Eol )
                        *Eol = 0;
                Len = (int) strlen( Line );
                while( Len > 0 && ( Line[Len-1] == '\r' || Line[Len-1] == ' ' || Line[Len-1] == '\t' ) )
                        Line[--Len] = 0;
                if( Len > 1 && Line[0] == '[' )
                {
                        InCore = ( strncmp( Line, "[Core.System]", 13 ) == 0 ) ? 1 : 0;
                }
                else if( InCore && Len > 6 )
                {
                        /* case-insensitive "Paths=" prefix */
                        if( ( Line[0] == 'P' || Line[0] == 'p' )
                        &&  ( Line[1] == 'A' || Line[1] == 'a' )
                        &&  ( Line[2] == 'T' || Line[2] == 't' )
                        &&  ( Line[3] == 'H' || Line[3] == 'h' )
                        &&  ( Line[4] == 'S' || Line[4] == 's' )
                        &&    Line[5] == '=' )
                        {
                                char  Pattern[UVQ_MAX_PATH];
                                char  Full[UVQ_MAX_PATH];
                                char  Base[UVQ_MAX_NAME];
                                int   Found = 0, Tried = 0, Failed = 0;
                                UVQ_SafeCopy( Pattern, sizeof(Pattern), Line + 6 );
                                P = Pattern;
                                /* resolve "../" and ".\" against SysDir */
                                for( ;; )
                                {
                                        if( ( P[0] == '.' && P[1] == '.' )
                                        &&  ( P[2] == '\\' || P[2] == '/' ) )
                                        {
                                                char* Cut;
                                                P += 3;
                                                Cut = SysDir + strlen( SysDir );
                                                while( Cut > SysDir && *Cut != '\\' && *Cut != '/' )
                                                        Cut--;
                                                if( Cut > SysDir )
                                                        *Cut = 0;
                                                continue;
                                        }
                                        if( P[0] == '.' && ( P[1] == '\\' || P[1] == '/' ) )
                                        {
                                                P += 2;
                                                continue;
                                        }
                                        break;
                                }
                                UVQ_Fmt( Full, sizeof(Full), "%s%s%s", SysDir, UVQ_SLASH, P );
                                PatNum++;
#ifdef _WIN32
                                {
                                        WIN32_FIND_DATAA FD;
                                        HANDLE H = FindFirstFileA( Full, &FD );
                                        if( H != INVALID_HANDLE_VALUE )
                                        {
                                                do
                                                {
                                                        char* Dot;
                                                        if( FD.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
                                                                continue;
                                                        UVQ_SafeCopy( Base, sizeof(Base), FD.cFileName );
                                                        Dot = strrchr( Base, '.' );
                                                        if( Dot )
                                                                *Dot = 0;
                                                        UVQ_Fmt( Buf, sizeof(Buf), "%s%s%s",
                                                                 SysDir, UVQ_SLASH, FD.cFileName );
                                                        Found++;
                                                        if( !UVQ_ExtIs( FD.cFileName, ".utx" )
                                                        &&  !UVQ_ExtIs( FD.cFileName, ".u" )
                                                        &&  !UVQ_ExtIs( FD.cFileName, ".unr" )
                                                        &&  !UVQ_ExtIs( FD.cFileName, ".umx" ) )
                                                                continue;
                                                        Tried++;
                                                        if( !UVQ_ProcessPackage( Buf, Base, Log, Stats ) )
                                                                Failed++;
                                                }
                                                while( FindNextFileA( H, &FD ) );
                                                FindClose( H );
                                        }
                                }
#else
                                {
                                        char DirOnly[UVQ_MAX_PATH];
                                        char* Slash = strrchr( Full, '/' );
                                        DIR* D;
                                        struct dirent* DE;
                                        if( Slash )
                                        {
                                                UVQ_SafeCopy( DirOnly, sizeof(DirOnly), Full );
                                                DirOnly[ Slash - Full ] = 0;
                                                Slash++;
                                        }
                                        else
                                        {
                                                UVQ_SafeCopy( DirOnly, sizeof(DirOnly), "." );
                                                Slash = Full;
                                        }
                                        D = opendir( DirOnly );
                                        if( D )
                                        {
                                                while( (DE = readdir( D )) != NULL )
                                                {
                                                        char* Dot;
                                                        if( fnmatch( Slash, DE->d_name, 0 ) != 0 )
                                                                continue;
                                                        UVQ_SafeCopy( Base, sizeof(Base), DE->d_name );
                                                        Dot = strrchr( Base, '.' );
                                                        if( Dot )
                                                                *Dot = 0;
                                                        UVQ_Fmt( Buf, sizeof(Buf), "%s%s%s",
                                                                 DirOnly, UVQ_SLASH, DE->d_name );
                                                        Found++;
                                                        if( !UVQ_ExtIs( DE->d_name, ".utx" )
                                                        &&  !UVQ_ExtIs( DE->d_name, ".u" )
                                                        &&  !UVQ_ExtIs( DE->d_name, ".unr" )
                                                        &&  !UVQ_ExtIs( DE->d_name, ".umx" ) )
                                                                continue;
                                                        Tried++;
                                                        if( !UVQ_ProcessPackage( Buf, Base, Log, Stats ) )
                                                                Failed++;
                                                }
                                                closedir( D );
                                        }
                                }
#endif
                                {
                                        FDrainRange* Rg = UVQ_AddRange( 0 );
                                        if( Rg )
                                                UVQ_SinkOut( &Rg->Sink,
                                                        "ini path %2d: '%s' -> %d file(s), %d package(s), %d failed\n",
                                                        PatNum, Full, Found, Tried, Failed );
                                        else
                                        {
                                                printf( "ini path %2d: '%s' -> %d file(s), %d package(s), %d failed\n",
                                                        PatNum, Full, Found, Tried, Failed );
                                                if( Log )
                                                        fprintf( Log, "ini path %2d: '%s' -> %d file(s), %d package(s), %d failed\n",
                                                                 PatNum, Full, Found, Tried, Failed );
                                        }
                                }
                        }
                }
                if( Eol )
                        Line = Eol + 1;
                else
                        break;
        }
        free( Data );
}

static void UVQ_ScanDir( const char* Dir, FILE* Log, FScanStats* Stats, int Depth )
{
        if( Depth > 8 )
                return;
        char Full[UVQ_MAX_PATH];
#ifdef _WIN32
        char Pattern[UVQ_MAX_PATH];
        WIN32_FIND_DATAA FD;
        HANDLE H;
        static const char* Exts[] = { "*.utx", "*.u", "*.unr", "*.umx" };
        int E;
        for( E=0; E<4; E++ )
        {
                UVQ_Fmt( Pattern, sizeof(Pattern), "%s%s%s", Dir, UVQ_SLASH, Exts[E] );
                H = FindFirstFileA( Pattern, &FD );
                if( H == INVALID_HANDLE_VALUE )
                        continue;
                do
                {
                        if( FD.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
                                continue;
                        char Base[UVQ_MAX_NAME];
                        UVQ_SafeCopy( Base, sizeof(Base), FD.cFileName );
                        char* Dot = strrchr( Base, '.' );
                        if( Dot )
                                *Dot = 0;
                        UVQ_Fmt( Full, sizeof(Full), "%s%s%s", Dir, UVQ_SLASH, FD.cFileName );
                        if( !UVQ_ProcessPackage( Full, Base, Log, Stats ) )
                                Stats->PackagesFailed++;
                }
                while( FindNextFileA( H, &FD ) );
                FindClose( H );
        }
        /* Recurse into subdirectories (Textures\, Maps\, System\ ...).  */
        UVQ_Fmt( Pattern, sizeof(Pattern), "%s%s*", Dir, UVQ_SLASH );
        H = FindFirstFileA( Pattern, &FD );
        if( H != INVALID_HANDLE_VALUE )
        {
                do
                {
                        if( !( FD.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
                                continue;
                        if( strcmp( FD.cFileName, "." ) == 0 || strcmp( FD.cFileName, ".." ) == 0 )
                                continue;
                        char Sub[UVQ_MAX_PATH];
                        UVQ_Fmt( Sub, sizeof(Sub), "%s%s%s", Dir, UVQ_SLASH, FD.cFileName );
                        UVQ_ScanDir( Sub, Log, Stats, Depth + 1 );
                }
                while( FindNextFileA( H, &FD ) );
                FindClose( H );
        }
#else
        DIR* D = opendir( Dir );
        if( !D )
                return;
        struct dirent* DE;
        while( (DE = readdir( D )) != NULL )
        {
                if( UVQ_ExtIs( DE->d_name, ".utx" ) || UVQ_ExtIs( DE->d_name, ".u" )
                ||  UVQ_ExtIs( DE->d_name, ".unr" ) || UVQ_ExtIs( DE->d_name, ".umx" ) )
                {
                        UVQ_Fmt( Full, sizeof(Full), "%s%s%s", Dir, UVQ_SLASH, DE->d_name );
                        char Base[UVQ_MAX_NAME];
                        UVQ_SafeCopy( Base, sizeof(Base), DE->d_name );
                        char* Dot = strrchr( Base, '.' );
                        if( Dot )
                                *Dot = 0;
                        if( !UVQ_ProcessPackage( Full, Base, Log, Stats ) )
                                Stats->PackagesFailed++;
                }
        }
        rewinddir( D );
        while( (DE = readdir( D )) != NULL )
        {
                struct stat ST;
                if( strcmp( DE->d_name, "." ) == 0 || strcmp( DE->d_name, ".." ) == 0 )
                        continue;
                UVQ_Fmt( Full, sizeof(Full), "%s%s%s", Dir, UVQ_SLASH, DE->d_name );
                if( stat( Full, &ST ) != 0 || !S_ISDIR( ST.st_mode ) )
                        continue;
                UVQ_ScanDir( Full, Log, Stats, Depth + 1 );
        }
        closedir( D );
#endif
}

/* Convert every Engine.Texture export of one package.  The package is
   loaded once per run through the store (a package reached earlier as a
   cross-package palette source is converted here on its own scan turn). */
static int UVQ_ProcessPackage( const char* Path, const char* BaseName, FILE* Log, FScanStats* Stats )
{
        /* 2.2x Phase 1: load + parse + QUEUE tasks.  Every line this
           function used to print is captured into the package's drain
           range; UVQ_DrainAll replays them in this exact order.  Stats
           are updated by the drain at the package's own drain point -
           totals identical to 2.2. */
        char DirBuf[UVQ_MAX_PATH];
        FPackage* Pk;
        FDrainRange* Rg;
        int E;

        (void) Stats;

        Pk = g_Store.Find( BaseName );
        if( Pk && Pk->Processed )
                return 1;               /* its textures already queued      */
        UVQ_DirOf( Path, DirBuf, sizeof(DirBuf) );
        if( !Pk || !Pk->Loaded )
                Pk = g_Store.Get( BaseName, DirBuf );
        if( !Pk )
        {
                Rg = UVQ_AddRange( 1 );
                if( Rg )
                {
                        Rg->Failed = 1;
                        UVQ_SafeCopy( Rg->BaseName, sizeof(Rg->BaseName), BaseName );
                        UVQ_SinkErr( &Rg->Sink,
                                "UVQConv: skipping %s (parse failed at: %s)\n", Path,
                                 g_ParseStage[0] ? g_ParseStage : "unknown stage" );
                        UVQ_SinkLog( &Rg->Sink,
                                "package skipped: %s (parse failed at: %s)\n", Path,
                                 g_ParseStage[0] ? g_ParseStage : "unknown stage" );
                }
                else
                {
                        UVQ_ERRF( "UVQConv: skipping %s\n", Path );
                }
                /* The scan caller counts the failure (return 0). */
                return 0;
        }
        Pk->Processed = 1;

        Rg = UVQ_AddRange( 1 );
        if( !Rg )
        {
                UVQ_ERRF( "UVQConv: out of memory queueing %s\n", Path );
                return 0;
        }
        UVQ_SafeCopy( Rg->BaseName, sizeof(Rg->BaseName), BaseName );
        Rg->FirstTask = g_NumTasks;
        /* 2.2 used different prefixes on console vs log - keep both. */
        UVQ_SinkStd( &Rg->Sink,
                "UVQConv: %s (v%d%s, %d exports, index variant %d, name flags %d bytes%s%s)\n",
                Path, Pk->Ver & 0xffff, Pk->OldVer ? " old-style" : "", Pk->ExportCount,
                Pk->IndexVariant, Pk->NameFlagBytes,
                Pk->OldVer ? "" : ( Pk->FNameNum ? ", fname index+number" : ", fname index-only" ),
                Pk->OldVer ? "" : ( Pk->Placement ? ", objects after tables" : ", objects before tables" ) );
        UVQ_SinkLog( &Rg->Sink,
                "package %s (v%d%s, %d exports, index variant %d, name flags %d bytes%s%s)\n",
                Path, Pk->Ver & 0xffff, Pk->OldVer ? " old-style" : "", Pk->ExportCount,
                Pk->IndexVariant, Pk->NameFlagBytes,
                Pk->OldVer ? "" : ( Pk->FNameNum ? ", fname index+number" : ", fname index-only" ),
                Pk->OldVer ? "" : ( Pk->Placement ? ", objects after tables" : ", objects before tables" ) );

        /* Cross-package palettes resolve in the package's own directory
           first, then in the auto-detected game folders (the Unreal
           package namespace is flat across Textures\, System\, ...).
           2.2x: the conversion itself runs on the workers (Phase 2). */
        for( E=0; E<Pk->ExportCount; E++ )
        {
                const char* Cls = UVQ_ClassOfExport( *Pk, E );
                if( !Cls || strcmp( Cls, "Texture" ) != 0 )
                        continue;
                if( Pk->Exports[E].SerialSize <= 0 )
                        continue;
                if( UVQ_AddTask( BaseName, DirBuf, E ) )
                        Rg->NumTasks++;
        }

        Pk->Pending = Rg->NumTasks;
        /* The heavy data is no longer needed here: the workers reload
           the package on demand (2.2 held it until its own conversion
           ended - same total footprint, freed earlier).  Imports have
           not run yet in Phase 1, so RefCount is still 0 unless an
           earlier in-flight drain point... impossible: the drain runs
           after this scan.  RefCount > 0 here means the package was
           loaded earlier as a palette source and must stay. */
        UVQ_StoreLock();
        if( Pk->RefCount == 0 )
                g_Store.Release( *Pk );
        UVQ_StoreUnlock();
        return 1;
}

/*---------------------------------------------------------------------------------------
        main: UVQConv [RootDir]
        Scans RootDir for *.utx / *.u / *.unr / *.umx and writes one
        "<Package>.<Group...>.<Texture>.VQT" file per texture.  Output
        folder, in order of preference:
          1. <auto-detected game root>\System  (where CIFDrv.dll lives)
          2. the current directory
        The game root is found by walking up from the current directory
        and from the exe's own folder, looking for a folder that holds
        both "Textures" and "System".  A full UVQConv.log is written
        into the output folder either way.
---------------------------------------------------------------------------------------*/

int main( int argc, char** argv )
{
        const char* Root = NULL;
        char  RootBuf[UVQ_MAX_PATH];
        char  CwdBuf[UVQ_MAX_PATH];
        char  ExeDirBuf[UVQ_MAX_PATH];
        char  SysBuf[UVQ_MAX_PATH];
        char  LogPath[UVQ_MAX_PATH];
        FILE* Log;
        FScanStats Stats;
        int   Arg;
        int   AutoRoot = 0;
        int   R;
        int   Threads = 0;            /* 2.2x: 0 = one per logical CPU  */

        /* 2.3: /DIAG <file> - dump one package's anatomy and exit (before
           any scan/store/thread setup; prints to stdout). */
        if( argc >= 3
        &&  ( strcmp( argv[1], "/DIAG" ) == 0 || strcmp( argv[1], "/diag" ) == 0
           || strcmp( argv[1], "-diag" )  == 0 || strcmp( argv[1], "-DIAG" )  == 0 ) )
        {
                UVQ_DiagFile( argv[2] );
                return 0;
        }

        for( Arg=1; Arg<argc; Arg++ )
        {
                if( argv[Arg][0] == '-' && argv[Arg][1] == 't' )
                {
                        /* 2.2x: -tN worker threads. */
                        Threads = atoi( argv[Arg] + 2 );
                        if( Threads < 1 )
                                Threads = 1;
                        if( Threads > 64 )
                                Threads = 64;
                        continue;
                }
                if( argv[Arg][0] == '-' )
                {
                        printf( "UVQConv 2.9 - Unreal 1 / UT432 texture -> ATI Rage Pro VQ converter\n" );
                        printf( "        (Windows 10 multithreaded build - same .VQT output)\n" );
                        printf( "usage: UVQConv [-tN] [RootDir]   |   UVQConv /DIAG <package file>\n" );
                        printf( "  /DIAG prints one package's complete parse anatomy (summary,\n" );
                        printf( "  name-region walks, table trials, first objects) to stdout -\n" );
                        printf( "  the evidence needed to diagnose any remaining rejection.\n" );
                        printf( "usage: UVQConv [-tN] [RootDir]\n" );
                        printf( "  -tN   convert with N worker threads (default: one per\n" );
                        printf( "        logical CPU, max 64).\n" );
                        printf( "  scans RootDir (default: auto-detected game folder, else the\n" );
                        printf( "  current directory) for *.utx / *.u / *.unr / *.umx and writes\n" );
                        printf( "  one <Package>.<Group...>.<Texture>.VQT file per texture into\n" );
                        printf( "  the game's System folder (or the current directory when no\n" );
                        printf( "  game folder is found).  Details go to UVQConv.log there.\n" );
                        return 0;
                }
                Root = argv[Arg];
        }

        /* Where am I?  The CWD and the exe's own folder differ when the
           exe is launched from a shortcut with another working folder. */
        if( !UVQ_GetCwd( CwdBuf, sizeof(CwdBuf) ) )
                UVQ_SafeCopy( CwdBuf, sizeof(CwdBuf), "." );
        UVQ_GetExeDir( ExeDirBuf, sizeof(ExeDirBuf) );

        /* Auto-detect the game root (the folder holding Textures and
           System).  A bare run from the game's System folder therefore
           converts the whole game tree. */
        g_GameRoot[0] = 0;
        UVQ_DetectGameRoot( g_GameRoot, sizeof(g_GameRoot) );

        /* Scan root: an explicit argument wins.  Otherwise the game root
           when the CWD or the exe folder sits inside it, else the CWD. */
        if( !Root )
        {
                if( g_GameRoot[0]
                &&  ( UVQ_PathInside( g_GameRoot, CwdBuf )
                   || UVQ_PathInside( g_GameRoot, ExeDirBuf ) ) )
                {
                        UVQ_SafeCopy( RootBuf, sizeof(RootBuf), g_GameRoot );
                        AutoRoot = 1;
                }
                else
                        UVQ_SafeCopy( RootBuf, sizeof(RootBuf), CwdBuf );
                Root = RootBuf;
        }

        /* An explicit root that IS (or sits inside) a game tree fixes the
           game root too: "UVQConv F:\UNREALGOLD" from any directory must
           still write the .VQT files into F:\UNREALGOLD\System, where the
           driver loads them. */
        if( Root && !g_GameRoot[0] )
        {
                char Dir[UVQ_MAX_PATH];
                int  Up;
                UVQ_SafeCopy( Dir, sizeof(Dir), Root );
                for( Up=0; Up<8; Up++ )
                {
                        if( UVQ_IsGameRoot( Dir ) )
                        {
                                UVQ_SafeCopy( g_GameRoot, sizeof(g_GameRoot), Dir );
                                break;
                        }
                        if( !UVQ_ParentDir( Dir ) )
                                break;
                }
        }

        /* Output folder: the game System dir when we have a game root
           (that is where CIFDrv.dll looks for .VQT files), else the CWD. */
        if( g_GameRoot[0] )
        {
                UVQ_Fmt( SysBuf, sizeof(SysBuf), "%s%sSystem", g_GameRoot, UVQ_SLASH );
                if( UVQ_IsDir( SysBuf ) )
                        UVQ_SafeCopy( g_OutputDir, sizeof(g_OutputDir), SysBuf );
                else
                        UVQ_SafeCopy( g_OutputDir, sizeof(g_OutputDir), CwdBuf );
                /* Cross-package palette search: root, Textures, System. */
                UVQ_AddSearchDir( g_GameRoot );
                UVQ_Fmt( SysBuf, sizeof(SysBuf), "%s%sTextures", g_GameRoot, UVQ_SLASH );
                if( UVQ_IsDir( SysBuf ) )
                        UVQ_AddSearchDir( SysBuf );
                UVQ_Fmt( SysBuf, sizeof(SysBuf), "%s%sSystem", g_GameRoot, UVQ_SLASH );
                if( UVQ_IsDir( SysBuf ) )
                        UVQ_AddSearchDir( SysBuf );
        }
        else
                UVQ_SafeCopy( g_OutputDir, sizeof(g_OutputDir), CwdBuf );

        /* 2.2x: initialize the store lock before anything touches the
           store (the scan loads packages through it). */
#ifdef _WIN32
        InitializeCriticalSection( &g_StoreLock );
        InitializeCriticalSection( &g_LogLock );
#else
        {
                pthread_mutexattr_t LA;
                pthread_mutexattr_init( &LA );
                pthread_mutexattr_settype( &LA, PTHREAD_MUTEX_RECURSIVE );
                pthread_mutex_init( &g_StoreLock, &LA );
                pthread_mutexattr_destroy( &LA );
        }
#endif

        UVQ_Fmt( LogPath, sizeof(LogPath), "%s%sUVQConv.log", g_OutputDir, UVQ_SLASH );
        Log = fopen( LogPath, "w" );
        /* 2.3: every parser diagnostic mirrors into the log from here on. */
        g_LogMirror = Log;

        if( Threads <= 0 )
                Threads = UVQ_DefaultThreads();
        if( Threads > 64 )
                Threads = 64;
        printf( "UVQConv 2.9 - Unreal 1 / UT432 textures -> ATI Rage Pro CIF VQ (.VQT)  [multithreaded]\n" );
        printf( "  scanning  : %s%s\n", Root, AutoRoot ? " (auto-detected game folder)" : "" );
        printf( "  output    : %s\n", g_OutputDir );
        printf( "  game root : %s\n", g_GameRoot[0] ? g_GameRoot : "(none detected)" );
        printf( "  threads   : %d\n", Threads );
        printf( "  log       : %s\n", LogPath );
        if( Log )
        {
                fprintf( Log, "UVQConv 2.9 log (threads: %d)\n", Threads );
                fprintf( Log, "scanning  : %s%s\n", Root, AutoRoot ? " (auto-detected game folder)" : "" );
                fprintf( Log, "output    : %s\n", g_OutputDir );
                fprintf( Log, "game root : %s\n", g_GameRoot[0] ? g_GameRoot : "(none detected)" );
        }

        UVQ_ScanDir( Root, Log, &Stats, 0 );
        /* 2.2: engine-parity pass - the ini's own Paths patterns. */
        UVQ_ScanIniPaths( Log, &Stats, g_GameRoot[0] ? g_GameRoot : Root );

        /* 2.2x: convert the queued textures on the worker threads, then
           replay every captured line in serial scan order.  The log is
           therefore line-for-line the serial 2.2 log. */
        {
                time_t T0 = time( NULL );
                UVQ_ConvertAll( Threads, 1 );
                UVQ_DrainAll( Log, &Stats );
                printf( "UVQConv: conversion pass took %d second(s) on %d thread(s)\n",
                        (int)( time( NULL ) - T0 ), Threads );
                if( Log )
                        fprintf( Log, "conversion pass: %d second(s), %d thread(s)\n",
                                 (int)( time( NULL ) - T0 ), Threads );
        }

        printf( "UVQConv done: %d texture(s) converted, %d skipped, "
                "%d package(s) failed\n",
                Stats.Converted, Stats.Skipped, Stats.PackagesFailed );
        for( R=0; R<UVQ_NUM_REASONS; R++ )
        {
                if( Stats.Reasons[R] > 0 && R != UVQ_R_CONVERTED )
                        printf( "  skipped (%s): %d\n", UVQ_ReasonText( R ), Stats.Reasons[R] );
        }
        if( Log )
        {
                fprintf( Log, "done: %d texture(s) converted, %d skipped, %d package(s) failed\n",
                         Stats.Converted, Stats.Skipped, Stats.PackagesFailed );
                for( R=0; R<UVQ_NUM_REASONS; R++ )
                {
                        if( Stats.Reasons[R] > 0 && R != UVQ_R_CONVERTED )
                                fprintf( Log, "skipped (%s): %d\n", UVQ_ReasonText( R ), Stats.Reasons[R] );
                }
        }
        /* 2.3: the mirror dies with the log file. */
        g_LogMirror = NULL;
        if( Stats.PackagesOK + Stats.PackagesFailed == 0 )
        {
                printf( "\n  No Unreal package files (*.utx/*.u/*.unr/*.umx) found under\n" );
                printf( "  %s\n", Root );
                printf( "  Run UVQConv with the game root folder as the argument, e.g.:\n" );
                printf( "      UVQConv C:\\UNREALGOLD\n" );
                printf( "  (the root folder is the one that holds Textures, Maps, System.)\n" );
                if( Log )
                {
                        fprintf( Log, "\nNo Unreal package files found under %s.\n", Root );
                        fprintf( Log, "Run UVQConv with the game root folder as the argument,\n" );
                        fprintf( Log, "e.g.  UVQConv C:\\UNREALGOLD  (the folder that holds\n" );
                        fprintf( Log, "Textures, Maps, System).\n" );
                }
        }
        printf( "CIFDrv loads these by texture name at cache-miss time.\n" );
        if( Log )
        {
                fprintf( Log, "CIFDrv loads these by texture name at cache-miss time.\n" );
                fclose( Log );
        }
        if( Stats.Reasons[UVQ_R_WRITE] || Stats.Reasons[UVQ_R_OOM] ) return 2;
        return ( Stats.Converted > 0 ) ? 0 : 1;
}



