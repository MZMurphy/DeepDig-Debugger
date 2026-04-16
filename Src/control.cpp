#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <iostream>
#include <stdint.h> // For uint64_t
#include <unistd.h> // For isatty()

// Project defined libraries. 
#include "../Include/control.h"
#include "../Include/debug.h"
/*
    =========== Control Component ===========

    Purpose: Dictates how the debugger manages the execution of the progrma via parsed user input.
    This control includes operations such as step-over (go), step-in (dig), set breakpoint, set watchpoint, continue (run), etc.
    ...
   
    Current: Starts interactive control loop for the debugger.
    User commands accepted (go, run, exit, halt, dig, info, watch, del) and controls the target process.    
    =========== Control Component ===========
*/


void setOrange()
{
    // 24-bit RGB ANSI escape code for orange (RGB: 255,165,0)
    if(isatty(STDOUT_FILENO)){
        std::cout << "\033[38;2;255;165;0m";
    } 
}

void resetColour()
{
    if(isatty(STDOUT_FILENO)){
        std::cout << "\033[0m";
    }
}

// Static helper funcs

static int bp_free_check(breakpoint_table* breakpoint_cache_array, int capacity)
{
    for(int i =0; i < capacity; i++)
    {
        if(!breakpoint_cache_array[i].active){return i;}
    }
    return -1;
}


static int bp_find_address(breakpoint_table* breakpoint_cache_array, int capacity, uint64_t address)
{
    for(int i = 0; i < capacity; i++)
    {
        if(breakpoint_cache_array[i].active && breakpoint_cache_array[i].address == address){return i;}
    }
    return -1;
}

// C mem and size funcs required as we init breakpoint_cache_array in core.c
// Could use a vector in the future but curerntly this lower level apporach is better for my own understanding.
void bp_set(pid_t pid, breakpoint_table** breakpoint_cache_array, int* count, int* capacity, uint64_t address)
{
    if(*count == *capacity){
        int new_capacity = *capacity * 2; // Double capacity of cache array.
        *breakpoint_cache_array = (breakpoint_table*)realloc(*breakpoint_cache_array, sizeof(breakpoint_table) * new_capacity);
        if(*breakpoint_cache_array == NULL){perror("realloc failed"); exit(1);} // NULL check.
        memset(*breakpoint_cache_array + *capacity, 0, sizeof(breakpoint_table) * (*capacity));
        *capacity = new_capacity;
    }
    int index = bp_free_check(*breakpoint_cache_array, *capacity);
    long original = core_read_memory(pid, address);
    core_write_memory(pid, address, (original & ~0xFF) | 0xCC);
    (*breakpoint_cache_array)[index].address = address;
    (*breakpoint_cache_array)[index].original_data = original;
    (*breakpoint_cache_array)[index].active = 1;
    (*count)++;
    printf(
    "==========================\n"
    "Breakpoint %d set @ 0x%llx\n"
    "==========================\n", index, (unsigned long long)address);
}


void bp_delete(pid_t pid, breakpoint_table* breakpoint_cache_array, int* count, int index)
{
    if(index < 0 || index >= *count || !breakpoint_cache_array[index].active){
        printf(
        "================================\n"
        "No active breakpoints @ index %d\n"
        "================================\n",
        index);
        return;
    }
    core_write_memory(pid, breakpoint_cache_array[index].address, breakpoint_cache_array[index].original_data);
    breakpoint_cache_array[index].active = 0;
    (*count)--;
    printf(
    "=============================\n"
    "Breakpoint @ index %d removed\n"
    "=============================\n", index);
}

void bp_list(breakpoint_table* breakpoint_cache_array, int count, link_context* symbol_context)
{
    if(count == 0){
        printf(
        "======================\n"
        "No active breakpoints.\n"
        "======================\n");
        return;
    }
    printf("================================\n");
    for(int i = 0; i < count; i++)
    {
        if(breakpoint_cache_array[i].active){
            line_entry* source_line = (symbol_context != NULL) ? link_resolve_address(symbol_context, breakpoint_cache_array[i].address) : NULL;
            if(source_line != NULL){
                const char* basename = strrchr(source_line->filename, '/');
                basename = basename ? basename + 1 : source_line->filename;
                printf("[%d] 0x%llx (%s:%d)\n", i, (unsigned long long)breakpoint_cache_array[i].address, basename, source_line->line);
            } else {
                printf("[%d] 0x%llx\n", i, (unsigned long long)breakpoint_cache_array[i].address);
            }
        }
    }
    printf("================================\n");
}


void bp_hit(pid_t pid, breakpoint_table* breakpoint_cache_array, int count){
    struct user_regs_struct regs;
    ptrace(PTRACE_GETREGS, pid, NULL, &regs);
    uint64_t address_hit = regs.rip-1;
    int index = bp_find_address(breakpoint_cache_array, count, address_hit);

    if(index < 0){
        printf("SIGTRAP @ 0x%llx (W/O matching breakpoint)\n", (unsigned long long)regs.rip);
        return;
    }

    printf("Breakpoint %d hit @ 0x%llx\n", index, (unsigned long long)address_hit);
    core_write_memory(pid, address_hit, breakpoint_cache_array[index].original_data);
    regs.rip -= 1; // decrement
    ptrace(PTRACE_SETREGS, pid, NULL, &regs);
    int status;
    ptrace(PTRACE_SINGLESTEP, pid, NULL, NULL);
    waitpid(pid, &status, 0);
    core_write_memory(pid, address_hit, (breakpoint_cache_array[index].original_data & ~0xFF) | 0xCC);
}
/** 
 * Reads and returns the current instruction pointer (RIP/PC) of the the target process. 
 * 
 * @param child_pid PID of the target process, must already be stoppped.
 * @param quiet OFF = print the value to stdout, ON = silent.
 * @returns uint64_t, the current RIP(x86_64) or PC(ARM64) value.
 * 
*/
static uint64_t get_current_rip(pid_t child_pid, Quiet quiet, link_context* symbol_context)
{                                                                                                                                                                                                        
    struct user_regs_struct regs;                                                                                                                                                                        
                      
    static const char* last_filename = NULL; 
    static uint32_t last_line = 0;

    #ifdef __aarch64__
    // ARM path.
    struct iovec io = { .iov_base = &regs, .iov_len = sizeof(regs) };
    ptrace(PTRACE_GETREGSET, child_pid, NT_PRSTATUS, &io);
    if(!quiet){
        // SHOW SOURCE LINE CORRESPONDING TO ADDRESS.
        if(symbol_context != NULL){
            line_entry* source_line = link_resolve_address(symbol_context, regs.pc);
            if(source_line != NULL){
                FILE* source_file = fopen(source_line->filename, "r");
                if(source_file == NULL && symbol_context->binary_dir != NULL){
                    char fallback_path[4096];
                    snprintf(fallback_path, sizeof(fallback_path), "%s/%s", symbol_context->binary_dir, source_line->filename);
                    source_file = fopen(fallback_path, "r");
                }
                if(source_file != NULL){
                    char source_text[256];
                    for(uint32_t i = 0; i < source_line->line; i++){
                        fgets(source_text, sizeof(source_text), source_file);
                    }
                    fclose(source_file);
                    const char* basename = strrchr(source_line->filename, '/');
                    basename = basename ? basename + 1 : source_line->filename;
                    printf("%s:%d\t\tRIP = 0x%llx\n%s", basename, source_line->line, (unsigned long long)regs.pc, source_text);
                } else {
                    printf("RIP: 0x%llx\n", (unsigned long long)regs.pc);
                }
            } else {
                printf("RIP: 0x%llx\n", (unsigned long long)regs.pc);
            }
        } else {
            printf("RIP: 0x%llx\n", (unsigned long long)regs.pc);
        }
    }
    return regs.pc;
    #else
    // x86_64 path. PTRACE_GETREGS directly.
    ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
    if(!quiet){
        // SHOW SOURCE LINE CORRESPONDING TO ADDRESS.
        if(symbol_context != NULL){
            line_entry* source_line = link_resolve_address(symbol_context, regs.rip);
            if(source_line != NULL){
                FILE* source_file = fopen(source_line->filename, "r");
                if(source_file == NULL && symbol_context->binary_dir != NULL){
                    char fallback_path[4096];
                    snprintf(fallback_path, sizeof(fallback_path), "%s/%s", symbol_context->binary_dir, source_line->filename);
                    source_file = fopen(fallback_path, "r");
                }
                if(source_file != NULL){
                    char source_text[256];
                    for(uint32_t i = 0; i < source_line->line; i++){
                        fgets(source_text, sizeof(source_text), source_file);
                    }
                    fclose(source_file);
                    const char* basename = strrchr(source_line->filename, '/');
                    basename = basename ? basename + 1 : source_line->filename;

                    // Only print source if it hasn't been printed before (e.g. one dev called instruction can be multiple assembly)
                    if(source_line->filename != last_filename || source_line->line != last_line){
                        printf("%s:%d\t\tRIP = 0x%llx\n", basename, source_line->line, (unsigned long long)regs.rip);
                        resetColour();
                        printf("%s", source_text);
                        setOrange();
                        last_filename = source_line->filename;
                        last_line = source_line->line;
                    }else{
                        printf("%s:%d\t\tRIP = 0x%llx\n", basename, source_line->line, (unsigned long long)regs.rip);
                    }
                } else {
                    printf("RIP: 0x%llx\n", (unsigned long long)regs.rip);
                }
            } else {
                printf("RIP: 0x%llx\n", (unsigned long long)regs.rip);
            }
        } else {
            printf("RIP: 0x%llx\n", (unsigned long long)regs.rip);
        }
    }
    return regs.rip;
    #endif
}

// Print relevant registers
/**
* Prints the values of 10 general-purpose registers of the target process.
* Registers displayed: rip, rrsp, rax, rdi, rdx, rflags, rbp, rsx, rsi, rcx
*
* @param child_pid PID of the target process.
*/
static void print_registers(pid_t child_pid){
    struct user_regs_struct regs;
    ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
    printf("======================================================\n");
    printf("rip = 0x%016llx    rflags = 0x%016llx\n", regs.rip, regs.eflags);
    printf("rsp = 0x%016llx    rbp    = 0x%016llx\n", regs.rsp, regs.rbp);
    printf("rax = 0x%016llx    rbx    = 0x%016llx\n", regs.rax, regs.rbx);
    printf("rdi = 0x%016llx    rsi    = 0x%016llx\n", regs.rdi, regs.rsi);
    printf("rdx = 0x%016llx    rcx    = 0x%016llx\n", regs.rdx, regs.rcx);
    printf("======================================================\n");
  }

/**
* Determine free x86 debug rgister slots (0-3) AKA not currently in use by watchpoint.
*
* @param watchpoint_cache_array Pointer to the watchpoint cache array.
* @param watchpoint_count The number of currently active watchpoints.
*
* @returns int index of the free debug reg (0-3). -1 if no space. 
*/
static int find_free_debug_register(watchpoint_table* watchpoint_cache_array, int watchpoint_count)
{
    bool debug_register_slot_active[WP_MAX] = {};
    for (int i = 0; i < watchpoint_count; i++)
    {
        if(watchpoint_cache_array[i].active)
        {
            debug_register_slot_active[watchpoint_cache_array[i].debug_register_index] = true; // Skip inactive WPs in array (set inactive, 0).
        } 
    }
    for (int i = 0; i < WP_MAX; i++)
    {
        if(!debug_register_slot_active[i]){return i; } // Sucess.
    }
    return -1; // Failure.
}

void wp_set(pid_t pid, watchpoint_table* watchpoint_cache_array, int* watchpoint_count, uint64_t address)
{
    if(*watchpoint_count >= WP_MAX){
        printf("Watchpoint limit has been reached.\n");
        return;
    }

    int debug_register = find_free_debug_register(watchpoint_cache_array, *watchpoint_count);

    if(debug_register < 0){
        printf("No free debug registers.\n");
        return;
    }

    // Write adderss into debug regs 0-3 via PTRACE_POKEUSER
    ptrace(PTRACE_POKEUSER, pid, offsetof(struct user, u_debugreg[0]) + debug_register * sizeof(unsigned long), address);
    // Local breakpoints enabled for debug reg in DR7.
    unsigned long debug_register_7;
    debug_register_7 = ptrace(PTRACE_PEEKUSER, pid, offsetof(struct user, u_debugreg[7]), 0);
    debug_register_7 |= (1UL << (debug_register * 2));// Local enable bit.                                    
    debug_register_7 |= (0x1UL << (16 + debug_register * 4)); // Write condition (01).                                
    debug_register_7 |= (0x3UL << (18 + debug_register * 4)); // 4-byte size (11).  
    ptrace(PTRACE_POKEUSER, pid, offsetof(struct user, u_debugreg[7]), debug_register_7);

    watchpoint_cache_array[*watchpoint_count] = {address, debug_register, 1};
    printf("Watchpoint %d set at 0x%lx (DR%d)\n", *watchpoint_count, address, debug_register);
    (*watchpoint_count)++;
}

void wp_delete(pid_t pid, watchpoint_table* watchpoint_cache_array, int* watchpoint_count, int index)
{
    if(index < 0 || index >= *watchpoint_count || !watchpoint_cache_array[index].active){
        printf("No watchpoint at index %d.\n", index);
        return;
    }

    int debug_register = watchpoint_cache_array[index].debug_register_index;
    unsigned long debug_register_7 = ptrace(PTRACE_PEEKUSER, pid, offsetof(struct user, u_debugreg[7]), 0);
    debug_register_7 &= ~(1UL << (debug_register * 2)); // Clear the local enable bit. 
    ptrace(PTRACE_POKEUSER, pid, offsetof(struct user, u_debugreg[7]), debug_register_7);

    watchpoint_cache_array[index].active = 0;
    printf("Watchpoint %d removed.\n", index);
}

void wp_list(watchpoint_table* watchpoint_cache_array, int watchpoint_count)
{
    if(watchpoint_count == 0 ){
        printf("No watchpoints set.\n");
        return;
    }
    for(int i = 0; i < watchpoint_count; i++)
    {
        if(watchpoint_cache_array[i].active){
            printf("[%d] 0x%lx (DR%d)\n", i, watchpoint_cache_array[i].address, watchpoint_cache_array[i].debug_register_index);
        }
    }
}

void CLI_control_loop(pid_t child_pid, breakpoint_table** breakpoint_cache_array, int* count, int* capacity, link_context* symbol_context) // Called by core.c.
{   
    watchpoint_table watchpoint_cache_array[WP_MAX] = {};
    int watchpoint_count = 0;
    // Above for watchpoints.
    int status;
    char input[32];
    setOrange();
    printf("   ___                  ___ _       \n");
    printf("   /   \\___  ___ _ __   /   (_) __ _ \n");
    printf("  / /\\ / _ \\/ _ \\ '_ \\ / /\\ / |/ _` |\n");
    printf(" / /_//  __/  __/ |_) / /_//| | (_| |\n");
    printf("/___,' \\___|\\___| .__/___,' |_|\\__, |\n");
    printf("                |_|            |___/ \n\n");

    get_current_rip(child_pid, OFF, symbol_context);
    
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
            get_current_rip(child_pid, OFF, symbol_context);

        }else if(strcmp(input, "go")==0 || strcmp(input, "g")==0){ // Step-over: If current instruction is a CALL, skip it. 
            uint64_t rip = get_current_rip(child_pid, ON, symbol_context);
            long instruction = core_read_memory(child_pid, rip);
            unsigned char first_byte = (unsigned char)(instruction & 0xFF);

            if(first_byte == 0xE8){
                // It's a direct CALL (5 bytes: 0xE8 + 4 byte relative address).
                // Set temp breakpoint at the instruction after the CALL.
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
            get_current_rip(child_pid, OFF, symbol_context);
        } else if (strcmp(input, "run") == 0 || strcmp(input, "r")==0){ // Continue.
            resetColour();
            ptrace(PTRACE_CONT, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);
            setOrange();
            if(WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP){                                                   
                // Check  if a watchpoint fired.                                                           
                unsigned long debug_regsiter_6 = ptrace(PTRACE_PEEKUSER, child_pid, offsetof(struct user, u_debugreg[6]), 0);     
                if(debug_regsiter_6& 0xF){                          
                    // One of debug regs 0-3 fired.          
                    for(int i = 0; i < watchpoint_count; i++){                                                       
                        if(watchpoint_cache_array[i].active && (debug_regsiter_6 & (1UL << watchpoint_cache_array[i].debug_register_index))){                                                       
                        printf("Watchpoint %d hit @ 0x%lx\n", i, watchpoint_cache_array[i].address);             
                        }                               
                    }                                                                                                
                    // Clear debugger_regster_6.
                    ptrace(PTRACE_POKEUSER, child_pid, offsetof(struct user, u_debugreg[6]), 0);                     
                } else {                                
                    bp_hit(child_pid, *breakpoint_cache_array, *count);                                              
                }           
                get_current_rip(child_pid, OFF, symbol_context);
            } else if(!WIFSTOPPED(status)){
                    printf("Child exited: %d\n", WEXITSTATUS(status));
                    break;
            }
    } else if(strncmp(input, "halt ", 5) == 0 || strncmp(input, "h ", 2) == 0){ // Set breakpoint.
            char* arg = strchr(input, ' ')+ 1;
            char* colon = strchr(arg, ':');
            uint64_t address = 0;

            if(colon != NULL){
                *colon = '\0';
                uint32_t line_number = (uint32_t)strtoul(colon + 1, NULL, 10);
                if(symbol_context != NULL){ address = link_resolve_line(symbol_context, arg, line_number); }
                *colon = ':';
            }

            if(address == 0 && symbol_context != NULL){ address = link_resolve(symbol_context, arg); }
            if(address == 0){ address = strtoull(arg, NULL, 0);}
            if(address == 0){
                printf(
                "\033[38;2;255;0;0m"
                "==========================\n"
                "!! symbol not found: %s !!\n"
                "==========================\n", arg);
                setOrange();
            } else {                                                                                     
                bp_set(child_pid, breakpoint_cache_array, count, capacity, address);                     
            }                                                                                            
    } else if(strncmp(input, "watch ", 6) == 0 || strncmp(input, "wp ", 3) == 0){ // Set watchpoint.         
        char* arg = strchr(input, ' ') + 1;                                                                  
        char* colon = strchr(arg, ':');                                                                      
        uint64_t address = 0;                                                                                
                                                                                                           
        if(colon != NULL){                                                                                   
            *colon = '\0';                                                                                   
            uint32_t line_number = (uint32_t)strtoul(colon + 1, NULL, 10);                                   

            if(symbol_context != NULL){ address = link_resolve_line(symbol_context, arg, line_number); }                                   

            *colon = ':';                       
        }                                        
                                                                                                           
        if(address == 0 && symbol_context != NULL){ address = link_resolve(symbol_context, arg); }                                     
            if(address == 0){ address = strtoull(arg, NULL, 0); }                                                
            if(address == 0){                                                                                    
            printf(                                                                                          
                "\033[38;2;255;0;0m"                
                "==========================\n"                                                                   
                "!! symbol not found: %s !!\n"  
                "==========================\n", arg);                                                            
            setOrange();                                                                                     
            } else {                                                                                             
                wp_set(child_pid, watchpoint_cache_array, &watchpoint_count, address);                           
            }                      
            } else if(strncmp(input, "delete ", 7) == 0 || strncmp(input, "del ", 4) == 0){
            char* arg = strchr(input, ' ') + 1;
            if(strncmp(arg, "bp ", 3) == 0){
                int index; sscanf(arg + 3, "%d", &index);
                bp_delete(child_pid, *breakpoint_cache_array, count, index);
            } else if(strncmp(arg, "wp ", 3) == 0){
                int index; sscanf(arg + 3, "%d", &index);
                wp_delete(child_pid, watchpoint_cache_array, &watchpoint_count, index);
            } else {
                printf("Usage: delete bp <n> | delete wp <n>\n");
            }
            } else if(strncmp(input, "info", 4) == 0 || strcmp(input, "i") == 0){             
              if(strcmp(input, "info regs") == 0){                                          
                  print_registers(child_pid);                                               
                } else if(strncmp(input, "info mem ", 9) == 0){                               
                    uint64_t mem_address = strtoull(input + 9, NULL, 0);                      
                    long mem_value = core_read_memory(child_pid, mem_address);                
                    unsigned char* bytes = (unsigned char*)&mem_value;                        
                    printf("0x%llx:  %02x %02x %02x %02x %02x %02x %02x %02x\n",
                        (unsigned long long)mem_address,                                      
                        bytes[0], bytes[1], bytes[2], bytes[3],
                        bytes[4], bytes[5], bytes[6], bytes[7]);                                            
                } else if(strcmp(input, "info bp") == 0){
                    bp_list(*breakpoint_cache_array, *count, symbol_context);                                                
                } else if(strcmp(input, "info wp") == 0){
                    wp_list(watchpoint_cache_array, watchpoint_count);                                       
                } else {
                    printf("info sub-commands:\n");                                                          
                    printf("  info bp                 <-- list active breakpoints\n");
                    printf("  info wp                 <-- list active watchpoints\n");                       
                    printf("  info regs               <-- display registers\n");
                    printf("  info mem <hex_address>  <-- display memory at address\n");                     
                }                                                         
        } else if (strcmp(input, "exit") == 0 || strcmp(input, "e")==0){ // Quit.
            printf("Terminating debug\n");
            break;
        }
    }
    resetColour();
}