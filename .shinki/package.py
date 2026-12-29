"""Local Windows staging only. Run at the producer repository root."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import zipfile

work = Path('.local')
sys.path.insert(0, str(work / 'kit/tools/core-ci'))
from core_runtime import validate_runtime, SCHEMA_V2

target = 'x86_64-pc-windows-msvc'
runtime = json.loads(Path('.shinki/runtime.json').read_text())
runtime['target'] = target
validate_runtime(runtime, target, {target})
commit = subprocess.check_output(['git','rev-parse','HEAD']).strip()
subprocess.run(['git','diff','--exit-code','HEAD'],check=True)
out = work / 'windows-x64'
out.mkdir(exist_ok=True)
sources = {
    'shinki_emu_system3_sdl2.dll': work/'build/Release/system3.dll',
    'dr_mp3.h': Path('deps/dr_libs/dr_mp3.h'),
    'stb_vorbis.h': Path('deps/stb/stb_vorbis.h'),
    'DISTRIBUTION.md': Path('.shinki/DISTRIBUTION.md'),
    'source.json': Path('.shinki/source.json'),
    'COPYING.txt': Path('COPYING.txt'),
    'ymfm-license.txt': Path('deps/ymfm/LICENSE'),
}
for name in ('CoreKit-GPL-3.0.txt', 'CoreKit-APACHE.txt', 'CoreKit-MIT.txt',
             'win-FTL.txt', 'win-harfbuzz.txt'):
    sources[name] = Path('.shinki/licenses')/name
for dep,version in [('SDL2','2.32.10'),('SDL2_ttf','2.24.0')]:
    root = work/'deps'/f'{dep}-{version}'
    sources[dep+'.dll'] = root/'lib/x64'/f'{dep}.dll'
    sources[dep+'-license.txt'] = root/'LICENSE.txt'
contents = {(k if k.endswith('.dll') else 'licenses/'+k): v.read_bytes() for k,v in sources.items()}
font = Path("resources/fonts/MTLc3m.ttf").read_bytes()
if any(font in data for data in contents.values()):
    raise ValueError("Stale embedded font. Rebuild the private adapter before staging.")
contents['source-commit.txt'] = commit
manifest = dict(schema=SCHEMA_V2,plugin_id='system3-sdl2',version='1.9.0-shinki-1',
                library='shinki_emu_system3_sdl2.dll',abi='shinki.emu.native.c.v4',runtime=runtime,
                files=[dict(path=k,sha256=hashlib.sha256(v).hexdigest())
                       for k,v in sorted(contents.items())])
contents['core.json'] = json.dumps(manifest,indent=2).encode()
with zipfile.ZipFile(work/'system3-sdl2.zip','w',zipfile.ZIP_DEFLATED) as z:
    for name,data in contents.items():
        (out/name).parent.mkdir(parents=True, exist_ok=True)
        (out/name).write_bytes(data)
        z.writestr(zipfile.ZipInfo(name),data,compress_type=zipfile.ZIP_DEFLATED)
print(commit.decode(),hashlib.sha256((work/'system3-sdl2.zip').read_bytes()).hexdigest())
