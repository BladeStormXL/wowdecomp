# miniaudio

- Version: 0.11.26
- Origin: https://github.com/mackron/miniaudio, tag `0.11.26` (archive sha256
  `838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600`)
- Licence: public domain (Unlicense) or MIT No Attribution, see `LICENSE`
- Files taken: `miniaudio.h`, `LICENSE`, and `extras/stb_vorbis.c` (stb_vorbis 1.22, public domain or MIT, licence at
  the end of the file). Nothing is changed in them.

`miniaudio_build.c` is ours: it compiles the library once, with the parts the client uses (devices, device list,
decoders for WAV, MP3, FLAC and Ogg Vorbis). The engine, node graph, resource manager, encoders and generators of
miniaudio are left out. Only `engine/audio` includes `miniaudio.h`.
