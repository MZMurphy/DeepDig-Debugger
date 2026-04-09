#ifndef CONTROL_H
#define CONTROL_H

#include <sys/types.h>
#include <stdint.h>
#include "../Include/link.h"
#define BP_CACHE_INITIAL_CAPACITY 8
#define WP_MAX 4

typedef enum { OFF = 0, ON = 1 } Quiet; 

typedef struct {
    uint64_t address; 
    long original_data;
    int active;
} breakpoint_table;

typedef struct {
    uint64_t address;
    int debug_register_index; // The debug register slot (DR0-3) we're using.
    int active;
}watchpoint_table;


#ifdef __cplusplus
extern "C"{
#endif

/** NEEDS UPDATING
 * Starts interactive control loop for the debugger.
 * Accepts user commands (dig, go, run, halt, delete, info, exit) and controls the target process.
 *
 * @param child_pid  PID of the target (puppet) process, must already be stopped.
 * @param breakpoint_cache_array Pointer to the breakpoint cache array.
 * @param count Pointer to the number of currently active breakpoints.
 * @param capacity Pointer to the current capacity of the breakpoint cache.
 * @param symbol_context Loaded linkcontext symbol and line number linking and resolving.
 */
void CLI_control_loop(pid_t child_pid, breakpoint_table** breakpoint_cache_array, int* count, int* capacity, link_context* symbol_context);


/**
* Software breakpoint set the provided hex address.
* 0xCC injection and cache of the original instruction- evaluates if breakpoint cache needs to be expanded.
*
* @param pid Process ID of the target.
* @param breakpoint_cache_array Pointer to the breakpoint cache array.
* @param count Pointer to the number of currently active breakpoints.
* @param capacity Pointer to the current capacity of the breakpoint cache.
* @param address The address to set the breakpoint at during runtime.
*/
void bp_set(pid_t pid, breakpoint_table** breakpoint_cache_array, int* count, int* capacity, uint64_t address);

/**
* Delete an active breakpoint by index AND restore the OG instruction.
* @param pid Process ID of the target.
* @param breakpoint_cache_array The breakpoint cache array.
* @param count Pointer to the number of currently active breakpoints.
* @param address The address to set the breakpoint at during runtime.
*/
void bp_delete(pid_t pid, breakpoint_table* breakpoint_cache_array, int* count, int index);

/**
* Prints all the actively set breakpoints.
*
* @param breakpoint_cache_array The breakpoint cache array.
* @param count Pointer to the number of currently active breakpoints.
*/
void bp_list(breakpoint_table* breakpoint_cache_array, int count);


/**
* Handles the SIGTRAP thrown by a software breakpoint being hit.
* Restores the OG instruction, back up RIP, and reinjects breakpoint instruction.
* 
* @param pid Process ID of the target.
* @param breakpoint_cache_array The breakpoint cache array.
* @param count Pointer to the number of currently active breakpoints.
*/void bp_hit(pid_t pid, breakpoint_table* breakpoint_cache_array, int count);


void wp_set(pid_t pid, watchpoint_table* watchpoint_cache_array, int* watchpoint_count, uint64_t address);

void wp_delete(pid_t pid, watchpoint_table* watchpoiny_cache_array, int* watchpoint_count, int index);

void wp_list(watchpoint_table* watchpoint_cache_array, int watchpoint_count);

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
