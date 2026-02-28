#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <iostream>
#include <stdint.h> // For uint64_t;

// Project defined libraries. 
#include "../Include/control.h"
#include "../Include/debug.h"
/*
    =========== Control Component ===========

    Purpose: Control....
    ...
   
    Current: RIP/PC read, single-step without control of a given binary,memory read and write (PEEK/POKE, and software breakpoint insertions for AMD)
    ...
    =========== Core Component ===========
*/


void setOrange()
{
    // 24-bit RGB ANSI escape code for orange (RGB: 255,165,0)
    std::cout << "\033[38;2;255;165;0m";
}

void resetColour()
{
    std::cout << "\033[0m";
}


enum Quiet{OFF, ON}; // OFF = 0, ON = 1;

// Prints AND returns the value now.
static uint64_t get_current_rip(pid_t child_pid, Quiet quiet)
{                                                                                                                                                                                                        
    struct user_regs_struct regs;                                                                                                                                                                        
                                                                                                                                                                                                               
    #ifdef __aarch64__   
    // ARM path.
    struct iovec io = { .iov_base = &regs, .iov_len = sizeof(regs) };                                                                                                                                        
    ptrace(PTRACE_GETREGSET, child_pid, NT_PRSTATUS, &io);       
    if(!quiet){
        printf("PC: 0x%llx\n", (unsigned long long)regs.pc);
    }                                                                                                                                          
    return regs.pc;
    #else
    // x86_64 path. PTRACE_GETREGS directly. 
    ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
     if(!quiet){
        printf("RIP: 0x%llx\n", (unsigned long long)regs.rip);
     }
    return regs.rip;
    #endif
}




// called by core.c  
void CLI_control_loop(pid_t child_pid)
{
    int status;
    char input[32];
    setOrange();
    get_current_rip(child_pid, OFF);

    while(1){
        printf("[dig] ");
        if(fgets(input, sizeof(input), stdin)== NULL){
            printf("\n");
            break;
        }
        input[strcspn(input, "\n")] = '\0';

        if(strcmp(input, "dig") == 0 || strcmp(input, "d")==0){ // Step-in: Single step instruction. If instruction is a CALL, follow into it.
            ptrace(PTRACE_SINGLESTEP, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);

            if(!WIFSTOPPED(status)){
                printf("Child Exit Status: %d\n", WEXITSTATUS(status));
                break;
            }
            get_current_rip(child_pid, OFF);

        }else if(strcmp(input, "go")==0 || strcmp(input, "g")==0){ // Step-over: If current instruction is a CALL, skip it. 
            uint64_t rip = get_current_rip(child_pid, ON);
            long instruction = core_read_memory(child_pid, rip);
            unsigned char first_byte = (unsigned char)(instruction & 0xFF);

            if(first_byte == 0xE8){
                // It's a direct CALL (5 bytes: 0xE8 + 4 byte relative address)
                // Set temp breakpoint at the instruction after the CALL
                uint64_t next_rip = rip +5;
                long original = core_read_memory(child_pid, next_rip);
                long with_breakpoint = (original & ~0xFF) | 0xCC;
                core_write_memory(child_pid, next_rip, with_breakpoint);


                // Run and hit the temporary breakpoint. 
                ptrace(PTRACE_CONT, child_pid, NULL, NULL);
                waitpid(child_pid, &status, 0);

                // Restore original bytes and backup the rip.
                core_write_memory(child_pid, next_rip, original);
                struct user_regs_struct regs;
                ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
                regs.rip -=1;
                ptrace(PTRACE_SETREGS, child_pid, NULL, &regs);
            }else{
                // CALL not encountered. 
                ptrace(PTRACE_SINGLESTEP, child_pid, NULL, NULL);
                waitpid(child_pid, &status, 0);
            }

            if(!WIFSTOPPED(status)){
                printf("Child Exit Status: %d\n", WEXITSTATUS(status));
                break;
            }
            get_current_rip(child_pid, OFF);
        } else if (strcmp(input, "run") == 0 || strcmp(input, "r")==0){ // Continue:. 
            ptrace(PTRACE_CONT, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);
        } else if (strcmp(input, "exit") == 0 || strcmp(input, "e")==0){ // Quit:. 
            printf("Terminating debug\n");
            break;
        }
    }
    resetColour();
}