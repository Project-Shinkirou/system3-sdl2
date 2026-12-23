from pathlib import Path
import re, sys
module, bridge = map(Path, sys.argv[1:])
body, n = re.subn(r'export\s+default\s+createCore\s*;', '', module.read_text(encoding='utf8'),count=1)
if not n:
    raise ValueError('Unexpected Emscripten default export')
module.with_name("core_bg.wasm").write_bytes(module.with_suffix(".wasm").read_bytes())
module.with_name("core.js").write_text('\n'.join([body,*( (bridge / f).read_text(encoding='utf8') for f in ['bindings.js','portable.js'])]),encoding='utf8')
