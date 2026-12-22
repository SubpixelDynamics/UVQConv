"""Exercise 227 exports, alternate package layouts and native texture formats."""
from pathlib import Path
from struct import pack, unpack_from
from subprocess import run
from tempfile import TemporaryDirectory

from palette import idx


def package(fmt, pixels, *, early=False, extended=False, masked=False,
            indexed=False, alpha=False, invalid_name=False, count=1, font=False):
    names = ['None', 'Core', 'Class', 'Texture', 'Palette', 'Patch', 'Engine',
             'Package', 'Colors', 'Format', 'bMasked', 'FootstepSound', 'bAlphaBlend']
    if font:
        names[4] = 'Font'
    if early:
        names.append('unused\x10')
    if invalid_name:
        names[5] = 'Patch\x10'
    nt = b''.join(idx(len(n)+1) + n.encode() + bytes(5) for n in names)
    it = b''.join(pack('<BBiB', *row) for row in [(1,7,0,6), (1,2,-1,3), (1,2,-1,4)])
    props = bytes([9,1,fmt,4,5,2])
    if masked:
        props += bytes([10,0xd3,0])
    if indexed:
        props += bytes([11,0x95,1]) + idx(-125)
    if alpha:
        props += bytes([12,0xd3,0])
    props += bytes([0,count])
    start = 64 if early else 64 + len(nt)
    raw = idx(len(pixels)) + pixels
    end = start + len(props) + 4 + len(raw)
    tex = props + pack('<i', end) + raw + pack('<iiBB',64,64,6,6)
    pal = bytes([0,2,0,0,0,255,255,0,0,255])
    et = b''
    for cls,name,pos,data in [(-2,5,start,tex), (-3,8,start+len(tex),pal)]:
        et += idx(cls) + bytes(1) + pack('<iBI',2 if font and name == 5 else 0,name,256 if extended else 0)
        if extended:
            et += pack('<I',0x330d)
        et += idx(len(data)) + idx(pos)
    no = 64 + (len(tex)+len(pal) if early else 0)
    io = 64 + len(nt) + len(tex) + len(pal)
    version = 69 | (227 << 16 if extended else 0)
    header = pack('<9I',0x9e2a83c1,version,1,len(names),no,2,io+len(it),3,io)
    header += bytes(16) + pack('<3I',1,2,len(names))
    return header + (tex+pal+nt if early else nt+tex+pal) + it + et


def convert(arch):
    exe = Path('UVQConv-'+arch+'.exe').resolve()
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        red = pack('<HHI',0xf800,0x001f,0) * 256
        opaque = (bytes([255])+bytes(7)+red[:8]) * 256
        mixed = (bytes([128])+bytes(7)+red[:8]) * 256
        # Alternate opaque red and transparent pixels in every row.
        bc1_mask = pack('<HHI',0,0xf800,0xdddddddd) * 256
        selectors = sum((i % 2) << (3*i) for i in range(16))
        bc3_mask = (bytes([255,0])+selectors.to_bytes(6,'little')+red[:8]) * 256
        cases = {
            'Extended': package(0,bytes([1])*4096,extended=True,indexed=True),
            'Early': package(0,bytes([1])*4096,early=True),
            'FontPage': package(3,red,font=True),
            'BC1': package(3,red),
            'BC3': package(7,opaque),
            'Runs': package(19,bytes([0,1])+bytes([0xc0])*64),
            'Bits': package(19,bytes([1,1])+bytes([255])*512),
            'Mask': package(19,bytes([1,1])+bytes([0x55])*512,masked=True),
            'MaskRuns': package(19,bytes([0,1])+bytes([129,1])*2048,masked=True),
            'MaskBC1': package(3,bc1_mask,masked=True),
            'MaskBC3': package(7,bc3_mask,masked=True),
            'BadCount': package(3,red,count=2),
            'Blend': package(7,mixed,alpha=True),
            'Partial': package(7,mixed),
            'Empty': package(0,b''),
            'BadRuns': package(19,bytes([0,1])+bytes([0xc0])*65),
            'Short': package(3,red[:-1]),
            'BadName': package(0,bytes([1])*4096,early=True,invalid_name=True),
        }
        for name, data in cases.items():
            ext = '.dx' if name == 'FontPage' else '.utx'
            (root/(name+ext)).write_bytes(data)
        result = run([exe,'-t4','.'],cwd=root,capture_output=True,check=True)
        out = {p.name.split('.')[0]:p.read_bytes() for p in root.glob('*.VQT')}
        masks = {'Mask','MaskRuns','MaskBC1','MaskBC3'}
        assert set(out)=={'Extended','Early','BC1','BC3','Runs','Bits'} | masks, result.stdout
        assert len({out[name] for name in masks}) == 1
        assert len({out[name] for name in out.keys()-masks}) == 1
        for name,data in out.items():
            expected = (0xf800,0,0xf800,0) if name in masks else (0xf800,)*4
            assert all(unpack_from('<4H',data,20+8*i)==expected for i in set(data[2068:3092]))
        assert b'font page kept at original quality): 1' in result.stdout
        assert b'10 converted, 2 intentionally excluded, 2 unsupported, 4 failed' in result.stdout
        bad = root/'Broken.utx'
        bad.write_bytes(cases['Extended'][:-4])
        diag = run([exe,'/DIAG',bad],cwd=root,capture_output=True)
        assert diag.returncode == 1, diag
        return out


assert convert('x86') == convert('x64')
print('Extended exports, native formats, exclusions and malformed records passed')
