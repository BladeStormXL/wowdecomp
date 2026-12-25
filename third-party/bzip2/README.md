# bzip2

The library of bzip2, version 1.0.8 (2019-07-13), from https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz, SHA-256
`ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269`. The archive was checked against the SHA-512 published
in the same folder. Licence: the one of bzip2, in the style of BSD, `LICENSE`.

Used for what an archive holds compressed with bzip2: the sectors of its files, their checksums and its own tables.

## What is here

The files the target `bzip2` builds and their two headers, unchanged.

## What was left out

The programs (`bzip2`, `bzip2recover`, the scripts), the tests and their samples, the manual and the upstream build files.
The upstream `README`, which the head of each file points to for its warning and its note on patents, is in the release.

## To update

Copy the same files from the new release, after a check of its SHA-512. The list of sources is `OBJS` in the upstream
`Makefile`; the target is in `third-party/CMakeLists.txt`. The bytes the compression gives may change from a version to
another: nothing in the client may depend on them, only on what they decompress to.
