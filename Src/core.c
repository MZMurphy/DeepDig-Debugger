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
#include <stdbool.h>

// Project defined libraries. 
#include "../Include/debug.h"
#include "../Include/control.h"
/*
    =========== Core Component ===========

    Purpose: Core implements a Managaer-Puppet architecture, here called Debugger-Target. 
             The Manager process (Parent process) controls and monitors the target process (Child process).
    ...
    Target: x86_64 (AMD64).
    Development: ARM64, x86_64.
    Differences between architectures:
    - x86_64: Uses 'PTRACE_GETREGS', prints RIP, no loop detection needed. 
    - ARM64: Uses 'PTRACE_GETREGSET' with 'iovec', prints PC, but requires loop detection. 
    This is because libc's 'exit()' contains a spin-loop that never terminates when single-stepping.
    
    Current: RIP/PC read, single-step without control of a given binary,memory read and write (PEEK/POKE, and software breakpoint insertions for AMD)
    ...
    =========== Core Component ===========
*/


// 8 bytes returned for x86_64 and AMD? 
/**
 * Reads an 8-byte word from the target process's memory.
 * 
 * @param pid PID of the target/puppet process.
 * @param  address Hexademimal emory address to read from in the target process.
 * 
 * @returns long The 8-bit word found at the provided address.
 */
long core_read_memory(pid_t pid, uint64_t address)
{
    return ptrace(PTRACE_PEEKDATA, pid, address, NULL); // PEEK, saves original byte at target address.
}

/**
 * Writes an 8-byte word to the target's memory address. This is breakpoints are injected and OG isntruction restored. 
 * @param pid PID of target/puppet address.
 * @param  address Hexadecimal address to write into target process. 
 * @param data The 8-byte word we are writing. 
 * 
 * @returns int 0 success, -1 failure.
 */
int core_write_memory(pid_t pid, uint64_t address, long data)
{
    return ptrace(PTRACE_POKEDATA, pid, address, data); // POKE, used to write 0xCC/int3 over original byte and restore byte when resuming.
}

/**
 * The entry point. Forks the child/puppet process from parent, transforms, and traces it.
 * Sets a software breakpoint at a user-specified address via CLI. 
 * 
 * @param argc Argument count, the number of arguments passed via CLI. 
 * @param *argv[] Arugument vector, the actual arguments we passed in. 
 * 
 * @returns int 0 sucess. 
 */
int  main(int argc, char *argv[])
{
    pid_t child_process;

    // Disables stdout buffering to ensure RIP/PC output interleaves properly with the child process's stdout.
    // AKA 'printf()' calls in the traced program. Without the child's output may appear all at once at the start or end.
    // We wantt the actual point of execution where it occurs rather than the beginning or end.
    setvbuf(stdout, NULL, _IONBF, 0);

    if (argc < 2) {
        setOrange();
        fprintf(stderr, "Usage: %s <target_executable> [breakpoint_address]\n", argv[0]);
        fprintf(stderr, "Where [breakpoint_address] is hex address of 0x[ADDRESS]\n\n");
        fprintf(stderr, "Try 'readelf -s <path/to/target> | grep -w [FUNC NAME]\n");
        resetColour();
        exit(1);
    }

    child_process = fork();

    if (child_process == 0) {
        // Child process enables tracing and replace with target program.
        ptrace(PTRACE_TRACEME, 0, NULL, NULL);
        execvp(argv[1], &argv[2]);
        perror("execvp err.");
        exit(1);

    } else if (child_process > 0) {
        // Parent process (debugger).
        int status;
        struct user_regs_struct registers;
        struct iovec io;
        io.iov_base = &registers;
        io.iov_len = sizeof(registers);

        waitpid(child_process, &status, 0);

        // test_memory() ot be called here in placeholder ./Test/test_memory.

        // User input 8-byte address.
        uint64_t breakpoint_address = 0;
        bool breakpoint_flag = false;
        long original_address_content = 0;
        // original_address_content & ~0xFF... zeroes out the lowest byte, keeps the other 7 intact          
        long breakpoint_content = 0; // Example: if original is 0x8949ed31fa1e0ff3, result is 0x8949ed31fa1e0fcc.                                           

        if(argc >= 3){
            breakpoint_address = strtoull(argv[2], NULL, 0); // Convert provided hex address string to 8-byte/64-bit/word address.
            breakpoint_flag = true; 
            printf("Breakpoint set: 0x%llx\n", (unsigned long long)breakpoint_address);

            // Keep OG data as we're about to destory the first byte.
            // 0xCC sets the lowest byte to 0xCC (int3)     
            original_address_content = core_read_memory(child_process, breakpoint_address);
            breakpoint_content = (original_address_content & ~0xFF) | 0xCC;
            printf("Original content == 0x%llx: 0x%lx\n", (unsigned long long)breakpoint_address, original_address_content);
            // Write the breakpoint into memory.
            core_write_memory(child_process, breakpoint_address, breakpoint_content);
        }
        ptrace(PTRACE_CONT, child_process, NULL, NULL);
        waitpid(child_process, &status, 0);

        if(WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP){
            // grab registers
            struct user_regs_struct breakpoint_regs;
            ptrace(PTRACE_GETREGS, child_process, NULL, &breakpoint_regs);
            printf("Breakpoint RIP hit: 0x%llx (expected: 0x%llx)\n", (unsigned long long)breakpoint_regs.rip, (unsigned long long)(breakpoint_address + 1));

            // Save og instruction
            core_write_memory(child_process, breakpoint_address, original_address_content);
            breakpoint_regs.rip -= 1;
            ptrace(PTRACE_SETREGS, child_process, NULL, &breakpoint_regs);


            // Single-step to restored instruction
            ptrace(PTRACE_SINGLESTEP, child_process, NULL, NULL);
            waitpid(child_process, &status, 0);
            // Reinject the breakpoint
            core_write_memory(child_process, breakpoint_address, breakpoint_content);
            

        }

// ARM64-only: Loop detection state.
#ifdef __aarch64__
        // On ARM64, the libc exit() implementation contains a spin-loop that never terminates when single-stepping.
        // We track recent PC values to detect when we're stuck in this loop and break out by continuing execution normally.
        // NOT needed on x86_64 where exit() behaves as expected.
        unsigned long long recent_pcs[8] = {0};
        int pc_index = 0;
        int loop_count = 0;
#endif // x86_64

CLI_control_loop(child_process);

        printf("Child exited with status %d\n", WEXITSTATUS(status));

    } else {
        perror("fork err.");
        exit(1);
    }

    return 0;
}
