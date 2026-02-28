#ifndef CONTROL_H
#define CONTROL_H

#include <sys/types.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C"{
#endif

/**
 * Starts interactive control loop for the debugger.
 * Accepts user commands (go, run, qut) and controls the target process.
 *
 * @param child_pid  PID of the target (puppet) process, must already be stopped.
 */
void CLI_control_loop(pid_t child_pid);

void setOrange();
void resetColour();

long core_read_memory(pid_t pid, uint64_t address);
int core_write_memory(pid_t pid, uint64_t address, long data);

#ifdef __cplusplus
}
#endif

#endif // CONTROL_H
