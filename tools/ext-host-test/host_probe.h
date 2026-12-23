#ifndef TOOLS_EXT_HOST_TEST_HOST_PROBE_H
#define TOOLS_EXT_HOST_TEST_HOST_PROBE_H

#include <stdint.h>

/*
 * What the probe host and the test program share. The test owns it, so that it outlives the DLL, and names it in the
 * environment variable EXT_HOST_PROBE as "<mode> <address in hexadecimal>".
 *
 * Modes: ok; refuse (sets everything, leaves two tables open, returns 0); fault-start, fault-stage, fault-frame,
 * fault-log, fault-call, fault-stop (writes to address 0 there); slow-log and stuck-log (ext_host_stop returns while a
 * thread of the probe is still inside its log function, for 0.4 and for 8 seconds).
 */
#define HOST_PROBE_VARIABLE "EXT_HOST_PROBE"
#define HOST_PROBE_SUBJECT "test.Subject"

typedef struct host_probe_state {
    uint32_t starts, stops;
    uint32_t stages[8];
    uint32_t stage_count;
    uint32_t frames, calls, logs, lives;
    uint32_t thread_logs; /* lines that came through the log function on another thread than the main one */
    uint32_t checks, failures;
    char first_failure[160];
} host_probe_state;

#endif
