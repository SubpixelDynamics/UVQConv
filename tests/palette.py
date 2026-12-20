"""P8 texture packages, embedded and imported palettes, grouped names, multiple workers."""
from pathlib import Path
from struct import pack, unpack_from
import subprocess
import tempfile
import sys
def idx(n):
    sign=128 if n<0 else 0
    n=abs(n)
    b=[sign|(n&63)]
    n>>=6
    while n:
        b[-1]|=64 if len(b)==1 else 128
        b.append(n&127)
        n>>=7
    return bytes(b)

def make(old=False,external=False):
    names=['None','Core','Class','Texture','Palette','Patch','Engine','Package','Colors','Shared','PolyFlags','bMasked','Group']
    nt=b''.join((b'' if old else idx(len(n)+1))+n.encode()+bytes(5) for n in names)
    imports=[(1,7,0,6),(1,2,-1,3),(1,2,-1,4),(1,2,-1,7)]
    if external: imports.extend([(1,7,0,9),(6,4,-5,8)])
    it=b''.join(pack('<BBiB',*i) for i in imports)
    palette=bytes([0])+idx(256)+bytes([220,5,20,255,0,0,0,255,0,252,0,255,8,0,248,255])+bytes(252*4)
    pixels=(bytes([0,1])*32+bytes([2,3])*32)*32
    props=bytes([4,5])+idx(-6 if external else 2)+bytes([10,34])+pack('<I',2)+bytes([0,1])
    def texture(pos):
        raw=idx(len(pixels))+pixels
        end=pos+len(props)+4+len(raw)
        return props+(b'' if old else pack('<i',end))+raw+pack('<iiBB',64,64,6,6)
    def tables(start):
        entries=[(-2,3,5,texture(start)),(-3,0,8,b'' if external else palette),(-4,0,12,b'')]
        table=body=b''
        for cl,outer,name,buf in entries:
            table+=idx(cl)+bytes(1)+pack('<iBI',outer,name,0)+idx(len(buf))
            if buf: table+=idx(start+len(body))
            body+=buf
        return table,body
    no=44 if old else 64
    offset=no+len(nt)
    if old:
        et,body=tables(offset)
        io=offset+len(body)
        eo=io+len(it)
        tail=nt+body+it+et
    else:
        io=offset
        eo=io+len(it)
        pos=eo
        for _ in range(4):
            et,body=tables(pos)
            pos=eo+len(et)
        tail=nt+it+et+body
    return pack('<9I',0x9e2a83c1,61 if old else 68,0,len(names),no,3,eo,len(imports),io)+(bytes(8) if old else bytes(16)+pack('<3I',1,3,len(names)))+tail

def run(binary,threads):
    with tempfile.TemporaryDirectory(dir='.') as tmp:
        root=Path(tmp)
        (root/'Shared.utx').write_bytes(make())
        (root/'Legacy.utx').write_bytes(make(True))
        for i in range(12):
            (root/('Another%d.utx'%i)).write_bytes(make(external=True))
        p=subprocess.run([binary,'-t%d'%threads,'.'],cwd=root,capture_output=True)
        outputs=sorted(root.glob('*.VQT'))
        if p.returncode or len(outputs)!=14:
            print(p.stdout.decode(errors='replace')[-600:],p.stderr[:500])
            raise AssertionError((p.returncode,len(outputs)))
        assert (root/'Legacy.Group.Patch.VQT').is_file()
        result=outputs[0].read_bytes()
        assert all(f.read_bytes()==result for f in outputs)
        assert unpack_from('<I',result,12)[0]==0x1800f
        assert unpack_from('<4H',result,20+8*result[2068])==(0,0x20,0x7e0,0x81f)
        return result
if __name__=='__main__':
    paths=[Path(a).resolve() for a in sys.argv[1:]] or [Path('UVQConv-'+a+'.exe').resolve() for a in ['x86','x64']]
    results=[run(p,t) for p in paths for t in (1,8)]
    assert all(r==results[0] for r in results)
    print('P8 v61, v68 and shared-palette checks passed')
