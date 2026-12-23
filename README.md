# wowdecomp

A C++ decompilation of the World of Warcraft 3.3.5a client (`Wow.exe`, build 12340, June 2010).

Join the discord for other clients and to show off some cool stuff you build.

https://discord.gg/DsZMGUD8aT

Every function is reconstructed from the original binary and keeps the address it came from in an
`// OFFSET:` tag, so each one can be compared against the original. The source tree follows the layout
of the original client (`Engine/Source/<Module>`, `WoW/Source/<Module>`, original file names).

x64 is the only target built today. The Win32 sources stay in the tree, but have no llvm-mingw build yet. The renderer
is not the original's: Direct3D 9 and OpenGL are replaced by Vulkan (`Engine/Source/Gx/CGxDeviceVulkan`).

## Progress

The percentages below measure how much of the original binary has a counterpart in this source tree. They do
**not** say how much of the game works, and the missing part is not missing gameplay: the client builds into a
complete executable and the game is 100% playable. Bugs could still be hiding, though; a ported function can behave differently
from the original.

Measured against the 12340 binary on 2026-10-15. A function counts as ported when its address is
tagged in the source.

| | Ported | Total | Share of the original |
|---|---:|---:|---:|
| Functions | 24,515 | 27,157 | 90.3% |
| Code bytes | 5,270,186 | 5,656,573 | 93.2% |

The total leaves out 658 functions that IDA identifies as compiler library code and 132 import thunks.
Most of the untagged remainder is code the build gets elsewhere: compiler-generated code (static
initializers, template instances) that our compiler emits on its own, C runtime helpers, and third-party
libraries that are linked from their upstream sources instead of being decompiled (FreeType, zlib, PCRE,
parts of FMOD Ex).

## Requirements

- Windows 10 or 11
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) (clang for mingw-w64, UCRT, x86_64), in
  `%LOCALAPPDATA%\Programs\llvm-mingw`, or anywhere with `LLVM_MINGW_ROOT` naming its folder
- [Ninja](https://ninja-build.org/) on `PATH` or in `%LOCALAPPDATA%\Programs\ninja`, and CMake 3.21 or newer
- The [Vulkan SDK](https://vulkan.lunarg.com/), whose DXC compiles the client's own shaders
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
| `WOWDECOMP_DISABLE_SIGNATURE_CHECKS` | `OFF` | Skip the MPQ file and `.toc.sig` signature checks, so modified game data and interface files load |
| `WOWCLIENT_CRASH_LOG` | `ON` | Build `WowClient` with the crash logger |
| `WOWCLIENT_OUTPUT_OVERRIDE` | empty | Name the `WowClient` executable something other than `WowClient64` |

## Running

The client draws with Vulkan: it needs a GPU and a driver with Vulkan 1.3.

1. Copy the `Data` folder of your 3.3.5a client into `bin/Win/`, so you have `bin/Win/Data/`.
2. Point `Data/<locale>/realmlist.wtf` at the server you want to connect to.
3. Start `bin/Win/WowClient64.exe` (or `Wow64.exe`).

### WowEdit project assets

Set `DataPath` and `ProjectPath` in `bin/Win/WowEdit.ini`. The project folder holds loose files
in the client's layout (`World\Maps\...`). WowEdit and the tool-enabled client (which reads the
same `WowEdit.ini` beside its executable) read them above the client MPQs, so a loose file
overrides the MPQ copy and removing it restores the MPQ version.

**Save Area Edits** writes each edited tile as a loose ADT in the project folder: the project's
own copy when it has one, otherwise the client's copy with the edits applied. WowEdit writes every
tile to a staging file first and replaces the targets only once all of them are written. The
loaded tiles take the saved IDs in memory, and the watcher skips the files Save wrote, so nothing
is read again. Area edits from older builds (`WowEdit.ini.map-*.areas`) open as
unsaved edits; once saved, the file is renamed to `*.areas.imported`.

**Automatically reload changed project files** is on by default (`LiveReload=1`). Turn it off
to stop watching the project folder; **Project → Reload Assets** still refreshes by hand.

Use **Project → Reload Assets** after placing a new patch MPQ or a previously missing optional
archive in the client Data folder. For external edits to an already mounted MPQ, close WowEdit
first. Storm holds the archive open with read sharing only.

## Layout

| Path | Contents |
|---|---|
| `Engine/Source/` | Engine modules: Storm, Gx (Vulkan 1.3), Model2, Frame/FrameXML UI, SoundEngine, Lua, ... |
| `WoW/Source/` | Game modules: objects, world rendering, UI, networking, database, glue screens |
| `WoW/Common/` | Code shared by the game modules |
| `ThirdParty/` | Libraries linked from their upstream sources |
| `Tools/WowClient/` | The `WowClient` executable target |
| `Tools/XvidDecoder/` | x64 movie decoder that replaces the original 32-bit `DivxDecoder.dll` |

## Special thanks

- [binana](https://github.com/thunderbrewhq/binana)
- [thunderbrew](https://github.com/thunderbrewhq/thunderbrew)
- [whoa](https://github.com/whoahq/whoa)
- TOMRUS, for the initial IDB
- Everyone who has reported bugs so far
- The WoW modding community
