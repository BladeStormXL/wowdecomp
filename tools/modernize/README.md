# modernize

One command that makes the mechanical changes of `engine`, `game` and `tools`, with a fixed result: run a second time,
it changes nothing, and two copies of the same tree come out with the same bytes. The compiled code stays as it is.

```
tools/modernize/modernize.sh [--steps <list>] [--build <dir>]... [--jobs <n>] [--root <dir>] [--force]
```

It needs `git`, `luajit` and, for the `tidy` and `format` steps, `clang-tidy` and `clang-format` on the `PATH` (or
`LUAJIT`, `CLANG_TIDY`, `CLANG_FORMAT`). It works on the tracked files of `engine`, `game` and `tools` and on the CMake
files, so it does not hold a list of files. Third-party code, generated files, assembler, shaders and C files are not
touched. Each file keeps its line ends and its encoding.

## Steps

`--steps` takes a list separated by commas. The steps always run in the order below. The default is the first four.

| Step | What it does | Lists |
| --- | --- | --- |
| `comments` | Removes the comments that give addresses (`// OFFSET`, `// VERIFY`, `// STATIC`, `// INLINED`, `// TOOL`), the marks before members (`/* 0004 */`) and the comments that only quote the assertion text of another build (`// 3.0: "..."`). A comment that says more stays whole and is counted in the output, for a look by hand. | `comment-marks.lua` |
| `win32` | Removes the files of `win32` folders, the preprocessor branches for 32-bit Windows and the CMake lines for both. A `win64` folder keeps its name. | `arch-macros.txt` |
| `pragma-once` | Replaces the include guard of a header by `#pragma once`. The C headers keep their guard. | `public-headers.txt` |
| `tidy` | Applies the clang-tidy fixes `override`, `nullptr`, `using`, `= default`, `true` and `false`, C++ names of C headers. The C headers are left alone, and so are the fixes that change the compiled code. | `clang-tidy.yaml`, `tidy-skip.txt`, `public-headers.txt` |
| `format` | Runs clang-format with the style of this folder. Not in the default list. | `clang-format.yaml` |

The `format` step is kept for a later day: the style file follows the code as it is written, with the sorting of
includes off and the alignment of comments left alone, but clang-format still spreads the data tables over one line
for each value, and a second run changes a few files again.

`exclude.txt` names the files that no step changes. `public-headers.txt` names the C headers: those that other
programs include and those that C files of the tree include.

### The tidy step

It needs a build folder with the compile commands, built once so that the generated headers exist:

```
./build.sh --build build/tidy -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/tidy --target GxVulkanTest ShaderTranslatorTest
tools/modernize/modernize.sh --build build/tidy
```

clang-tidy runs once for each translation unit and only writes its fixes to a file. The fixes of all units are then
joined: each different fix is applied once, so the result does not depend on the order of the units or on the number
of processes. When two fixes touch the same text, the first one in the order of position and content is applied and
the units are read again for the other. The step stops, with nothing applied, when a unit does not compile.
`tidy-skip.txt` names the fixes that are never applied, with the reason.

clang-tidy sees the code of one configuration, so the fixes depend on the options of the build folder. The pass uses
the default options, as above; use them on a branch too, and the same version of clang-tidy. A folder built with
`-DWOWDECOMP_ASSERTIONS=ON` adds fixes inside assertions (`NULL` to `nullptr`), which change the text that an
assertion prints: that is a change of its own, not a part of the pass.

Before its first step the command checks its options, the programs it needs and the build folders, and it refuses a
tree with changes that are not committed unless `--force` is given. The tidy step applies nothing and ends with an
error when a unit does not compile, when clang-tidy ends with an error code or is stopped, or when the build folder
holds no unit of the tree. When `tidy` stops after other steps of the same run, the files of those steps are already
written: solve the cause, then run `git checkout -- .` and the command again, or the command with `--force`.

`--jobs` sets the number of processes; the default is half of the processors, 8 at most. With 8 processes the step
takes between one and three minutes for about 1,100 units; the three steps before it take a few seconds together.

## A branch that was open during the pass

Let `P` be the last commit before the pass and `T` the last commit of the pass. Once, on the branch:

```
git checkout <your branch>
git merge P                                   # the usual merge; solve its conflicts as on any other day
./build.sh --build build/tidy -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/tidy --target GxVulkanTest ShaderTranslatorTest
tools/modernize/modernize.sh --build build/tidy
git add -A engine game tools cmake CMakeLists.txt
git commit -m "Apply the mechanical pass"
git merge -s ours T                           # takes the pass as done, without a conflict
git diff T                                    # shows the work of the branch and nothing else
```

The branch then holds the command applied to "branch plus `P`", which is what a merge of the pass would have to give.
Build it once more before going on. This holds only for what the command changes: nothing else goes into the pass.

If `T` was merged in the usual way by mistake and the merge stopped on conflicts, `git merge --abort` brings the branch
back; then follow the recipe from its first line.

## Blame

The pass makes one commit for each step. After it, their full hashes go into `.git-blame-ignore-revs` at the root, one
a line with a comment above each, in a commit of its own (a commit cannot name itself):

```
git log --format='# %s%n%H' P..T >> .git-blame-ignore-revs
git config blame.ignoreRevsFile .git-blame-ignore-revs    # once in each clone
```

A branch adds the hash of its own "Apply the mechanical pass" commit in the same way after it is merged.
