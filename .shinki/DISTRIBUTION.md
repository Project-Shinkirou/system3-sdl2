# System3-sdl2 distribution record

Upstream C++ engine SPDX-License-Identifier: GPL-2.0-or-later

[kichikuou confirmed the grant and dependency notice requirement](https://github.com/kichikuou/system3-sdl2/issues/39#issuecomment-8132768966).
COPYING.txt is the original GPL v2 text. This clarification covers the engine.
It does not change the separate GPL-2.0-only Rust build helper or any third-party grant.

The ShinkiEMU fork modifies host I/O, input, audio, captions, fonts and session
integration. See the dated changes from upstream v1.9.0
(2a2c6f836709345894d16ae1cca1caa0460de9e0) to the build revision in
https://github.com/Project-Shinkirou/system3-sdl2 on shinki.
Use GPL v3 for distribution of the combined build. The Web bridge includes
GPL-3.0-only SDK session.cpp, bindings.js and portable.js. Native uses the
Apache-2.0 ABI headers. Retain the original MIT and Apache notices.
The engine remains available under GPL-2.0-or-later separately.

## Inputs and notices

* https://github.com/Project-Shinkirou/ShinkiEMU-CoreKit at
  df6b96652c9a7f23f2545df878a3d6420396ad05 supplies the ABI and browser SDK.
* https://github.com/aaronsgiles/ymfm at 10c72f79bea3e0ab66af32d4295519aa17e6ea0f
  carries BSD-3-Clause. The bundled dr_mp3.h (including minimp3) and
  stb_vorbis.h retain their complete license alternatives in the headers.
* Windows uses libsdl-org/SDL release-2.32.10 and libsdl-org/SDL_ttf
  release-2.24.0 VC x64 development packages (Zlib). The latter source
  pins libsdl-org/freetype 12c5e620858bd503731091e9371d06c0a3e7c967
  and libsdl-org/harfbuzz e18e66409d0136cc8f8b05aac791f84314520676.
  Include their FTL and HarfBuzz notices even when linked statically.
* Web uses emscripten-core/emscripten 6.0.6. Preserve the SDK and musl
  notices and LLVM runtime notices with exceptions. Match tools/ports
  recipes and checksums for SDL 2.32.10, SDL_ttf 2.20.2, FreeType 2.13.3,
  HarfBuzz 3.2.0 and zlib 1.3.2. Repository names here refer to GitHub.
* Windows (2.13.2). Portions of this software are copyright © 2023 The FreeType Project
  (www.freetype.org). All rights reserved.
* Web (2.13.3). Portions of this software are copyright © 2024 The FreeType Project
  (www.freetype.org). All rights reserved.
* Linux must retain the resolved runtime closure and distribution package
  copyright files. Record exact source package versions and patches.
  Optional external MIDI builds need a separate RtMidi dependency review.

## Binary distribution gate

For each binary, provide equivalent access at the same download location
to its complete machine-readable corresponding source. Record SHA-256
digests, target and full revision. Use source-commit.txt in local ZIPs or
the release identity's adapter commit. Export that exact fork revision's
engine and adapter sources, build and installation scripts, generated
header inputs, the actual ymfm checkout, pinned CoreKit sources, and
applicable linked dependency sources, patches, build flags and lockfiles.
Include modification dates and all original notices. Verify an offline
rebuild and inspect the final dependency closure before publishing.
A GitHub auto-archive omits submodule contents. Links alone are insufficient.
Keep MTLc3m.ttf, games, MDA data, saves and user fonts out of both archives.
Supply fonts separately through user configuration or the host.
