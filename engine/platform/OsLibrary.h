#pragma once

void OsFreeLibrary(void* module);
void* OsGetLibraryEntryPoint(void* module, const char* name);
void* OsLoadLibrary(const char* fileName);
