#pragma once

#include <cstdio>

inline int g_failures;
inline int g_checks;

#define CHECK(condition) do { g_checks++; if (!(condition)) { g_failures++; printf("  FAIL %s line %d: %s\n", __FILE_NAME__, __LINE__, #condition); fflush(stdout); } } while (0)

inline void Case(const char* name) {
    printf("%s\n", name);
    fflush(stdout);
}

/// How many windows of the table "progress" are open.
int ProgressWindows();
/// The table "progress", while the tables serve.
void ProgressCases();
/// The table "shaders", while the tables serve, over a few starts of the client. The archive of the test is open.
void ShaderCases();
/// The table "looks", while the tables serve. It leaves the rows of a few choices in the tables of the client.
void LooksCases();
/// The rows of the animations and of the emotes, and what the game asks of them. It leaves both tables empty.
void EmoteCases();
/// A character shows its first look: the function of set_shown is called when there is one.
void ShowLook();
/// The table "xml", while the tables serve: the archive of the test is open, and the script context in place. The
/// interface of the client runs for it on a graphics device that draws nothing.
void XmlCases();
