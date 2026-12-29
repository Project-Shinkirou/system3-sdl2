# Follow-up after dafc5ff5

## Rights and font handling

[Upstream confirmation](https://github.com/kichikuou/system3-sdl2/issues/39#issuecomment-8132768966) establishes GPL-2.0-or-later for the C++ engine. See [DISTRIBUTION.md](DISTRIBUTION.md) for the combined build, dependency notices and corresponding source requirements. No fonts, games, MDA banks or saves are distributed.

The upstream resources/fonts/MTLc3m.ttf SHA-256 is b9e87fd7e4e5112b7bcc8c3486c19a23379e4520b36b5c049ecfd40731556a51. The sfnt name records identify MotoyaLCedar 1.01, Copyright(C)2010 MOTOYA CO.,LTD., Apache License 2.0. Its adjacent notice lists the Android Open Source Project 2005–2008 and includes Apache 2.0. These records do not independently establish the complete provenance chain. Original src/win/resource.rc includes it as a font resource. The old candidate linked RCDATA 101 into the DLL and requested --embed-file in Emscripten. These were data resources read by SDL_ttf. [ASF compatibility guidance](https://www.apache.org/licenses/GPL-compatibility.html) raises GPLv2 concerns for combined works. No conclusion about aggregation or derivative status is necessary to remove both embedding steps.

The new adapter accepts the original system3.ini fontfile option scoped to game-relative paths. With no option it checks granted fonts/MTLc3m.ttf, MTLc3m.ttf, then the native data namespace system3-sdl2/fonts/MTLc3m.ttf. Windows also checks installed MS Gothic, Meiryo, Yu Gothic and Microsoft YaHei. Unix and Apple have installed-font fallbacks. Nothing copies these fonts to the package. Worker users must grant a font through the game tree. A missing font raises a session error. Preserve the upstream font and license together in the unmodified upstream history. No fork publication or rights clearance is claimed.

## MIDI and platform boundary

The desktop interactive CMake option SYSTEM3_EXTERNAL_MIDI=ON requires a separately available RtMidi package and an explicit nonnegative system3.ini mididevice. Use the original MAKO MIDI sequencer, reset, marks, loop and MDA code. The loader accepts legal user-provided mda/ resources through scoped reads. Never package MDA banks. No physical MIDI build is used for headless validation. Default builds report fallback to original YMFM via sys_warning. Retain standalone upstream MIDI support.

CoreKit c727bf16 has PCM audio_output but no hardware MIDI endpoint. For consistent VM output with null audio, browser and mobile, request optional host MIDI synthesis with reset, timestamped short messages and SysEx, explicit device/patch selection, rendered 48 kHz stereo blocks for the existing mixer, pause/cancel and a clock shared with PCM. Alternatively require a separately consented physical MIDI service for desktop only. Physical hardware cannot be inferred from the PCM callback. The original MIDI timing thread is unsuitable for a single-threaded Worker without scheduling adaptation.

Windows x64 uses the existing MSVC project and interactive MIDI is untested without RtMidi. Linux x86-64 has a separate candidate check. macOS has an untested SDL2 config-package path. Android upstream uses SDL3 and JNI. The candidate uses SDL2 and has no validated Android loader, asset integration or package. There is no tested iOS static registration, sandboxed storage path, framework or signing build. No Web, native mobile, or rendering acceptance follows from CMake configuration. No ADISK.DAT in E:/Games, no game or surrogate execution.

## Web build

Scoop Emscripten 6.0.6 ce75e06884093bcefb86a6b8fd56a5d62a4cc245 was outside PATH. An isolated EM_CONFIG, EM_CACHE, EM_PORTS, temp directory and Ninja configuration under .local keep the shared SDK intact. Run .shinki/web_check.py only on built artifacts from a clean commit. It invokes Manager package_core, checks stored ZIP members and hashes, checks font exclusion, and instantiates the real Manager core-loader in a Chrome module Worker with local intercepted files. It does not open a game or negotiate an output device.
