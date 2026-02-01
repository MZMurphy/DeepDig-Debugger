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

/*
    =========== Core Component ===========

    Purpose:
    ...
    Target:x86_64 (AMD64).
    Development: ARM64.
    Differences between architectures:
    - x86_64: Uses 'PTRACE_GETREGS', prints RIP, no loop detection needed. 
    - ARM64: Uses 'PTRACE_GETREGSET' with 'iovec', prints PC, but requires loop detection. This is because libc's 'exit()' contains a spin-loop that never terminates when single-stepping.
    
    Current: RIP/PC read, single-step without control of a given binary. 
    ...
    =========== Core Component ===========
*/

#ifdef DEBUG
    #define DEBUG_PRINT(fmt, ...) printf("[DEBUG] " fmt, ##__VA_ARGS__)
#else
    #define DEBUG_PRINT(fmt, ...)
#endif

// 8 bytes returned for x86_64 and AMD? 
long core_sw_breakpoint_insertion(pid_t pid, uint64_t address)
{
    return ptrace(PTRACE_PEEKDATA, pid, address, NULL); // PEEK, saves original byte at target address.
}

int core_sw_breakpoint_removal(pid_t pid, uint64_t address, long data)
{
    return ptrace(PTRACE_POKEDATA, pid, address, data); // POKE, used to write 0xCC/int3 over original byte and restore byte when resuming.
}

int main(int argc, char *argv[])
{
    pid_t child_process;

    // Disables stdout buffering to ensure RIP/PC output interleaves properly with the child process's stdout.
    // AKA 'printf()' calls in the traced program. Without the child's output may appear all at once at the start or end.
    // We wantt the actual point of execution where it occurs rather than the beginning or end.
    setvbuf(stdout, NULL, _IONBF, 0);

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <target_executable> [breakpoint_address]\n", argv[0]);
        fprintf(stderr, "Where [breakpoint_address] is hex address of 0x[ADDRESS]\n\n");
        fprintf(stderr, "Try 'readelf -s <path/to/target> | grep -w [FUNC NAME]\n");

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

                // === TEST: Verify memory read/write works ===
        {
            struct user_regs_struct test_regs;
            struct iovec test_io = { .iov_base = &test_regs, .iov_len = sizeof(test_regs) };

#ifdef __aarch64__
            ptrace(PTRACE_GETREGSET, child_process, NT_PRSTATUS, &test_io);
            uint64_t test_address = test_regs.pc;
#else // x86_64
            ptrace(PTRACE_GETREGS, child_process, NULL, &test_regs);
            uint64_t test_address = test_regs.rip;
#endif
            long original = core_sw_breakpoint_insertion(child_process, test_address);
            printf("!TEST! Memory at 0x%llx: 0x%lx\n", (unsigned long long)test_address, original);

            // Write the same value back in and return. 
            core_sw_breakpoint_removal(child_process, test_address, original);
            long verify = core_sw_breakpoint_insertion(child_process, test_address);

            if (original == verify) {
                printf("!TEST! Memory read/write working\n");
            } else {
                printf("!TEST! ERROR: read/write mismatch! original=0x%lx verify=0x%lx\n", original, verify);
            }
        }
        // === END TEST ===

        // User input 8-byte address.
        uint64_t breakpoint_address = 0;
        bool breakpoint_flag = false;

        if(argc >= 3){
            breakpoint_address = strtoull(argv[2], NULL, 0); // Convert provided hex address string to 8-byte/64-bit/word address.
            breakpoint_flag = true; 
            printf("Breakpoint set: 0x%llx\n", (unsigned long long)breakpoint_address);
        }
        // Keep OG data as we're about to destory the first byte.
        // 0xCC sets the lowest byte to 0xCC (int3)                  
        long original_address_content = core_sw_breakpoint_insertion(child_process, breakpoint_address);
        // original_address_content & ~0xFF... zeroes out the lowest byte, keeps the other 7 intact          
        long breakpoint_content = (original_address_content & ~0xFF ) | 0xCC; // Example: if original is 0x8949ed31fa1e0ff3, result is 0x8949ed31fa1e0fcc.                                           
        if(breakpoint_flag==true){
            printf("Original content == 0x%llx: 0x%lx\n", (unsigned long long)breakpoint_address, original_address_content);
            // Write the breakpoint into memory.
            core_sw_breakpoint_removal(child_process, breakpoint_address, breakpoint_content); // Overwrites target addr w/ modified data. Process now has 0xCC sitting at main()
        }
        ptrace(PTRACE_CONT, child_process, NULL, NULL);
        waitpid(child_process, &status, 0);

        if(WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP){
            // grab registers
            struct user_regs_struct breakpoint_regs;
            ptrace(PTRACE_GETREGS, child_process, NULL, &breakpoint_regs);
            printf("Breakpoint RIP hit: 0x%llx (expected: 0x%llx)\n", (unsigned long long)breakpoint_regs.rip, (unsigned long long)(breakpoint_address + 1));

            // Save og instruction
            core_sw_breakpoint_removal(child_process, breakpoint_address, original_address_content);
            breakpoint_regs.rip -= 1;
            ptrace(PTRACE_SETREGS, child_process, NULL, &breakpoint_regs);


            // Single-step to restored instruction
            ptrace(PTRACE_SINGLESTEP, child_process, NULL, NULL);
            waitpid(child_process, &status, 0);
            // Reinject the breakpoint
            core_sw_breakpoint_removal(child_process, breakpoint_address, breakpoint_content);
            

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

        while (WIFSTOPPED(status)) {
// ARM64-only: Use PTRACE_GETREGSET with iovec because PTRACE_GETREGS doesn't work on ARM64. 
#ifdef __aarch64__
            ptrace(PTRACE_GETREGSET, child_process, NT_PRSTATUS, &io); //NT_PRSTATUS gives us the register set.
            printf("PC: 0x%llx\n", (unsigned long long)registers.pc);

            // Loop detection: If we see the same PC address repeatedly (50+ times we're likely stuck in libc's exit spin-loop). 
            unsigned long long current_pc = registers.pc;
            for (int i = 0; i < 8; i++) {
                // When detected, use 'PTRACE_CONT' to let the process finish normally instead of single-stepping forever.
                if (recent_pcs[i] == current_pc) {
                    loop_count++;
                    break;
                }
            }
            recent_pcs[pc_index] = current_pc;
            pc_index = (pc_index + 1) % 8;

            if (loop_count > 100) {
                printf("Exit loop detected, finishing execution...\n");
                ptrace(PTRACE_CONT, child_process, NULL, NULL);
                waitpid(child_process, &status, 0);
                break;
            }
// x86_64: Use PTRACE_GETREGS to fetch all registers including RIP.
#else
            // No loop detection needed- x86_64 libc 'exit()' behaves as expected.
            ptrace(PTRACE_GETREGS, child_process, NULL, &registers);
            printf("RIP: 0x%llx\n", (unsigned long long)registers.rip);
            // trace until the process naturally exits.
#endif

            ptrace(PTRACE_SINGLESTEP, child_process, NULL, NULL);
            waitpid(child_process, &status, 0);
        }

        printf("Child exited with status %d\n", WEXITSTATUS(status));

    } else {
        perror("fork err.");
        exit(1);
    }

    return 0;
}
