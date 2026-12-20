"""Generate small v68 and v69 packages with one RGB16 texture."""
from hashlib import sha256
from pathlib import Path
from struct import pack,unpack_from
from subprocess import run
from tempfile import TemporaryDirectory
def index(v):
    assert 0<=v<8192
    return bytes([v]) if v<64 else bytes([64|(v&63),v>>6])
names=['None','Core','Class','Texture','Format','Patch','Engine','Package']
nt=b''.join(index(len(n)+1)+n.encode()+bytes(5) for n in names)
imports=pack('<BBiB',1,7,0,6)+pack('<BBiB',1,2,-1,3)
io=64+len(nt)
eo=io+len(imports)
offset=eo+15
pixels=b''.join(pack('<H',0x400+(y//2)*32+x//2) for y in range(64) for x in range(64))
obj=bytes([4,1,2,0,1])+pack('<i',offset+12+len(pixels))+bytes([64,128,1])+pixels+pack('<iiBB',64,64,6,6)
exports=pack('<BBiBI',130,0,0,5,0)+bytes([64|(len(obj)&63),128|((len(obj)>>6)&127),1])+index(offset)
offset+=1
obj=obj[:5]+pack('<i',offset+12+len(pixels))+obj[9:]
exports=exports[:-2]+index(offset)
header=pack('<9I',0x9e2a83c1,68,0,len(names),64,1,eo,2,io)+bytes(16)+pack('<3I',1,1,len(names))
data=header+nt+imports+exports
assert len(data)==offset
outputs=[]
for arch in ['x86','x64']:
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        (root/'Synthetic.utx').write_bytes(data+obj)
        out=root/'Synthetic.Patch.VQT'
        run([str(Path('UVQConv-'+arch+'.exe').resolve()),'-t2','.'],cwd=root,check=True)
        v=out.read_bytes()
        assert unpack_from('<4sIIII',v)==(b'1tqv',64,64,0x800f,0)
        assert len(v)==2068+1024+256+64+16
        black=sum(unpack_from('<H',v,20+8*i)[0]==0 for i in v[2068:3092])
        print(arch,'black blocks',black)
        assert not black
        outputs.append(v)
        # CIFDrv uses the v68 output as tests/Synthetic.Patch.VQT.
        assert sha256(v).hexdigest() == 'e806ba915408979e58f62cc707e939effccad3749c5f99453f9d4fd48e83b870'
        # UT432 uses the same summary layout with package version 69.
        (root/'Synthetic.utx').unlink()
        (root/'Tournament.utx').write_bytes(data[:4]+pack('<I',69)+data[8:]+obj)
        ut=root/'Tournament.Patch.VQT'
        run([str(Path('UVQConv-'+arch+'.exe').resolve()),'-t2','.'],cwd=root,check=True)
        assert ut.read_bytes()==v
        print(arch, 'v69 matches v68')
assert outputs[0]==outputs[1]
print('VQT identical on both architectures')
