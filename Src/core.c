#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <errno.h>
#include <linux/elf.h>  // For NT_PRSTATUS (ARM64)
#include <sys/uio.h>    // For iovec (ARM64)

/*
    Core Component
    Purpose:
    Target: x86_64 (AMD64), Development: ARM64

*/

#ifdef DEBUG
    #define DEBUG_PRINT(fmt, ...) printf("[DEBUG] " fmt, ##__VA_ARGS__)
#else
    #define DEBUG_PRINT(fmt, ...)
#endif

int main(int argc, char *argv[])
{
    pid_t child_process;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s program [args...]\n", argv[0]);
        exit(1);
    }

    child_process = fork();

    if (child_process == 0) {
        // Child process transformed and tracing enabled.
        ptrace(PTRACE_TRACEME, 0, NULL, NULL);
        execvp(argv[1], &argv[2]);
        perror("execvp");
        exit(1);

    } else if (child_process > 0) {
        // Parent process (debugger).
        int status;
        struct user_regs_struct registers;
        struct iovec io;
        io.iov_base = &registers;
        io.iov_len = sizeof(registers);

        waitpid(child_process, &status, 0);

        unsigned long long recent_pcs[8] = {0};
        int pc_index = 0;
        int loop_count = 0;

        while (WIFSTOPPED(status)) {
            unsigned long long current_pc;
#ifdef __aarch64__
            ptrace(PTRACE_GETREGSET, child_process, NT_PRSTATUS, &io);
            current_pc = registers.pc;
            printf("PC: 0x%llx\n", (unsigned long long)current_pc);
#else
            ptrace(PTRACE_GETREGS, child_process, NULL, &registers);
            current_pc = registers.rip;
            printf("RIP: 0x%llx\n", (unsigned long long)current_pc);
#endif

            // Loop detection: safety net that only triggers if 50+ repeated addresses are detected.
            // On x86_64 this won't activate (exit works normally), on ARM64 it catches the libc exit spin-loop encountered during development.
            for (int i = 0; i < 8; i++) {
                if (recent_pcs[i] == current_pc) {
                    loop_count++;
                    break;
                }
            }
            recent_pcs[pc_index] = current_pc;
            pc_index = (pc_index + 1) % 8;

            // Exit the loop if we repeated the same address many times.
            if (loop_count > 50) {
                printf("Exit loop detected, finishing execution...\n");
                ptrace(PTRACE_CONT, child_process, NULL, NULL);
                waitpid(child_process, &status, 0);
                break;
            }

            ptrace(PTRACE_SINGLESTEP, child_process, NULL, NULL);
            waitpid(child_process, &status, 0);
        }

        printf("Child exited with status %d\n", WEXITSTATUS(status));

    } else {
        perror("fork");
        exit(1);
    }

    return 0;
}
