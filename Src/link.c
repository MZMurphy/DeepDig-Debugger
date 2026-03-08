
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>     // For uint64_t.
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <errno.h>
#include <linux/elf.h>  // For NT_PRSTATUS (ARM64).
#include <sys/uio.h>    // For iovec (ARM64).

// Project defined libraries. 
#include "../Include/link.h"

/*
    =========== Link Component ===========

    Purpose: Parses ELF symbol table of the target executable so we can resolv func names
    to memory addresses, enabling breakpoints that use function names/symbols.
    
    Current: in progress
    =========== Link Component ===========
*/

