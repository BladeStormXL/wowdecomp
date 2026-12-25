# wowdecomp

A C++ decompilation of the World of Warcraft 3.3.5a client (`Wow.exe`, build 12340, June 2010).

Join the discord for other clients and to show off some cool stuff you build.

https://discord.gg/DsZMGUD8aT

The functions were reconstructed from the original binary. The files keep their original names; the folders
group them by what they are for, see Layout.

x64 is the only target: the 32-bit sources are gone. Voice chat, the keyboard screens, the special mouse and the
knowledge base pages are gone too; their Lua functions answer as when the feature is off. The renderer is not the
original's: Direct3D 9 and OpenGL are replaced by Vulkan (`engine/graphics/device/vulkan`).

## Progress

The percentages below measure how much of the original binary has a counterpart in this source tree. They do
**not** say how much of the game works, and the missing part is not missing gameplay: the client builds into a
complete executable and the game is 100% playable. Bugs could still be hiding, though; a ported function can behave differently
from the original.

Measured against the 12340 binary on 2026-10-15. A function counted as ported when its address was
tagged in the source; almost all the tags are gone from the files.

| | Ported | Total | Share of the original |
|---|---:|---:|---:|
| Functions | 24,515 | 27,157 | 90.3% |
| Code bytes | 5,270,186 | 5,656,573 | 93.2% |

The total leaves out 658 functions that IDA identifies as compiler library code and 132 import thunks.
Most of the remainder is code the build gets elsewhere: compiler-generated code (static
initializers, template instances) that our compiler emits on its own, C runtime helpers, and third-party
libraries that are linked from their upstream sources instead of being decompiled (FreeType, zlib, PCRE). The
sound library of the original client is not here: the sound engine is our own, see Sound.

## Requirements

- Windows 10 or 11
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) (clang for mingw-w64, UCRT, x86_64), in
  `%LOCALAPPDATA%\Programs\llvm-mingw`, or anywhere with `LLVM_MINGW_ROOT` naming its folder
- [Ninja](https://ninja-build.org/) on `PATH` or in `%LOCALAPPDATA%\Programs\ninja`, and CMake 3.21 or newer
- The [Vulkan SDK](https://vulkan.lunarg.com/), whose DXC (1.9.2602 or later) compiles the client's own shaders
- Git for Windows, whose bash runs `build.sh`
- A World of Warcraft **3.3.5a (12340)** client. No game data is included in this repository.

## Building

From Git Bash:

```bash
git clone <this repository> wowdecomp
cd wowdecomp
./build.sh
```

`./build.sh --help` lists its options (configuration, clean build, extra CMake options, zip). The same by hand:

```bash
cmake -G Ninja -S . -B build/x64 -DCMAKE_BUILD_TYPE=Release --toolchain cmake/toolchain/llvm-mingw-x86_64.cmake
cmake --build build/x64 --target Wow WowClient
```

In-source builds are refused, so keep the build directory separate (`build/` above).

The client is written to `bin/Win/`:

| Target | Executable |
|---|---|
| `WowClient` | `WowClient64.exe` |
| `Wow` | `Wow64.exe` |

`WowClient` is the client with a crash logger: it opens a console window and writes
`WowClient_crash.log` when the client crashes. `Wow` is the same client without it. You can also turn the
logger off in `WowClient` with `-DWOWCLIENT_CRASH_LOG=OFF`.

### Options

| CMake option | Default | Effect |
|---|---|---|
| `WOWCLIENT_CRASH_LOG` | `ON` | Build `WowClient` with the crash logger |
| `WOWCLIENT_OUTPUT_OVERRIDE` | empty | Name the `WowClient` executable something other than `WowClient64` |
| `WOWDECOMP_THIN_LTO` | `ON` | Optimize across files and libraries at the link of a Release build. `OFF`: the frame takes longer, but a changed file links in a second instead of five |
| `WOWDECOMP_LTO_CACHE` | empty | Folder of the ThinLTO cache, which several build directories may share; also read from the environment variable of the same name. Empty: `lto-cache` in the build directory |
| `WOWDECOMP_PROFILING` | `OFF` | Build the client with [Tracy](https://github.com/wolfpld/tracy) zones, see Profiling |

## Profiling

`-DWOWDECOMP_PROFILING=ON` compiles the Tracy 0.15.1 client (`third-party/tracy`) into the game and turns the
`PROFILE_*` macros of `engine/base/Profile.h` into timing zones. Without the option the macros expand to
nothing and Tracy is not built. Use a build directory of its own, and copy the executable away: both builds write to
`bin/Win/`.

```bash
./build.sh --build build/x64-profiling -DWOWDECOMP_PROFILING=ON
```

The zones follow one frame of the main thread: the scheduler's steps (update, timers, input, poll, queued events,
idle, paint), network messages, file callbacks, movement, UI update and render, Lua events and `OnUpdate` scripts,
world update, culling, terrain, buildings, liquids, models (animation, lighting, elements, sorts, draws by pass, shadows),
sound. Curves count the visible objects and units, the movers, the missiles and the elements of the models. The file, network, texture and animation threads carry their names.

The client records nothing until a capture connects, and it only listens on this machine (port 8086). Use the tools
of the same Tracy release: its profiler window, or its command line tools to record without one.

```bash
tracy-capture -o play.tracy -s 120 -f          # with the client running: records 120 seconds from now
tracy-csvexport play.tracy > zones.csv         # one line per zone: count, total, mean, min, max
```

A new zone is one line, `PROFILE_ZONE_N("Name");`, at the top of the scope to time. Keep them out of tight loops.

## Sound

The sound engine is in `engine/audio`: its own mixer for one to eight speakers, 3D placement, distance curve, limits,
effects and reverb, with
[miniaudio](https://github.com/mackron/miniaudio) 0.11.26 (public domain or MIT No Attribution, in
`third-party/miniaudio`) for the output device, the list of devices and the WAV, MP3, FLAC and Ogg Vorbis decoders.
`engine/audio/Audio.h` is the whole interface; `engine/audio/specification.md` says what the game asks of it and what
was measured. `engine/sound` is the layer the game talks to (handles, volume groups, fades, the cache of decoded
files). There is no voice chat capture or playback.

The sound can be checked without a sound device, through the environment:

| Variable | Effect |
|---|---|
| `WOW_SOUND_OUTPUT` | `null`: mix and drop; `wav:<path>`: mix into a WAV file; `devices:<path>`: the output devices are the names in that file, one a line, read again twice a second, and such a device drops the sound. No real device is opened |
| `WOW_SOUND_CHANNELS` | 1 to 8: the output channels of `null` and `wav:`; two without it |
| `WOW_SOUND_TRACE` | `<path>`: one line for each sound created, played, stopped and ended, with its time |
| `WOW_SOUND_REPLAY` | `<path>`: a list of sound commands with their times (format in `engine/sound/SoundProbe.cpp`) |
| `WOW_SOUND_AUDIT`, `WOW_SOUND_AUDIT_OUT` | a list of file names; each is decoded whole and described in the output file, then the client ends |

`AudioTest` (`cmake --build <build dir> --target AudioTest`) checks the engine alone: without arguments its own
checks, `bench [channels]` the mixing time, `scene [channels]` one number for the output of a fixed scene,
`decode <files>` the decoders, `compare <a.wav> <b.wav>` two recordings, `levels <a.wav>` each channel of one,
`starve <queue ms> <0|1> <seconds>` the frames a stand-in device lacks on two busy processors.

## Running

The client draws with Vulkan: it needs a GPU and a driver with Vulkan 1.3.

1. Copy the `Data` folder of your 3.3.5a client into `bin/Win/`, so you have `bin/Win/Data/`.
2. Point `Data/<locale>/realmlist.wtf` at the server you want to connect to.
3. Start `bin/Win/WowClient64.exe` (or `Wow64.exe`).

## Layout

| Path | Contents |
|---|---|
| `engine/` | The engine, one folder a part: `base`, `memory`, `math`, `platform`, `storm`, `blizzard-core` (files, MPQ archives, threads), `event`, `console`, `services`, `models` (M2), `audio`, `sound` |
| `engine/graphics/` | The Gx device and its Vulkan back end (`device/`), fonts, images, textures, particles, post effects, screen layers |
| `engine/ui/` | Frames, regions, widgets, animations, FrameScript (`script`), FrameXML (`xml`) |
| `game/app/` | Start-up, the client loop, hardware detection, the loading screen, the console, `WinMain` |
| `game/data/` | DBC records and tables, the caches of server queries, names |
| `game/entities/` | Objects, units, players, items, game objects, movement, vehicles, their effects, the object manager |
| `game/network/` | Connection, login, Battle.net, downloads, Warden |
| `game/sound/`, `game/spells/` | Game sounds; spells, casts and their visuals |
| `game/ui/` | One folder a topic: `chat`, `quests`, `group`, `trade`, `map`, `character`, `action-bars`, `login`, ... |
| `game/world/` | The map, terrain, buildings, doodads, liquid, weather, lighting, shadows, visibility, queries, cameras, time |
| `third-party/` | Libraries linked from their upstream sources |
| `tools/` | `wow-client` (the `WowClient` executable target), `xvid-decoder` (x64 movie decoder that replaces the original 32-bit `DivxDecoder.dll`), `render-bench` and four test programs |
| `resources/`, `cmake/` | The executables' icon; the toolchain file and the build's scripts |

The CMake libraries keep the names of the original client's modules (`Storm`, `Gx`, `WorldClient`, ...) and do not
follow the folders one to one: the `CMakeLists.txt` of each engine library and `game/CMakeLists.txt` say which
folders and files a library takes.

## Special thanks

- [binana](https://github.com/thunderbrewhq/binana)
- [thunderbrew](https://github.com/thunderbrewhq/thunderbrew)
- [whoa](https://github.com/whoahq/whoa)
- TOMRUS, for the initial IDB
- Everyone who has reported bugs so far
- The WoW modding community
