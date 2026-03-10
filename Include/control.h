#ifndef CONTROL_H
#define CONTROL_H

#include <sys/types.h>
#include <stdint.h>
#include "../Include/link.h"
#define BP_CACHE_INITIAL_CAPACITY 8

typedef enum { OFF = 0, ON = 1 } Quiet; 

typedef struct {
    uint64_t address; 
    long original_data;
    int active;
} breakpoint_table;

#ifdef __cplusplus
extern "C"{
#endif

/** NEEDS UPDATING
 * Starts interactive control loop for the debugger.
 * Accepts user commands (go, run, qut) and controls the target process.
 *
 * @param child_pid  PID of the target (puppet) process, must already be stopped.
 * @note Called by core.c after breakpoint is hit.
 */
void CLI_control_loop(pid_t child_pid, breakpoint_table** breakpoint_cache_array, int* count, int* capacity, link_context* symbol_context);

void bp_set(pid_t pid, breakpoint_table** breakpoint_cache_array, int* count, int* capacity, uint64_t address);

void bp_delete(pid_t pid, breakpoint_table* breakpoint_cache_array, int* count, int index);

void bp_list(breakpoint_table* breakpoint_cache_array, int count);

// Breakpoint hit handler
void bp_hit(pid_t pid, breakpoint_table* breakpoint_cache_array, int count);

/**
 * Sets terminal output colour to orange.
 */
void setOrange();

/**
 *  Resets terminal output colour to deafult. 
 */
void resetColour();

// Below are defined in core.c.

long core_read_memory(pid_t pid, uint64_t address);
int core_write_memory(pid_t pid, uint64_t address, long data);

#ifdef __cplusplus
}
#endif

#endif // CONTROL_H
