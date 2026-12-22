"""Exercise the installed converter with separate games and external packages."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

from palette import make


def game(root):
    (root / "System").mkdir(parents=True)
    (root / "Textures").mkdir()
    return root


def diagnostics(exe, root):
    package = root / "Shared.utx"
    package.write_bytes(make())
    result = run([exe, "/DIAG", package], cwd=root, capture_output=True)
    assert result.returncode == 0 and b"NAMES OK" in result.stdout, result.stdout
    for args in (["/DIAG"], ["/DIAG", "absent.utx"], ["-t0"], ["-tfoo"], [".", "."]):
        assert run([exe, *args], cwd=root, capture_output=True).returncode != 0
    assert list(root.iterdir()) == [package]


def check(exe, root):
    first = game(root / "First")
    target = game(root / "Second game")
    system = target / "System"
    (target / "Textures/Local.utx").write_bytes(make())
    result = run([exe, "-t1", "../Second game/Textures"], cwd=first, capture_output=True)
    assert result.returncode == 0, result.stdout
    assert (system / "Local.Group.Patch.VQT").is_file(), "Explicit game root ignored"
    assert not list((first / "System").iterdir()), "Unrelated installation changed"


def deus_ex(exe, root):
    target = game(root / "Deus Ex")
    system = target / "System"
    maps = target / "Maps"
    maps.mkdir()
    (maps / "00_Training.dx").write_bytes(make())
    (maps / "Ignored.dxt").write_bytes(make())
    extra = root / "Extra"
    extra.mkdir()
    (extra / "01_NYC_UNATCOIsland.DX").write_bytes(make())
    (system / "DeusEx.ini").write_bytes(
        b"[Core.System]\nPaths=..\\Maps\\*.dx\nPaths=..\\..\\Extra\\*.dx\n"
    )
    result = run([exe, "-t2", target], cwd=root, capture_output=True, check=True)
    assert b"Packages: 2 read, 0 failed" in result.stdout, result.stdout
    assert {p.name for p in system.glob("*.VQT")} == {
        "00_Training.Group.Patch.VQT", "01_NYC_UNATCOIsland.Group.Patch.VQT"
    }


def external(exe, root, ini):
    target = game(root / "Game")
    system = target / "System"
    for name in ("Extra", "More"):
        (root / name).mkdir()
        (root / name / (name + ".utx")).write_bytes(make())
    (system / ini).write_bytes(
        b"[Other]\nPaths=*.u\n\n[Core.System]\nPaths=..\\..\\Extra\\*.utx\n"
        b"\nPaths=..\\..\\More\\*.utx"
    )
    result = run([exe, "-t2", target], cwd=root, capture_output=True)
    assert result.returncode == 0, result.stdout
    assert {p.name for p in system.glob("*.VQT")} == {
        "Extra.Group.Patch.VQT", "More.Group.Patch.VQT"
    }


for arch in ("x86", "x64"):
    exe = Path("UVQConv-" + arch + ".exe").resolve()
    for fn, args in [(check, ()), (deus_ex, ()), (diagnostics, ()), (external, ("Unreal.ini",)),
                     (external, ("UnrealTournament.ini",))]:
        with TemporaryDirectory() as tmp:
            fn(exe, Path(tmp), *args)
    print(arch, "game selection and INI paths passed")
