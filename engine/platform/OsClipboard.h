#pragma once

#include <cstdint>

char* IOsClipboardGetString(void* window);
int32_t IOsClipboardPutString(const char* string, void* window);
char* OsClipboardGetString();
int32_t OsClipboardPutString(const char* string);
void OsClipboardFreeString(char* string);
