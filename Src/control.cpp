#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
// Project defined libraries. 
#include "../Include/control.h"
#include "../Include/debug.h"



static void print_current_rip(pid_t child_pid)
{
    struct user_regs_struct regs;

#ifdef __ararch64__
    // ARM path
    print("PC: 0x%llx\n", (unsigned long long)regs.pc);
#else
    // x86_64 path - PTRACE_GETREGS directly
    ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
    printf("RIP: 0x%llx\n", (unsigned long long)regs.rip);
#endif
}

// called by core.c  
void CLI_control_loop(pid_t child_pid)
{
    int status;
    char input[32];
    print_current_rip(child_pid);

    while(1){
        printf("DIG> ");
        if(fgets(input, sizeof(input), stdin)== NULL){
            printf("\n");
            break;
        }
        input[strcspn(input, "\n")] = '\0';

        if(strcspn(input, "go") == 0 || strcmp(input, "g")==0){
            ptrace(PTRACE_SINGLESTEP, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);

            if(!WIFSTOPPED(status)){
                printf("Child Exit Status: %d\n", WEXITSTATUS(status));
                break;
            }
            print_current_rip(child_pid);
        } else if (strcmp(input, "run") == 0 || strcmp(input, "r")==0){
            ptrace(PTRACE_CONT, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);
        } else if (strcmp(input, "exit") == 0 || strcmp(input, "e")==0){
            printf("Terminating debug\n");
            break;
        }
    }
}