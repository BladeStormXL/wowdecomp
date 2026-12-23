#ifndef ENGINE_SOURCE_GX_LOCKEDBUFFER_H
#define ENGINE_SOURCE_GX_LOCKEDBUFFER_H

// Touches a locked buffer the driver gave, which can be unmapped memory. A fault is only caught in a function called
// from the __try block, not in the block itself.
inline __declspec(noinline) void GxProbeLockedBuffer(volatile char* data, bool writeOnly) {
    *data = writeOnly ? 0 : *data;
}

#endif
