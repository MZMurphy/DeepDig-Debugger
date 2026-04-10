# Project Log

# Semester 1
## Week 2 [w/c October 13th]
- Researched debugger fundamentals (syscalls) and relevant literature

## Week 4 [w/c October 27th]
- Began reviewing prototype / proof of concept (PoC) of debugger from 3 months ago (to be ported over to this repo).

## Week 6 [w/c November 10th]
- Created diagrams of PoC debugger workflow
- Consolidated understanding of the PoC, enabling clearer planning for next stages

## Week 8 [w/c November 24th]
- Comparative Research: Investigated the architecture of established debuggers (GDB and LLDB) to understand how they handle symbol resolution and breakpoint management.
- Compiler Internals: Researched the DWARF debugging data format and ELF executable structure to understand how C/C++ compilers map source lines to machine code instructions.
- OS Mechanics: Deepened understanding of the Linux ptrace API and wait definitions, focusing on how the OS signals state changes to the parent process.

## Week 10 [w/c December 8th]
- Implementation Prep: Defined the software architecture for the final implementation, refactoring the design from the PoC to follow modern  standards.
- Roadmap Definition: Outlined a modular development plan for Semester 2, prioritising core features (attaching to processes, memory reading) for the initial sprint.

### Christmas Break

During this time a remote SSH into my Debian machine and various Debian Trixie docker containers were created (Windows & Mac). Issue found was that Apple Sillicon chips cannot emulate x86_64 CPU architecture as required - as a result ARM64 has been chosen as a quasi-replacement for portable development. High level architecuture and control flow should be the same.

# Semester 2

## Week 1 [w/c Janauary 12th]
- Ported PoC debugger to Core component [`Src/core.c`].
- Implemented dual CPU artchitecture  (x86_64 and ARM64) using preprocessor directives.
- Added loop detection to handle ARM64 libc exit spin-loop encountered during development.
    - Held me up for a while.
- Added Makefile for build automation and ease.
- Functional Requiremetns addressed: FR-2 (launch process), FR-7 (single-step), FR-16 (register read, partially as just RIP/PC for now)


## Week 2 [w/c January 19th]
- `feature/single-step-and-RIP-read` (FR-2, FR-7, partial FR-16) confirmed working on ARM and x86_64 (AMD).
- Buffering and output difference between ARM and x86_64 understoon in more detail
    - I assumed both should interleave the ouput to stdout but this is not the case for ARM. 
    - ARM is expected outputs to stdout at the end of the target process runitme. 
- `feature\breakpoint` researched and prepared for, relying upon Sys Brand's debugger series. 
- `feature\breakpoint` (FR-9) branch created 
- Implementation of rudamentary FR-17 as prereq for FR-9. simple
    - Creation of `core_sw_breakpoint_insertion(PTRACE_PEEKDATA)`
    - Creation of `core_sw_breakpoint_removal(POKE)`
- Transferred ticket system to Obsidian as opposed to Trello for ease of access. 

## Week 3 [w/c January 26th]
- FR-17 (memory read/write) tested and wokr on x86_63 and ARM64
- Breakpoint (`0xcc` `int3`) implemented at a hardoded address, for x86_64 only
    - RIP confirmed at breakpoint address with addition of 1. SIGTRAP caught. 
- We can resume past the breakpoint via original byte restoration (RIP back 1, single-step, reinject 0xcc).
- CLI argument for breakpoint address - user input accepted. `./debugger ./targert 0xADDRESS`
- Functional Requirements addressed: FR-9 (partial~ mechanism works, pending DWARF/line number resolution!), FR-17 (memory read/write, verified).
    - This is a large feature, that is it's whole requires many disparate FR to be implmeneted and working. 


## Week 4 [w/c Feburary 2nd]
- Authorised absence this week which impacted work
- Refactors for branch `feature/breakpoints` merger into `main` .
- Merged `feature/breakpoints` into `main` via MR 7! 
    - Merge conflicts resolved.


## Week 5 [w/c Feburary 9th]
- Refactored `core.c` further
- Added function headers and documentation to core.c.
- Created stubs for control.cpp, interface.cpp, link.c.
    - Created branch `feature/step-over-and-continue` and started work
    - Not yet pushed or committed 
- Final merge of `feature/breakpoints` into `main`.
- Prepped presentation structure.


## Week 6 [w/c Feburary 16th]
- Work on `feature/step-over-and-continue` continues. 
- Trace loop distributed across `core.c` and `control.cpp`
    - RudamentaryCommand-line Interface (CLI) Added.
    - `go`, `run`, `exit` commands parse and perform functionality of their corresponding GDB equivalents (`next`, `continue`, `quit`).
- Fixed bug of empty inout triggering `go`. Will revisit. 
- Added orange colouring to text via ANSI escape codes. 


## Week 7 [w/c Feburary 23rd]
- Tested `feature/step-over-and-conintue`.
- Merged `feature/step-over-and-continue` into main.
- Added ASCII splash on `CLI_control_loop` entry.
- Added quality of life featrure suppressed ANSI codes when output is redirected
    - AKA `isatty()` check on `setOrange()` and `resetColour()`
- Created `feature/breakpoint-managment` branch.
- Designed `breakpoint_cache_array`.
- FR-8 confirmed working

## Week 8 [w/c March 2nd]
- FRs Done: FR-6 (continue), FR-12(list bp), FR-13(remove bp), FR-9 partial (software breakpoints at raw addresses)
- Implemented `bp_set()`, `bp_delete`, `bp_hit`, `bp_list`.
    - `bp_set()`
    - `bp_delete()`
    - `bp_hit()`
    - `bp_list()`
- Used above functions to add CLI loop commands `halt`, `delete`, `info`.
- Merged `feature/breakpoint-management` into `main`.
- Created `feature/symbol-linking-ELF` & plan
- plan for `feature/symbol-linking-DWARF`

## Week 9 [w/c March 9th]
- Continued and implemneted ELF symbol resolution within `link.c`  
    - .symtab == internal functions  
    - . dynsym == imported functions  
    - .*plt* == shared library  
- PIE/ASLR base address   
- Merged `feature/symbol-linking-ELF` + `feature/dynamic-symbol-linking-elf` to main  
- Created `feature/symbol-linking-DWARF`  
- Impleted DWARF 4 state machine to build number table  
    - `[SOURCEFILE]:LINENUMBER` syntax  
- `halt func` and `halt file.c:line` work  
- FRs: FR-4 (DWARF), FR-9 (line breakpoints),  

## Week 10 [w/c March 16th]
- Implemented and merged `feature/synbol-linking-DWARF`  
- Reverse address lookup  
    - given an address at rumtime, find it or a close sourceline in the dwarf table  
- Source code lines diplay on every stop of the debugger  
- target filepath no longer hardcoded  
- Filename matching done at runtime e.g. halt filename.c:linenumber works without the full path passed  
- Stopped the duplication of source code being printed  
    - RIP stll prints however  
- FRs: FR-5 (assembly to source code!)  

## Week 11 [w/c March 23rd]
- Designed and implementing `feature/attach-by-pid` branch - FR-1.  
    - `PTRACE_ATTACH` pathway added to main() .  
    - Attachment type determined by --pid/-P flag capture.  
    - Binary/Exe path resolved from PID using readlink (`proc/PID/exe`).  
- Designing and implementing `feature/register-and-memory` branch FR-16 and FR-17.  
    - Decided to refactor info command w/ sub-commands instead of cluttering w/  too many unique commands.  
        - info bp, info regs, info wp, info mem  

## Week 12 [w/c March 30th]
- Designed and implemented `feature/attach-by-pid`. 
- Designed and implementing `feature/register-and-memory`.  
    - `print_registers()` func added using `PTRACE_GETREGS`.
        - This displays 10 of the general purpose registers.
    - info mem [hex_address] reads the 8 bytes of the location via `PTRACE_PEEKDATA` and display as hex
    - info refactor.
- Designing and implmenting `feature/watchpoints`.
    - How it will similarly work to breakpoints.
        - Example being the same functions names: `wp_set()`, `wp_delete()`, `wp_list()`, `find_free_debug_registers()`.
    - Requirement of debug register access and manipulation - planned and practiced.

## Week 13 [w/c April 6th]
- Merged  `feature/attach-by-pid` and `feature/register-and-memory` into main . **ALL MUST FRs DONE**. 
    - After `test_attach.c` was created. This is just an counter loop for active PID attachment testing.
- Continued designing and implementing feature/watchpoints` FR-14 and FR-15.
    - `watchpoint_table` struct containing the attributes address, debug_register_index, and an active flag- similar to `breakpoint_table` struct.
    - `wp_set()`, `wp_delete()`, `wp_list()`, `find_free_debug_register()` implemented.
    - Debug registers 0-3 written to via `PTRACE_POKEUSER`.
    - Debug register 7 local bit set and cleared.
    - Debug register 6 hits SIGTRAP to distinguish between breakpoint vs watchpoint.
    - CLI updated w/ `watch/wp [address]`, `delete/del wp [num]`, and `info wp` commands.
    - IDed that w/ time left watchpoint symbol resolution is out of scope- but adding symbol name to `info bp` is not..
        - This is a SHOULD not a MUST.
    - Makefile updated.



