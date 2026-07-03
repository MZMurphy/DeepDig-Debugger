#ifndef TUI_H
#define TUI_H

#include <sys/types.h>
#include "../Include/control.h"
#include "../Include/link.h"

/**
 * ncurses-based control loop.
 * Launched from core.c when the --tui flag is passed.
 *
 * @param child_pid               PID of the traced process (already stopped).
 * @param breakpoint_cache_array  Pointer to the breakpoint cache (may be reallocated).
 * @param bp_count                Pointer to the active breakpoint count.
 * @param bp_capacity             Pointer to the breakpoint cache capacity.
 * @param symbol_context          ELF/DWARF context from link_load(), may be NULL.
 */
void tui_control_loop(pid_t child_pid,
                      breakpoint_table **breakpoint_cache_array,
                      int *bp_count, int *bp_capacity,
                      link_context *symbol_context,
                      int child_stdout_fd);

#endif // TUI_H
