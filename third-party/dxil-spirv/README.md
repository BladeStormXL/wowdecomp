# dxil-spirv

Translates Direct3D 12 programs (DXIL) to SPIR-V. From https://github.com/HansKristian-Work/dxil-spirv, commit
`5544e4080ad9d13863be6c2809b627a183d99c6e` (2026-12-11, interface version 2.80.0). Used by
the library `ModernPrograms`, through the C interface `dxil_spirv_c.h` only.

## Licences

| Part | Folder | Licence |
| --- | --- | --- |
| dxil-spirv, with its reader of LLVM bitcode (`bc/`) | this folder | MIT, `LICENSE.MIT` |
| bc-decoder, from RenderDoc | `third_party/bc-decoder` | MIT, in the head of each file |
| the SPIR-V builder of glslang | `third_party/glslang-spirv` | BSD, 3 clauses, in the head of each file |
| SPIRV-Headers, commit `f6f78c717057ac7f5f3ea021f3f962aaf9d4da7e` | `third_party/spirv-headers` | MIT, `third_party/spirv-headers/LICENSE` |

It has its own copy of SPIRV-Headers: it includes `spirv.hpp` of this revision, and what calls it may use `spirv.hpp11`
of another.

## What is here

The files of the upstream targets `dxil-spirv-c-static`, `dxil-converter`, `spirv-module`, `llvm-bc`, `dxil-utils`,
`dxil-debug`, `bc-decoder` and `glslang-spirv-builder`, at their upstream places, unchanged but for the two changes told
below, and of SPIRV-Headers `spirv.hpp` and `GLSL.std.450.h`.

## What was left out

- `bc/module_dxbc_ir.cpp` and the whole `subprojects/dxbc-spirv`: the reader of Direct3D 11 bytecode. The caller gives
  the bitcode of a Direct3D 12 program to `dxil_spv_parse_dxil`, which never reaches it.
- The command line tools, `opcodes/opcodes.cpp` (in no upstream target), the tests, the reference outputs, the scripts,
  SPIRV-Tools, SPIRV-Cross, the other headers of SPIRV-Headers, and the upstream build files.

## What was added

- `CMakeLists.txt`: one target, `dxil-spirv`, warnings off, a section for each function so that a link drops what
  nothing calls. Upstream compiles without exceptions; here they are on. The code has no check for an allocation that
  fails: its containers and its `operator new` write through the null pointer. The functions the caller sets for the
  blocks throw `std::bad_alloc` instead of giving one, and the exception leaves through this code, which destroys its
  objects on the way. Compiled without exceptions, the same throw would cross it with nothing destroyed, and a link
  optimized across files may then drop the handler of the caller.
- `without-direct3d-11/module_dxbc_ir.cpp`: the two functions of the file left out that the rest still names
  (`parseDXBCIR`, `parseDXBCBinary`). They find nothing: `dxil_spv_parse_dxil_blob` on Direct3D 11 bytecode fails.

## What was changed

Two changes to upstream files, each line of them marked "Local change, not upstream". The thread allocator takes its
blocks from two functions the caller sets, `dxil_spv_set_thread_allocator_block_functions` (`dxil_spirv_c.h`,
`dxil_spirv_c.cpp`, `util/thread_local_allocator.hpp`, `util/thread_local_allocator.cpp`), in place of `malloc` and
`free`. The caller keeps these blocks by thread: many threads that each take them from the heap for every program wait
on each other. To carry over at each update.

A second one, marked the same way, in `dxil_spv_parse_dxil` (`dxil_spirv_c.cpp`): the blob it makes is freed when an
exception crosses it. These block functions throw when memory lacks (see `CMakeLists.txt`), and the blob is the one
object of the interface that is held by a plain pointer while code that allocates runs. The other functions that parse
(`dxil_spv_parse_dxil_blob`, `dxil_spv_parse_reflection_dxil_blob`) have the same pointer and were left as they are:
the caller does not call them.

## To update

Copy the same files from the new commit, look at the lists of the upstream `CMakeLists.txt`, `bc/CMakeLists.txt` and
`third_party/CMakeLists.txt` for files that came or went, and raise `VERSION` in
the `Translate.h` of `ModernPrograms` when the SPIR-V of a program changes.
