# zlib

Deflate and inflate, version 1.4 (2026-11-04), from https://zlib.net/zlib-1.4.tar.gz, SHA-256
`02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584` as published on https://zlib.net/. Licence: zlib,
`LICENSE`. The upstream presentation is in `README`.

Used for the archives, the packets, the programs a player's files hold and the packs of translated programs.

## What is here

The files the targets `zlib` and `blast` build, at their upstream places, unchanged. `contrib/blast` (version 1.3, same
licence) reads the data of old archives compressed by the PKWARE library. `gzguts.h` is here because `zutil.c` includes it.

## What was left out

- The gzip files (`gzlib.c`, `gzread.c`, `gzwrite.c`, `gzclose.c`) and `infback.c`: the client calls none of them. A call
  to one of their functions compiles, `zlib.h` still declares them, and does not link.
- The rest of `contrib`, the ports, the examples, the tests, the documents and the upstream build files.

## To update

Copy the same files from the new release, after a check of its SHA-256, and look at the list of sources of the upstream
`CMakeLists.txt` for files that came or went. The targets are in `third-party/CMakeLists.txt`. The bytes deflate gives may
change from a version to another: nothing in the client may depend on them, only on what they inflate to.
