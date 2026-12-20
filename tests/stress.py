from palette import make
from pathlib import Path
import tempfile, subprocess
for arch in ('x86','x64'):
    exe=Path('UVQConv-'+arch+'.exe').resolve()
    with tempfile.TemporaryDirectory(dir='.') as tmp:
        root=Path(tmp)
        blob=make()
        for i in range(520):
            (root/('Load%04d.utx'%i)).write_bytes(blob)
        p=subprocess.run([exe,'-t8','.'],cwd=root,capture_output=True)
        found=list(root.glob('*.VQT'))
        assert p.returncode==0 and len(found)==520,(p.returncode,len(found),p.stdout[-500:])
        expected=found[0].read_bytes()
        assert expected and all(f.read_bytes()==expected for f in found)
    with tempfile.TemporaryDirectory(dir='.') as tmp:
        root=Path(tmp)
        (root/'Blocked.utx').write_bytes(blob)
        (root/'Good.utx').write_bytes(blob)
        (root/'Blocked.Group.Patch.VQT').mkdir()
        p=subprocess.run([exe,'-t2','.'],cwd=root,capture_output=True)
        assert p.returncode==2 and b'could not write' in p.stdout+p.stderr,(p.returncode,p.stdout[-600:])
        assert (root/'Good.Group.Patch.VQT').read_bytes()==expected
    print(arch,'520 packages and blocked output passed')
