"""No game or VM session. Inspect a staged Windows package."""
import ctypes as c
from pathlib import Path
import json, os, hashlib, zipfile
import sys
stage = Path(sys.argv[1]).resolve()
archive, = stage.glob("*.zip")
root = stage.parent / "windows-x64"
root.mkdir()
with zipfile.ZipFile(archive) as z:
    z.extractall(root)
manifest=json.loads((root/'core.json').read_bytes())
with zipfile.ZipFile(archive) as z:
    assert sorted(z.namelist())==sorted(['core.json']+[i['path'] for i in manifest['files']])
    assert all(z.read(n)==(root/n).read_bytes() for n in z.namelist())
for item in manifest['files']:
    assert hashlib.sha256((root/item['path']).read_bytes()).hexdigest()==item['sha256']
class B(c.Structure):
    _fields_=[('data',c.c_void_p),('size',c.c_size_t)]
    def read(self):return c.string_at(self.data,self.size).decode()
class Api(c.Structure):
    _fields_=[('size',c.c_uint),('version',c.c_uint),('layout',c.c_uint64)]+[
        (k,c.c_void_p) for k in 'describe open input state cancel close extension'.split()]
class Descriptor(c.Structure):
    _fields_=[('header',c.c_uint64),('family',B),('plugin',B),('version',B),('behavior',c.c_void_p),('rest',c.c_uint64*64)]
P=c.c_void_p
with os.add_dll_directory(str(root)):
    dll=c.CDLL(str(root/manifest['library']))
ptr=c.POINTER(Api)()
assert dll.shinki_emu_query(3,c.byref(ptr))!=0 and not ptr
assert dll.shinki_emu_query(4,c.byref(ptr))==0 and ptr
a=ptr.contents
assert (a.size,a.version,a.layout)==(c.sizeof(Api),4,0x53484b4900040002)
d=Descriptor()
assert c.CFUNCTYPE(c.c_int,P,P)(a.describe)(c.byref(d),None)==0
assert manifest['runtime']['implementations']==[dict(plugin_id=d.plugin.read(),family_id=d.family.read())]
assert d.version.read() == json.loads(Path(".shinki/web/web.json").read_bytes())["version"]
behavior = c.CFUNCTYPE(c.c_int, B, c.c_uint)(d.behavior)
for key, version, expected in [(b'shinki.emu.cpu_surface', 1, 0),
                               (b'shinki.emu.caption_output', 1, 0),
                               (b'shinki.emu.caption_output', 2, 11),
                               (b'shinki.emu.text_hook', 1, 1)]:
    raw = c.create_string_buffer(key)
    assert behavior(B(c.addressof(raw), len(key)), version) == expected
ext=c.CFUNCTYPE(c.c_int,B,c.c_uint,P)(a.extension)
def lookup(name,v,rc):
    raw=c.create_string_buffer(name)
    result=P(1)
    assert ext(B(c.addressof(raw),len(name)),v,c.byref(result))==rc
    assert bool(result)==(rc==0)
    return result
for name in [b'shinki.emu.probe',b'shinki.emu.cpu_frame',b'shinki.emu.audio_output']:
    lookup(name,1,0)
    lookup(name,2,11)
lookup(b'bad key',1,2)
lookup(b'unknown',1,1)
probe=c.cast(lookup(b'shinki.emu.probe',1,0),c.POINTER(P))[1]
raw=c.create_string_buffer(str(root).encode())
assert c.CFUNCTYPE(c.c_int,B,P,P)(probe)(B(c.addressof(raw),len(raw.value)),c.create_string_buffer(128),None)==8
print(d.plugin.read(),d.family.read(),d.version.read(),hex(a.layout),'hashes, ABI, extensions, non-game rejection passed')
