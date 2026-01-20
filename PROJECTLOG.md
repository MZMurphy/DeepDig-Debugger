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