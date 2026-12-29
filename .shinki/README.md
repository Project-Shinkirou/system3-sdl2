# System3-sdl2 local integration

Base [kichikuou/system3-sdl2](https://github.com/kichikuou/system3-sdl2) 2a2c6f836709345894d16ae1cca1caa0460de9e0 (1.9.0), ymfm 10c72f79bea3e0ab66af32d4295519aa17e6ea0. Historical local baseline used CoreKit c727bf162d479431254d859184dfad5d27778a6a, generated shinki_emu.h v4 layout 53484b4900040002. Manager source cac5153548799df73fe255dc852dc4f1f67525a4. Use ABI-v4.md and the header over the older v3 English page.

[Upstream confirmation](https://github.com/kichikuou/system3-sdl2/issues/39#issuecomment-8132768966) establishes GPL-2.0-or-later for the C++ engine. See [DISTRIBUTION.md](DISTRIBUTION.md) for the combined build, dependency notices and corresponding source requirements. No fonts, games, MDA banks or saves are distributed.

## Recognition and coverage

Manager 0.8.1 recognizes family alice-system123. The plugin is system3-sdl2. Require at least 256 bytes of ADISK.DAT and the exact upstream CRC32 table match, including BDISK.DAT on split profiles. The 67 CRC rows are release variants. Preserve game_compatibility.md caveats. A missing match does not identify System 3.5–3.9. Generic and modified disks without authoritative signatures remain outside automatic detection. Review formal producer and runtime records before listing a binary in the catalog.

branches.txt indexes upstream NACT dispatch and conditional statements by source line. Regenerate with python .shinki/coverage.py. This source index does not count semantics, implicit branches, resources or actual gameplay. No ADISK.DAT was found under E:\Games. No original, standalone, package, save or rendering comparisons were possible.

| Scope | Implementation | Limits |
| --- | --- | --- |
| System 1, 2, 3 | NACT::create and original sys1, sys2, sys3, Patton and Gakuen King branches | No rewrite. Upstream compatibility and unimplemented commands still apply |
| Graphics | Original AGS decoders, palette, scrolling, scanline and fade via SDL2 software renderer, RGBA8 frame leases | CPU only. Default 640x400 or 582x424, no GPU scene |
| Input | CoreKit physical/logical keys, mouse buttons, cursor, wheel, focus and pointer cancellation | Host maps touch. Standalone gamepad and platform menus remain outside plugin |
| Text | Original Shift_JIS/Unicode and system3.ini font selection, TTF, optional UTF-8 caption v1 | No translation writeback |
| Audio | Original MAKO FM via ymfm, PCM and playlist MP3/Ogg/WAV, conversion 44.1 kHz S16 to 48 kHz stereo f32, CoreKit audio_output | Interactive desktop builds can opt into original RtMidi. Default builds use only CoreKit audio and warn on MIDI fallback |
| Files | Read game relative data. Save ASLEEP, PSLEEP and skip data under host data/system3-sdl2/id or LOCALAPPDATA/ShinkiEMU/system3-sdl2/id, HOME/.local/share equivalent on Unix | ini cannot override save location. Same release ID shares a save namespace across installations |
| Worker | CoreKit session.cpp, bindings.js, portable.js, Asyncify fibers, synchronous bounded reads, save/ grant and 48 kHz audio feedback | See AUDIT.md for the private build status. Upstream standalone Web shell retained |
| Native platforms | Windows MSVC and Linux x86-64 SDL2 builds. Linux requires SDL2 and SDL2_ttf config packages and an installed or user-supplied Japanese font | Linux ABI v4 descriptor checked on Arch WSL. No macOS, iOS, Android, Switch, ARM or SDL3 plugin build evidence. Original standalone targets retained |

## CoreKit candidate check

Pull requests to shinki and manual checks use the pinned CoreKit
core-ci.yml in candidate-only mode. The Linux x86-64 job checks the
native ABI v4 descriptor and the dependency and license closure. It
does not stage a release, upload binaries, create tags or update a catalog.
Cargo version 0.0.0 identifies the unpublished build helper. The adapter
still reports its own 0.1.0 version. This is a private test identifier.
The upstream version is 1.9.0. A first external release would use
1.9.0-shinki-1 if sequence 1 is approved and remains unused. Bind the
reviewed attribution to the final commit with CoreKit before staging.
No sequence is allocated by this document.

On Ubuntu 24.04 install CMake, Ninja, GCC, Rust, Python 3, pax-utils,
python3-pyelftools, libsdl2-dev and libsdl2-ttf-dev.
Initialize the pinned deps/ymfm submodule. Point SHINKI_COREKIT at the CoreKit checkout pinned in
.github/workflows/core-ci.yml. From the repository root run

```sh
python3 .shinki/core-ci.py --target x86_64-unknown-linux-gnu --mode standalone --out .local/core-input
```

This generates cargo.jsonl plus the build and native-input reports.
The reusable workflow runs CoreKit closure verification after this step.
The previous packaging commands below document historical local checks.
Do not use them for publishing.

## Historical local builds from repository root

Initialize deps/ymfm. Put the pinned CoreKit checkout in .local/kit. Extract upstream CMake's SDL2 2.32.10 and SDL2_ttf 2.24.0 VC archives under .local/deps. Configure with cmake -S .shinki -B .local/build -A x64 and set CMAKE_PREFIX_PATH to the two extracted package roots. Build cmake --build .local/build --config Release -j2 while holding the shared workspace build lock. Run python .shinki/package.py from a clean commit and python .shinki/check.py. Use Manager headless with --audio-device nullaudiodevice and an isolated user profile for any future test.

Web cross build uses emcmake cmake -S .shinki -B .local/web followed by cmake --build .local/web -j1. Pass core.js and core_bg.wasm from that directory to Manager Platforms/Web/web.py package_core with .shinki/web.json. Check real Worker load and save reopen before distributing. The Linux candidate check does not authorize distribution.

## Initial Windows checkpoint (dafc5ff5, superseded font policy)

MSVC 19.52 x64 Release built with the workspace lock and -j2. The original compiled library is .local/build/Release/system3.dll. Packaging gives it the mandatory shinki_emu_ prefix. The artifact is .local/system3-sdl2.zip and the unpacked manifest is .local/windows-x64/core.json. Verify with .shinki/check.py.

The independent shinki-emu-headless run command with --audio-device nullaudiodevice reached DLL open and returned status 8 (NO_MATCH) for an empty directory. Manager 0.7.0 headless rejects the same directory before loading the plugin (SHINKI_EMU_GAME_ENGINE_UNRECOGNIZED). Manager 0.8.0 includes shared detection for alice-system123. No game, audio playback or rendered-frame claim. Private candidate only, no organization fork identity or release receipt.
