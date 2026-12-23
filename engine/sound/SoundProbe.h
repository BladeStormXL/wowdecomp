#ifndef ENGINE_SOUND_SOUNDPROBE_H
#define ENGINE_SOUND_SOUNDPROBE_H

// Checking the sound without ears. Everything here is asked through the environment and does nothing otherwise:
//   WOW_SOUND_OUTPUT     "null": mix and drop; "wav:<path>": mix into a WAV file. Either way no device is opened.
//   WOW_SOUND_TRACE      <path>: one line for each sound created, played, stopped and ended, with its time
//   WOW_SOUND_REPLAY     <path>: a list of sound commands with their times, played instead of the game asking
//   WOW_SOUND_AUDIT      <path>: a list of file names; each is decoded whole and described in WOW_SOUND_AUDIT_OUT,
//                        then the program ends

#include <string>

namespace SoundProbe {

enum class OutputChoice {
    Device,
    Null,
    File,
};

OutputChoice Output(std::string& filePath);
void Trace(const char* format, ...) __attribute__((format(printf, 1, 2)));
// Once a frame, when the sound runs.
void Poll();

}

#endif
