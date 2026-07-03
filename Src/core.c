#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>     // For uint64_t.
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <errno.h>
#include <string.h>     // For strncpy.
#include <linux/elf.h>  // For NT_PRSTATUS (ARM64).
#include <sys/uio.h>    // For iovec (ARM64).

// Project defined libraries.
#include "../Include/debug.h"
#include "../Include/control.h"
#include "../Include/link.h"
#include "../Include/tui.h"
/*
    =========== Core Component ===========

    Purpose: Core implements a Managaer-Puppet architecture, here called Debugger-Target. 
             The Manager process (Parent process) controls and monitors the target process (Child process).

    Target: x86_64 (AMD64).
    Development: ARM64, x86_64.
    Differences between architectures:
    - x86_64: Uses 'PTRACE_GETREGS', prints RIP, no loop detection needed. 
    - ARM64: Uses 'PTRACE_GETREGSET' with 'iovec', prints PC, but requires loop detection. 
    This is because libc's 'exit()' contains a spin-loop that never terminates when single-stepping.
    
    Current: 
    RIP read, memory read and write (PEEK/POKE, and software breakpoint insertions for AMD/0xCC),
    Attach to running process (PTRACE_ATTACH), launch and debug new process (fork & execvp),
    Hardware watchpoints, symbol resolvement (ELF/ .symtab/ .dynsym/PLT), DWARF line number parsing,
    Interactive CLI (see control.cpp).
    =========== Core Component ===========
*/


/**
 * Reads an 8-byte word from the target process's memory.
 * 
 * @param pid PID of the target/puppet process.
 * @param  address Hexademimal memory address to read from in the target process.
 *
 * @returns long The 8-bit word found at the provided address.
 */
long core_read_memory(pid_t pid, uint64_t address)
{
    return ptrace(PTRACE_PEEKDATA, pid, address, NULL); // PEEK, saves original byte at target address.
}

/**
 * Writes an 8-byte word to the target's memory address. This is how breakpoints are injected and OG isntruction restored. 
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
 * Responsible for loading the symbol table, initialising the breakpoint cach, and starts the interactive CLI.
 * 
 * @param argc Argument count, the number of arguments passed via CLI. 
 * @param *argv[] Arugument vector, the actual arguments we passed in. 
 * 
 * @returns int 0 sucess. 
 */
int  main(int argc, char *argv[])
{
    // Disables stdout buffering to ensure RIP/PC output interleaves properly with the child process's stdout.
    setvbuf(stdout, NULL, _IONBF, 0);

    int use_tui = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tui") == 0) {
            use_tui = 1;
            for (int j = i; j < argc - 1; j++) argv[j] = argv[j + 1];
            argc--;
            break;
        }
    }

    pid_t child_process;
    char binary_path[4096];
    int status;
    int child_stdout_fd = -1;
    int attachment_type = (argc >=3 && (strcmp(argv[1], "--pid") == 0 || strcmp(argv[1], "-P" )==0));

    if (argc < 2) {
        setOrange();
        fprintf(stderr,
            "Usage:\n"
                "  %s <target_executable>\n"
                "  %s --pid <PID>\n", argv[0], argv[0]);
                printf("Note: target must be compiled with -g -gdwarf-4 for full symbol and line number support.\n");
        fprintf(stderr, 
                "Commands:\n"
                    "   halt <symbol|file:line|address>    <-- set breakpoints.\n"
                    "   watch <address>                    <-- set watchpoints.\n"
                    "   run                                <-- continue execution.\n"
                    "   go                                 <-- step-over.\n"
                    "   dig                                <-- step-into.\n"
                    "   delete bp/wp <num>                 <-- remove breakpoint/watchpoint.\n"
                    "   info                               <-- display state/infomation for debug.\n"
                    "   exit                               <-- quit.\n");
        resetColour();
        exit(1);
    }

    if(attachment_type){
        // FR-1: Attach to existing process.
        pid_t attachement_pid = (pid_t)strtol(argv[2], NULL, 10);
        child_process = attachement_pid;
        char proc_exe_path[64];

        snprintf(proc_exe_path, sizeof(proc_exe_path), "/proc/%d/exe", attachement_pid);
        ssize_t path_length = readlink(proc_exe_path, binary_path, sizeof(binary_path)-1);

        if(path_length<0){
            perror("Err: readlink w/ /proc/pid/exe failed!");
            exit(1);
        }

        binary_path[path_length] = '\0'; // Make valid C string.

        if(ptrace(PTRACE_ATTACH, attachement_pid, NULL, NULL)<0){
            perror ("Err: PTRACE_ATTACH failed");
            exit(1);
        }
        waitpid(attachement_pid, &status, 0);
        printf("Attached to process %d (%s)\n", attachement_pid, binary_path);

    } else {
        // FR-2: Launch and debug a new process from executable.
        strncpy(binary_path, argv[1], sizeof(binary_path)-1);
        binary_path[sizeof(binary_path)-1]='\0'; // Make valid C string.

        // TUI mode: pipe child stdout so ncurses can display it without screen corruption.
        int child_stdout_pipe[2] = {-1, -1};
        if (use_tui) pipe(child_stdout_pipe);

        child_process = fork();

        if(child_process == 0){
            // Child process enables tracing and replace with target program.
            if (child_stdout_pipe[1] >= 0) {
                dup2(child_stdout_pipe[1], STDOUT_FILENO);
                close(child_stdout_pipe[0]);
                close(child_stdout_pipe[1]);
            }
            ptrace(PTRACE_TRACEME, 0, NULL, NULL);
            execvp(argv[1], &argv[2]);
            perror("execvp err.");
            exit(1);
        } else if (child_process < 0){
            perror("fork err.");
            exit(1);
        }
        if (child_stdout_pipe[1] >= 0) close(child_stdout_pipe[1]);
        waitpid(child_process, &status, 0);
        child_stdout_fd = child_stdout_pipe[0];
    }

    // Load symbol table before the breakpoints are set up.
    link_context* symbol_context = link_load(binary_path);
    if(symbol_context == NULL){
        fprintf(stderr, "Symbol resolution not working.\n");
    } else {
        link_set_base(symbol_context, child_process, binary_path);
    }

    breakpoint_table* breakpoint_cache_array = (breakpoint_table*)calloc(BP_CACHE_INITIAL_CAPACITY, sizeof(breakpoint_table));
    int bp_count = 0;
    int bp_capacity = BP_CACHE_INITIAL_CAPACITY;

    if(argc >= 3 && !attachment_type){
        uint64_t breakpoint_address = strtoull(argv[2], NULL, 0);
        bp_set(child_process, &breakpoint_cache_array, &bp_count, &bp_capacity, breakpoint_address);
    }

    if (use_tui)
        tui_control_loop(child_process, &breakpoint_cache_array, &bp_count, &bp_capacity, symbol_context, child_stdout_fd);
    else
        CLI_control_loop(child_process, &breakpoint_cache_array, &bp_count, &bp_capacity, symbol_context);

    if(symbol_context != NULL){link_free(symbol_context);}
    free(breakpoint_cache_array);

    printf("Child exited with status %d\n", WEXITSTATUS(status));
    return 0;
}